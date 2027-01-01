# Synthetic entries only. Never open a game, production library or real save directory.
$ErrorActionPreference = 'Stop'
$reader = Join-Path $PSScriptRoot '../../scripts/read-save-observations.ps1'
$base = [IO.Path]::GetTempPath()
$dataDir = Join-Path $base ('changyou-observations-' + [guid]::NewGuid().ToString('N'))
$log = Join-Path $dataDir 'logs/app.log'
$library = Join-Path $dataDir 'library.json'
$review = Join-Path $dataDir 'review.csv'
[IO.Directory]::CreateDirectory((Split-Path -Parent $log)) | Out-Null
try {
    $games = @(1..8 | ForEach-Object {
        @{id=[guid]::NewGuid().ToString(); name="DO_NOT_PRINT$_"; addedAt="2026-01-0$($_)T01:02:03+08:00"}
    })
    @{games=$games} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $library -Encoding utf8
    $initial = & $reader -DataDir $dataDir -Summary
    if ($initial.Decision -ne 'incomplete' -or $initial.Pending -ne 8 -or $initial.Verified -ne 0) {
        throw 'Missing log is pending.'
    }
    $first = $games[7].id
    $second = $games[6].id
    $third = $games[5].id
    $stamp = '[2026-12-29T01:02:03+08:00] [INFO] Save selection: game='
    $lines = @(
        ('[DO_NOT_PRINT] [INFO] Save selection: game=' + $first + ' source=manual offered=0 ranks=-'),
        ("$stamp$first source=launcher offered=2 ranks=3"),
        ("$stamp$first source=external offered=6 ranks=3,3"),
        ("$stamp$first source=manual offered=0 ranks=1"),
        ("$stamp$first source=launcher offered=999999999999 ranks=1"),
        ("$stamp$first source=launcher offered=6 ranks=1,5,6"),
        ("$stamp$first source=manual offered=0 ranks=-"),
        ("$stamp$second source=external offered=8 ranks=6"),
        ("$stamp$third source=manual offered=1 ranks=-"),
        ("$stamp" + [guid]::NewGuid().ToString() + ' source=launcher offered=1 ranks=1')
    )
    $lines | Set-Content -LiteralPath $log -Encoding utf8
    $rows = @(& $reader -DataDir $dataDir)
    if ($rows.Count -ne 9 -or $rows[0].Status -ne 'top5-selected' -or $rows[1].Attempt -ne 2 -or
        $rows[1].Status -ne 'manual' -or $rows[2].Status -ne 'outside-top5' -or
        $rows[2].Source -ne 'external' -or $rows[4].Status -ne 'pending') { throw 'Incorrect observations.' }
    $public = ConvertTo-Json -InputObject $rows
    if ($public -match "DO_NOT_PRINT|$first|$second|$third|[A-Za-z]:[\\/]") { throw 'Private fields leaked.' }

    $header = 'Sample,Attempt,Saved,CorrectRank'
    foreach ($bad in '1,1,yes,4','1,3,yes,5','1,1,no,5','3,1,yes,1','8,0,yes,0') {
        @($header, $bad) | Set-Content -LiteralPath $review -Encoding utf8
        $rejected = $false
        try { & $reader -DataDir $dataDir -ReviewFile $review -Summary }
        catch { $rejected = $true }
        if (!$rejected) { throw 'Unverified or contradictory confirmation was accepted.' }
    }
    $checks = @($header, '1,1,yes,6', '2,1,yes,6', '3,1,yes,0')
    $checks | Set-Content -LiteralPath $review -Encoding utf8
    $partial = & $reader -DataDir $dataDir -ReviewFile $review -Summary
    if ($partial.Verified -ne 3 -or $partial.Hits -ne 0 -or $partial.Decision -ne 'incomplete' -or
        $partial.Retries -ne 1) { throw 'Rank 6 plus unverified top ranks cannot count as a hit.' }
    for ($i = 4; $i -le 8; ++$i) {
        "$stamp$($games[8 - $i].id) source=external offered=5 ranks=5" |
            Add-Content -LiteralPath $log -Encoding utf8
        $checks += "$i,1,yes,5"
    }
    $checks | Set-Content -LiteralPath $review -Encoding utf8
    $below = & $reader -DataDir $dataDir -ReviewFile $review -Summary
    if ($below.Decision -ne 'below-target' -or $below.Hits -ne 5) { throw 'Threshold 5/8.' }
    $checks[1] = '1,1,yes,5'
    $checks | Set-Content -LiteralPath $review -Encoding utf8
    $met = & $reader -DataDir $dataDir -ReviewFile $review -Summary
    if ($met.Decision -ne 'met' -or $met.Verified -ne 8 -or $met.Hits -ne 6) { throw 'Threshold 6/8.' }
    Write-Host 'Synthetic save observations: OK'
} finally {
    $actual = (Resolve-Path -LiteralPath $dataDir).ProviderPath
    if ((Split-Path -Parent $actual) -ne (Resolve-Path -LiteralPath $base).ProviderPath.TrimEnd('\') -or
        (Split-Path -Leaf $actual) -notmatch '^changyou-observations-[0-9a-f]{32}$') { throw 'Invalid temporary path.' }
    Remove-Item -LiteralPath $actual -Recurse -Force
}
