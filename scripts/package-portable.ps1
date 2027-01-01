# Package a clean deploy, independent of the name of the staging directory.
# Compatible with Windows PowerShell 5.1. Never include a live portable library.
param(
    [Parameter(Mandatory)][string]$SourceDir,
    [Parameter(Mandatory)][string]$ArchivePath
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$source = Get-Item -LiteralPath $SourceDir -Force
$prefix = $source.FullName.TrimEnd('\') + '\'
$dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ArchivePath)
if (!$source.PSIsContainer -or ($source.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Expected a regular staging directory.'
}
if ([IO.Path]::GetExtension($dest) -ne '.zip' -or
    $dest.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase) -or
    (Test-Path -LiteralPath $dest)) { throw 'Choose a new ZIP path outside the staging directory.' }

$pending = New-Object 'System.Collections.Generic.Stack[string]'
$pending.Push($source.FullName)
$files = @{}
while ($pending.Count) {
    $dir = $pending.Pop()
    foreach ($item in (Get-ChildItem -LiteralPath $dir -Force)) {
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            ($item.Attributes -band [IO.FileAttributes]::Hidden)) { throw 'Unexpected link or hidden item.' }
        $relative = $item.FullName.Substring($prefix.Length).Replace('\', '/')
        if ($item.PSIsContainer) {
            if ($item.Name -in 'data','backups','logs','saves','covers','.testdata','.git','QtTest') {
                throw 'Staging contains local data or tests. Use a fresh deployment.'
            }
            $pending.Push($item.FullName)
            continue
        }
        if ($relative -cnotin 'changyou.exe','portable.flag' -and
            ($item.Name -match '^(Qt6Test|TestGame|core_tests|save_stress)\.' -or
             $relative -notmatch '(^licenses/(COPYRIGHT|[^/]+\.(txt|md))$|(^|/)qmldir$|\.(dll|qml|qmltypes|qm|png)$)')) {
            throw "Unexpected file in staging: $relative"
        }
        $files.Add("changyou/$relative", $item)
    }
}
if (!$files.ContainsKey('changyou/changyou.exe') -or !$files.ContainsKey('changyou/portable.flag') -or
    $files['changyou/portable.flag'].Length -ne 0) { throw 'Missing executable or invalid portable marker.' }

# Write beside the destination, validate every entry and only then publish.
$parent = [IO.Path]::GetDirectoryName($dest)
[IO.Directory]::CreateDirectory($parent) | Out-Null
$temp = Join-Path $parent ([guid]::NewGuid().ToString('N') + '.tmp')
$zip = [IO.Compression.ZipFile]::Open($temp, [IO.Compression.ZipArchiveMode]::Create)
try {
    try {
        foreach ($name in ($files.Keys | Sort-Object)) {
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $zip, $files[$name].FullName, $name, [IO.Compression.CompressionLevel]::Optimal) | Out-Null
        }
    } finally { $zip.Dispose() }

    $zip = [IO.Compression.ZipFile]::OpenRead($temp)
    $hash = [Security.Cryptography.SHA256]::Create()
    try {
        if ($zip.Entries.Count -ne $files.Count) { throw 'ZIP entry count mismatch.' }
        foreach ($entry in $zip.Entries) {
            $file = $files[$entry.FullName]
            if (!$file -or $entry.Length -ne $file.Length) { throw 'ZIP entry mismatch.' }
            $stream = $entry.Open()
            try { $actual = [BitConverter]::ToString($hash.ComputeHash($stream)) }
            finally { $stream.Dispose() }
            $stream = $file.OpenRead()
            try { $expected = [BitConverter]::ToString($hash.ComputeHash($stream)) }
            finally { $stream.Dispose() }
            if ($actual -cne $expected) { throw "ZIP content mismatch: $($entry.FullName)" }
            $files.Remove($entry.FullName)
        }
    } finally {
        $hash.Dispose()
        $zip.Dispose()
    }
    [IO.File]::Move($temp, $dest)
    Write-Host "Verified portable ZIP: $dest (root changyou/)"
} finally {
    if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
}
