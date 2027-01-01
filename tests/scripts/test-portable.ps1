# Exercise the packaging step without Qt, the user's portable directory or any saves.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$package = Join-Path $PSScriptRoot '../../scripts/package-portable.ps1'
$base = [IO.Path]::GetTempPath()
$work = Join-Path $base ('changyou-package-' + [guid]::NewGuid().ToString('N'))
$source = Join-Path $work 'staging name'
$archive = Join-Path $work 'preview.zip'

function Assert-PackageRejected([string]$Destination) {
    $rejected = $false
    try { & $package -SourceDir $source -ArchivePath $Destination }
    catch { $rejected = $true }
    if (!$rejected) { throw 'Unsafe package accepted.' }
}

[IO.Directory]::CreateDirectory((Join-Path $source 'licenses')) | Out-Null
try {
    $notice = 'licenses/' + [char]0x754C + [char]0x9762 + '.txt'
    [IO.File]::WriteAllBytes((Join-Path $source 'changyou.exe'), [byte[]](3, 5, 0, 255))
    [IO.File]::WriteAllText((Join-Path $source 'portable.flag'), '')
    [IO.File]::WriteAllText((Join-Path $source $notice), 'notice')
    & $package -SourceDir $source -ArchivePath $archive
    $zip = [IO.Compression.ZipFile]::OpenRead($archive)
    try {
        $names = @($zip.Entries | ForEach-Object { $_.FullName })
        if ($names.Count -ne 3 -or $names -cnotcontains "changyou/$notice" -or
            $names -cnotcontains 'changyou/changyou.exe' -or
            $names -cnotcontains 'changyou/portable.flag') { throw 'Unexpected ZIP root or missing file.' }
    } finally { $zip.Dispose() }

    $expanded = Join-Path $work 'unpacked'
    [IO.Compression.ZipFile]::ExtractToDirectory($archive, $expanded)
    if ((Get-ChildItem -LiteralPath $expanded -Force | Measure-Object).Count -ne 1 -or
        [IO.File]::ReadAllText((Join-Path $expanded "changyou/$notice")) -cne 'notice') {
        throw 'Portable extraction failed.'
    }
    $original = [Convert]::ToBase64String([IO.File]::ReadAllBytes($archive))
    Assert-PackageRejected $archive
    if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($archive)) -cne $original) { throw 'Existing ZIP was changed.' }
    Assert-PackageRejected (Join-Path $source 'inside.zip')
    $badZip = Join-Path $work 'unsafe.zip'
    foreach ($rel in @('library.json', 'Qt6Test.dll', 'extra.zip', 'game.sav', 'data', 'logs', 'backups')) {
        $invalid = Join-Path $source $rel
        if ($rel.Contains('.')) { [IO.File]::WriteAllText($invalid, 'test') }
        else { [IO.Directory]::CreateDirectory($invalid) | Out-Null }
        Assert-PackageRejected $badZip
        if (Test-Path -LiteralPath $badZip) { throw 'Refused package was written.' }
        Remove-Item -LiteralPath $invalid
    }
    if (Get-ChildItem -LiteralPath $work -File -Filter '*.tmp' -Force) { throw 'Leaked temp file.' }
} finally {
    $actual = (Resolve-Path -LiteralPath $work).ProviderPath
    if ((Split-Path -Parent $actual) -ne (Resolve-Path -LiteralPath $base).ProviderPath.TrimEnd('\') -or
        (Split-Path -Leaf $actual) -notmatch '^changyou-package-[0-9a-f]{32}$') { throw 'Invalid temporary path.' }
    Remove-Item -LiteralPath $actual -Recurse -Force
}
