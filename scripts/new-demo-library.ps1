# Build a new, disposable library. Never read or launch the user's games.
[CmdletBinding()]
param(
    [string]$BuildDir = "build",
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $root $BuildDir
}
$helper = Join-Path $BuildDir "$Config\TestGame.exe"
if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) {
    throw "Build TestGame ($Config) first."
}

$run = Join-Path $root (".testdata\demo-" + [guid]::NewGuid().ToString("N"))
$data = (New-Item -ItemType Directory -Path "$run\data").FullName
$covers = (New-Item -ItemType Directory -Path "$data\covers").FullName
$titles = @("暮色航线", "玻璃风铃与夏天的最后一封信", "夜雨停在第七站", "星灯车站", "风与白纸", "三月的回信")
$now = [DateTimeOffset]::Now
$games = @(for ($i = 0; $i -lt $titles.Count; ++$i) {
    $title = $titles[$i]
    $work = (New-Item -ItemType Directory -Path "$run\$title").FullName
    $exe = Join-Path $work "TestGame.exe"
    Copy-Item -LiteralPath $helper -Destination $exe
    $cover = "cover-fallback-{0:d2}.webp" -f ($i + 1)
    Copy-Item -LiteralPath "$root\assets\images\$cover" -Destination $covers
    [ordered]@{
        id = [guid]::NewGuid().ToString()
        name = $title
        executable = $exe
        workingDirectory = $work
        arguments = "--sleep-ms 11500 --write-save ."
        coverPath = "covers/$cover"
        favorite = ($i -eq 0)
        addedAt = $now.AddDays(-30 - $i).ToString("yyyy-MM-ddTHH:mm:sszzz")
        lastPlayedAt = $now.AddDays(-1 - $i).ToString("yyyy-MM-ddTHH:mm:sszzz")
        playtimeSeconds = 150615 - 13000 * $i
        launchCount = 37 - 4 * $i
        savePaths = @()
    }
})
$library = [ordered]@{schemaVersion = 1; games = $games} | ConvertTo-Json -Depth 6
[IO.File]::WriteAllText("$data\library.json", $library, [Text.UTF8Encoding]::new($false))

# Only the first game's TestGame helper creates this slot, when launched.
[pscustomobject]@{
    DataDir = $data
    Game = $games[0].name
    Slot = Join-Path $games[0].workingDirectory "save\slot1.sav"
}
