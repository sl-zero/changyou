# Read only the isolated eight-game acceptance data. This never prints names,
# paths, raw log text or game identifiers. A selected rank is not a verified hit.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$DataDir,
    [string]$ReviewFile,
    [switch]$Summary
)

$ErrorActionPreference = 'Stop'
try {
    $lib = Get-Content -LiteralPath (Join-Path $DataDir 'library.json') -Raw -Encoding utf8 | ConvertFrom-Json
} catch { throw 'Cannot read the isolated acceptance library.' }
$games = @($lib.games | Sort-Object addedAt -Descending)
if ($games.Count -ne 8) { throw 'The acceptance library must contain exactly eight samples.' }
$events = @{}
$times = @{}
$idPattern = '[a-fA-F0-9]{8}-(?:[a-fA-F0-9]{4}-){3}[a-fA-F0-9]{12}'
foreach ($game in $games) {
    $id = [string]$game.id
    $time = [string]$game.addedAt
    if ($id -cnotmatch "^$idPattern$" -or !$time -or $times.ContainsKey($time) -or $events.ContainsKey($id)) {
        throw 'Missing or ambiguous sample identity or display order.'
    }
    $events[$id] = @()
    $times[$time] = $true
}

# Strict grammar, including the logger's timestamp. A damaged/truncated line
# (or a line for another game) cannot change an attempt number.
$log = Join-Path $DataDir 'logs/app.log'
$prefix = '^\[(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:Z|[+-]\d\d:\d\d))\] \[INFO\] Save selection: game='
$pattern = $prefix + '(' + $idPattern + ') source=(launcher|manual|external) offered=([0-9]{1,10}) ranks=(-|[1-9][0-9]{0,9}(?:,[1-9][0-9]{0,9})*)$'
if (Test-Path -LiteralPath $log -PathType Leaf) {
    $resolved = (Resolve-Path -LiteralPath $log).ProviderPath
    foreach ($line in [IO.File]::ReadLines($resolved, [Text.Encoding]::UTF8)) {
        if ($line -cnotmatch $pattern) { continue }
        $when, $id, $source, $ranks = $Matches[1], $Matches[2], $Matches[3], $Matches[5]
        $stamp = [DateTimeOffset]::MinValue
        $count = 0
        if (!$events.ContainsKey($id) -or ![int]::TryParse($Matches[4], [ref]$count) -or
            ![DateTimeOffset]::TryParse($when, [ref]$stamp)) { continue }
        if ($source -eq 'manual') {
            if ($ranks -ne '-') { continue }
            $status = 'manual'
        } else {
            if ($ranks -eq '-') { continue }
            $last = 0
            $valid = $true
            $status = 'outside-top5'
            foreach ($value in $ranks.Split(',')) {
                $rank = 0
                if (![int]::TryParse($value, [ref]$rank) -or $rank -le $last -or $rank -gt $count) {
                    $valid = $false
                    break
                }
                if ($rank -le 5) { $status = 'top5-selected' }
                $last = $rank
            }
            if (!$valid) { continue }
        }
        $events[$id] += [pscustomobject]@{
            Time=$when; Source=$source; Offered=$count; Ranks=$ranks; Status=$status
        }
    }
}

# Keep all attempts visible. Only a separate, explicit human review can
# choose one attempt per sample. Zero means verified manual fallback.
$reviews = @{}
if ($ReviewFile) {
    try { $checks = @(Import-Csv -LiteralPath $ReviewFile -Encoding utf8) }
    catch { throw 'Cannot read the local review CSV.' }
    foreach ($check in $checks) {
        if ($check.Sample -notmatch '^[1-8]$' -or $check.Attempt -notmatch '^[1-9][0-9]{0,8}$' -or
            $check.Saved -ne 'yes' -or $check.CorrectRank -notmatch '^(0|[1-9][0-9]{0,8})$') {
            throw 'Each review requires Sample,Attempt,Saved=yes,CorrectRank.'
        }
        $sample = [int]$check.Sample
        $observed = $events[$games[$sample - 1].id]
        if ($reviews.ContainsKey($sample) -or [int]$check.Attempt -gt $observed.Count) {
            throw 'Duplicate sample or unknown attempt.'
        }
        $entry = $observed[[int]$check.Attempt - 1]
        if (($entry.Status -eq 'manual' -and $check.CorrectRank -ne '0') -or
            ($entry.Status -ne 'manual' -and $check.CorrectRank -notin $entry.Ranks.Split(','))) {
            throw 'The confirmed rank must match an explicit selection. Use zero only for manual fallback.'
        }
        $reviews[$sample] = $check
    }
}

$pending = 0
$hits = 0
$retries = 0
for ($sample = 1; $sample -le 8; ++$sample) {
    $rows = $events[$games[$sample - 1].id]
    if (!$rows.Count) {
        ++$pending
        if (!$Summary) {
            [pscustomobject]@{Sample=$sample; Attempt=0; Time=''; Source=''; Offered=$null; Ranks=''; Status='pending'; Review=''}
        }
        continue
    }
    $retries += $rows.Count - 1
    for ($i = 0; $i -lt $rows.Count; ++$i) {
        $row = $rows[$i]
        $review = ''
        if ($reviews.ContainsKey($sample) -and [int]$reviews[$sample].Attempt -eq $i + 1) {
            $rank = [int]$reviews[$sample].CorrectRank
            if ($rank -ge 1 -and $rank -le 5) { ++$hits; $review = 'hit' }
            else { $review = 'miss' }
        }
        if (!$Summary) {
            [pscustomobject]@{Sample=$sample; Attempt=$i + 1; Time=$row.Time; Source=$row.Source
                Offered=$row.Offered; Ranks=$row.Ranks; Status=$row.Status; Review=$review}
        }
    }
}
if ($Summary) {
    $decision = if ($reviews.Count -lt 8) { 'incomplete' } elseif ($hits -ge 6) { 'met' } else { 'below-target' }
    [pscustomobject]@{Samples=8; Pending=$pending; Retries=$retries; Verified=$reviews.Count; Hits=$hits; Decision=$decision}
}
