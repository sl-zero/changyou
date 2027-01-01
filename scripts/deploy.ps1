# Builds the Release executable and assembles the portable dist/changyou
# directory with windeployqt. The Qt DLLs, QML modules, platform/image plugins,
# MSVC runtime DLLs and license texts must be present or the script fails.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File scripts/deploy.ps1
#   powershell -ExecutionPolicy Bypass -File scripts/deploy.ps1 -QtDir C:/Qt/6.8.3/msvc2022_64

param(
    [string]$QtDir = "C:/Qt/6.8.3/msvc2022_64",
    [string]$BuildDir = "build/portable",
    [string]$DistDir = "dist/changyou",
    [string]$ArchivePath = "dist/ChangYou-win64.zip",
    [string]$Config = "Release",
    [string]$Generator = "Visual Studio 17 2022",
    [string]$Arch = "x64"
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    # Never deploy into a previously used portable library. Keep repeated
    # default builds side by side, without replacing an earlier artifact.
    if (!$PSBoundParameters.ContainsKey('DistDir') -and !$PSBoundParameters.ContainsKey('ArchivePath') -and
        ((Test-Path -LiteralPath $DistDir) -or (Test-Path -LiteralPath $ArchivePath))) {
        $folder = 'dist/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
        $DistDir = Join-Path $folder 'changyou'
        $ArchivePath = Join-Path $folder 'ChangYou-win64.zip'
    }
    if ((Test-Path -LiteralPath $ArchivePath) -or (Test-Path -LiteralPath $DistDir)) {
        throw 'Use new staging and ZIP paths to preserve previous builds and local data.'
    }
    if (-not (Test-Path (Join-Path $QtDir "bin/windeployqt.exe"))) {
        throw "windeployqt.exe not found under $QtDir. Run scripts/install-qt.ps1 first."
    }

    # Locate Visual Studio once: it supplies CMake (when not on PATH), the
    # VCINSTALLDIR used by windeployqt and the redistributable CRT DLLs.
    $vsPath = $null
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath | Select-Object -First 1
    }

    $cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue |
              Select-Object -First 1 -ExpandProperty Source)
    if (-not $cmake -and $vsPath) {
        $candidate = Join-Path $vsPath "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
        if (Test-Path $candidate) { $cmake = $candidate }
    }
    if (-not $cmake) {
        throw "cmake.exe not found. Install Visual Studio 2022 with the CMake tools component."
    }

    & $cmake -S . -B $BuildDir -G $Generator -A $Arch "-DCMAKE_PREFIX_PATH=$QtDir" -DCHANGYOU_UI_SMOKE=OFF
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

    & $cmake --build $BuildDir --config $Config --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }

    $exe = Join-Path $BuildDir "$Config/changyou.exe"
    if (-not (Test-Path $exe)) { throw "Missing build output: $exe" }

    New-Item -ItemType Directory -Path $DistDir | Out-Null
    Copy-Item -Path $exe -Destination (Join-Path $DistDir "changyou.exe") -Force

    # The PE manifest is embedded by changyou.rc (#1 RT_MANIFEST). Verify the
    # longPathAware declaration survived so a packaging regression cannot ship
    # an exe that silently loses >260-character path support.
    $distExe = Join-Path $DistDir "changyou.exe"
    $versionInfo = (Get-Item -LiteralPath $distExe).VersionInfo
    $appVersion = $versionInfo.ProductVersion
    $cache = Join-Path $BuildDir "CMakeCache.txt"
    $expected = '^CMAKE_PROJECT_VERSION:STATIC=' + [regex]::Escape($appVersion) + '$'
    if ($appVersion -notmatch '^\d+\.\d+\.\d+$' -or $versionInfo.FileVersion -ne $appVersion -or
        !(Select-String -LiteralPath $cache -Pattern $expected -Quiet)) {
        throw "The executable version does not match the configured project."
    }
    $exeText = [System.Text.Encoding]::UTF8.GetString(
        [System.IO.File]::ReadAllBytes($distExe))
    if (!$exeText.Contains('version="' + $appVersion + '.0"')) {
        throw "The embedded application manifest has an unexpected version."
    }
    if ($exeText -notmatch "longPathAware") {
        throw "dist/changyou.exe has no longPathAware manifest resource."
    }
    if ($exeText -notmatch "asInvoker") {
        throw "dist/changyou.exe has no asInvoker manifest resource."
    }

    if ($vsPath) { $env:VCINSTALLDIR = "$vsPath\VC\" }
    & (Join-Path $QtDir "bin/windeployqt.exe") `
        --qmldir qml --release --compiler-runtime (Join-Path $DistDir "changyou.exe")
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

    # windeployqt may copy vc_redist.x64.exe instead of the CRT DLLs when it
    # cannot resolve the VS installation. Copy the complete VC143 CRT next to
    # the exe so the dist runs without installing anything. The five imported
    # DLLs are required below; the rest are harmless dependencies of the set.
    $crtSource = $null
    if ($vsPath -and (Test-Path (Join-Path $vsPath "VC/Redist/MSVC"))) {
        $crtSource = Get-ChildItem (Join-Path $vsPath "VC/Redist/MSVC") `
            -Directory -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName "x64/Microsoft.VC143.CRT" } |
            Where-Object { Test-Path (Join-Path $_ "vcruntime140.dll") } |
            Select-Object -First 1
    }
    if (-not $crtSource) {
        throw "VC143 redistributable DLLs not found. Install the VS 2022 C++ " +
              "redistributable or set VCINSTALLDIR, then re-run deploy.ps1."
    }
    Copy-Item (Join-Path $crtSource "*.dll") $DistDir -Force
    # The DLLs are present, so the 25 MB installer is no longer needed.
    Remove-Item (Join-Path $DistDir "vc_redist.x64.exe") -Force -ErrorAction SilentlyContinue

    # Ship the license/notice texts next to the executable. The LGPL text is
    # vendored under third_party/licenses; if it is ever missing, download the
    # canonical copy from gnu.org (no proxy, no revocation lookup).
    $licenseDir = Join-Path $DistDir "licenses"
    New-Item -ItemType Directory -Force -Path $licenseDir | Out-Null
    Copy-Item LICENSE (Join-Path $licenseDir "GPL-3.0.txt") -Force
    Copy-Item THIRD_PARTY_NOTICES.md (Join-Path $licenseDir "THIRD_PARTY_NOTICES.md") -Force
    Copy-Item assets/CREDITS.md (Join-Path $licenseDir "CREDITS.md") -Force
    Copy-Item assets/icons/LICENSE (Join-Path $licenseDir "LUCIDE-ISC.txt") -Force
    if (Test-Path COPYRIGHT) {
        Copy-Item COPYRIGHT (Join-Path $licenseDir "COPYRIGHT") -Force
    }
    $lgplTarget = Join-Path $licenseDir "LGPL-3.0.txt"
    $lgplSource = Join-Path $root "third_party/licenses/LGPL-3.0.txt"
    if (Test-Path $lgplSource) {
        Copy-Item $lgplSource $lgplTarget -Force
    } else {
        $curl = Join-Path $env:SystemRoot "System32/curl.exe"
        & $curl -L --noproxy "*" --ssl-no-revoke --fail --silent --show-error `
            -o $lgplTarget https://www.gnu.org/licenses/lgpl-3.0.txt
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $lgplTarget)) {
            throw "LGPL-3.0.txt is missing and could not be downloaded."
        }
    }
    @"
ChangYou $appVersion licenses
=======================

GPL-3.0.txt              Application code (GPL-3.0).
LGPL-3.0.txt             Qt 6.8.3, dynamically linked (LGPL-3.0).
THIRD_PARTY_NOTICES.md   Third-party components and asset licenses.
CREDITS.md               Art model/seed/prompt provenance and icon sources.
LUCIDE-ISC.txt           Lucide icons (ISC; Feather-derived parts MIT).
COPYRIGHT                Project copyright notice.

Copyright (C) 2026 ChangYou contributors.
"@ | Set-Content -Encoding UTF8 (Join-Path $licenseDir "README.txt")

    # These are the files the UI needs at startup plus the distribution
    # obligations. Keep this explicit so a partial deploy fails the build.
    $required = @(
        "changyou.exe",
        # QtConcurrent's run() is header-only in this build, so no
        # Qt6Concurrent.dll is imported by changyou.exe.
        "Qt6Core.dll", "Qt6Gui.dll", "Qt6Qml.dll", "Qt6Quick.dll",
        "Qt6QuickControls2.dll", "Qt6QuickControls2Basic.dll",
        "Qt6QuickEffects.dll", "Qt6QuickLayouts.dll", "Qt6QuickTemplates2.dll",
        "Qt6Svg.dll", "Qt6Network.dll", "Qt6Widgets.dll", "Qt6OpenGL.dll",
        "platforms/qwindows.dll",
        "imageformats/qico.dll", "imageformats/qsvg.dll", "imageformats/qwebp.dll",
        "qml/QtQuick/qmldir",
        "qml/QtQuick/Controls/qmldir",
        "qml/QtQuick/Controls/Basic/qmldir",
        "qml/QtQuick/Effects/qmldir",
        "qml/QtQuick/Layouts/qmldir",
        "qml/Qt/labs/platform/qmldir",
        "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll",
        "vcruntime140.dll", "vcruntime140_1.dll",
        "licenses/GPL-3.0.txt", "licenses/LGPL-3.0.txt",
        "licenses/THIRD_PARTY_NOTICES.md", "licenses/CREDITS.md",
        "licenses/LUCIDE-ISC.txt", "licenses/COPYRIGHT", "licenses/README.txt"
    )
    $missing = New-Object System.Collections.Generic.List[string]
    foreach ($rel in $required) {
        if (-not (Test-Path (Join-Path $DistDir $rel))) { $missing.Add($rel) }
    }
    if ($missing.Count -gt 0) {
        throw "dist is incomplete; missing: $($missing -join ', ')"
    }

    New-Item -ItemType File -Path (Join-Path $DistDir "portable.flag") | Out-Null
    & (Join-Path $PSScriptRoot "package-portable.ps1") -SourceDir $DistDir -ArchivePath $ArchivePath
    $bytes = (Get-ChildItem -Path $DistDir -Recurse -File |
              Measure-Object -Property Length -Sum).Sum
    $files = (Get-ChildItem -Path $DistDir -Recurse -File).Count
    Write-Host ("Portable build ready: {0} ({1} files, {2:N1} MB)" -f
                (Resolve-Path $DistDir), $files, ($bytes / 1MB))
}
finally {
    Pop-Location
}
