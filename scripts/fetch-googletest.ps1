# Downloads GoogleTest v1.15.2 into third_party/googletest-src so CMake can
# configure without network access. The destination directory is git-ignored.

param(
    [string]$Destination = (Join-Path $PSScriptRoot "../third_party/googletest-src"),
    [string]$FallbackSource = ""
)

$ErrorActionPreference = "Stop"
$url = "https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.15.2"
# Use the Windows tools explicitly; Git for Windows ships a GNU tar that
# misparses drive-letter paths as remote hosts.
$curlExe = Join-Path $env:SystemRoot "System32/curl.exe"
$tarExe = Join-Path $env:SystemRoot "System32/tar.exe"

if (Test-Path (Join-Path $Destination "CMakeLists.txt")) {
    Write-Host "GoogleTest already present at $Destination"
    exit 0
}

$thirdParty = Split-Path -Parent $Destination
New-Item -ItemType Directory -Force -Path $thirdParty | Out-Null

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("changyou-gtest-" + [guid]::NewGuid().ToString("N"))
$archive = Join-Path $tempRoot "googletest-1.15.2.tar.gz"
$extractDir = Join-Path $tempRoot "extract"
New-Item -ItemType Directory -Force -Path $extractDir | Out-Null

$downloaded = $false
try {
    & $curlExe -L --noproxy "*" --fail --silent --show-error -o $archive $url
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $archive)) {
        throw "curl failed with exit code $LASTEXITCODE"
    }

    & $tarExe -xzf $archive -C $extractDir
    if ($LASTEXITCODE -ne 0) {
        throw "tar failed with exit code $LASTEXITCODE"
    }

    $extracted = Join-Path $extractDir "googletest-1.15.2"
    if (-not (Test-Path (Join-Path $extracted "CMakeLists.txt"))) {
        throw "extracted archive does not contain googletest-1.15.2/CMakeLists.txt"
    }

    if (Test-Path $Destination) {
        Remove-Item -Recurse -Force $Destination
    }
    Move-Item -Path $extracted -Destination $Destination
    $downloaded = $true
}
catch {
    Write-Warning "GoogleTest download failed: $($_.Exception.Message)"
}
finally {
    Remove-Item -Recurse -Force $tempRoot -ErrorAction SilentlyContinue
}

if (-not $downloaded) {
    if (-not $FallbackSource -or
        -not (Test-Path (Join-Path $FallbackSource "CMakeLists.txt"))) {
        throw "GoogleTest download failed and no local fallback source was provided. Pass -FallbackSource <dir> to use an existing copy."
    }
    Write-Warning "Using fallback local source at $FallbackSource"
    if (Test-Path $Destination) {
        Remove-Item -Recurse -Force $Destination
    }
    Copy-Item -Path $FallbackSource -Destination $Destination -Recurse
}

if (-not (Test-Path (Join-Path $Destination "CMakeLists.txt"))) {
    throw "GoogleTest source is incomplete at $Destination"
}

Write-Host "GoogleTest v1.15.2 ready at $Destination"
