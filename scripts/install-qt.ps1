# Installs Qt 6.8.3 for MSVC 2022 into C:/Qt without a Qt account.
# qtdeclarative and qtsvg are part of the Qt base package for Qt 6.8,
# so only the separately packaged modules are requested here.

param(
    [string]$QtVersion = "6.8.3",
    [string]$QtRoot = "C:/Qt",
    [string]$Arch = "win64_msvc2022_64"
)

$ErrorActionPreference = "Stop"

python -m pip install --upgrade aqtinstall
if ($LASTEXITCODE -ne 0) { throw "Failed to install aqtinstall" }

python -m aqt install-qt windows desktop $QtVersion $Arch `
    --outputdir $QtRoot `
    -m qtimageformats qtshadertools
if ($LASTEXITCODE -ne 0) { throw "aqt install-qt failed" }

$qmake = Join-Path $QtRoot "$QtVersion/msvc2022_64/bin/qmake.exe"
if (-not (Test-Path $qmake)) {
    throw "Qt installation incomplete: $qmake not found"
}

Write-Host "Qt $QtVersion installed at $(Join-Path $QtRoot $QtVersion/msvc2022_64)"
