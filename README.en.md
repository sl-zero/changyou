# ChangYou (畅游)

[简体中文](README.md) | [English](README.en.md)

A lightweight local game launcher for Windows. ChangYou gathers games scattered
across your drives into one pastel library: browse covers, preview a game in the
hero panel, launch it, track play time, locate save folders, and back them up.

Version **0.1.0** · GPL-3.0

![Sunset theme](docs/screenshots/home.png)

<details>
<summary>View the rain theme</summary>

![Rain theme](docs/screenshots/rain.png)

</details>

## Features

- **Library and hero panel** — All / Recent / Favorites views, hover preview,
  click to pin, double-click to launch. Switch between sunset and rain on the
  home screen. The sidebar, cards, and dialogs follow the selected palette.
- **Adding games** — Scan a folder asynchronously (cancelable) and rank
  executable candidates by name, size, and product name. Pick launch
  arguments, a working directory, or a custom cover. Cover art prefers the
  executable icon; small icons use a blurred backdrop with a centered icon,
  and games without an icon get a typographic cover.
- **Launching and play time** — `CreateProcessW` plus a Job Object tracks the
  entire process tree. Cards show a running badge, and sessions shorter than
  10 seconds are not counted.
- **Save-location discovery** — Captures a baseline before the first launch,
  rescans after the game exits, and scores candidate folders using directory
  names, save extensions, game names, and user-data roots. Manual selection is
  always available. Windows directory notifications supplement snapshots
  where supported. They cannot identify the process that wrote a file.
- **Automatic backups** are off by default. Enable them in Settings and
  configure a save folder. Keep ChangYou open until the game process tree
  exits. Empty saves and byte-identical copies of the latest archive are skipped.
  Launches through the save wizard also count toward play time.
- **Backup and restore** — Packs save folders into zip archives with a
  manifest, validates every entry against zip-slip, writes through `.tmp` and
  atomically replaces the archive, and creates a pre-restore snapshot. Backup
  and restore are blocked while a game is running. Restore checks file counts
  and total bytes for every source before writing, keeps unrelated files and
  attempts rollback after a partial write failure.
- **Search, sort, favorites, tray, DPI** — `Ctrl+F` search, four sort modes,
  favorites and recent views, `Ctrl+O` add, `F5` reload, `Shift+F10` context
  menu, 125%/150% fractional scaling, and a 1080×680 minimum window.

## Requirements

- Windows 10 22H2+ or Windows 11, x64
- Visual Studio 2022 with the “Desktop development with C++” workload
- CMake 3.21+
- Qt 6.8.3 for MSVC 2022 64-bit

The build uses Qt Quick, QuickControls2, Svg, Concurrent, and QuickEffects.
GoogleTest is fetched by CMake (or prepared locally by the script below).

## Build

Install Qt without a Qt account (optional helper):

```powershell
powershell -ExecutionPolicy Bypass -File scripts/install-qt.ps1
```

The script installs to `C:/Qt` by default; pass `-QtRoot` to choose another
location. Then configure, build, and test:

```powershell
$env:QT_ROOT = "C:/Qt/6.8.3/msvc2022_64"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="$env:QT_ROOT"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CMake presets are also available:

```powershell
cmake --preset windows-msvc-debug
cmake --build --preset debug
ctest --preset debug
```

If GitHub is unreachable while CMake tries to fetch GoogleTest:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/fetch-googletest.ps1
```

Then re-run the configure step.

## Run

Without deployment, put Qt's `bin` directory on `PATH`:

```powershell
$env:PATH = "C:/Qt/6.8.3/msvc2022_64/bin;$env:PATH"
.\build\Release\changyou.exe
```

Use an isolated data directory for testing:

```powershell
$env:CHANGYOU_DATA_DIR = "$PWD\.testdata\scratch"
.\build\Release\changyou.exe
```

## Data directory and portable mode

Resolution order:

1. `CHANGYOU_DATA_DIR` (absolute path);
2. if `portable.flag` exists next to the executable, `<exe dir>\data`;
3. otherwise `%APPDATA%\ChangYou`.

The data directory contains `library.json`, `library.json.bak`,
`settings.json`, `covers/`, `logs/app.log`, and `backups/<gameId>/`.
Library and settings files are written atomically; a corrupt library falls
back to `.bak`.

To make a portable copy, place an empty `portable.flag` next to
`changyou.exe`; data will live in the adjacent `data/` folder.

## Package a portable build

```powershell
powershell -ExecutionPolicy Bypass -File scripts/deploy.ps1
```

The script builds Release, runs `windeployqt`, bundles the VC143 runtime and
license texts, and writes `dist/changyou/`. The output is gitignored.

## Tests

`core_tests` is built with GoogleTest and `gtest_discover_tests` registers each
case with CTest. [Windows CI](.github/workflows/windows.yml) builds Debug and Release
with `-DCHANGYOU_UI_SMOKE=ON` for the wizard, play time and automatic backup
integration test. The Release job also captures both themes.
`TestGame` is a small helper executable used by launch/save tests.

## Project layout

```text
src/core/   Qt-free C++20 + Win32 (library, scanner, save locator, backup, launcher)
src/app/    Qt adapters and controllers (AppController, models, wizard, cover service)
qml/        Qt Quick UI (main window, hero, cards, dialogs, soft controls)
tests/      GoogleTest suites and the TestGame helper
assets/     AI-generated art, Lucide icons, and provenance
docs/       architecture, demo script, and art-generation notes
```

See [docs/architecture.md](docs/architecture.md) for data flow and the
save/backup algorithms, and [docs/art-prompts.md](docs/art-prompts.md) for the
image-generation record.

## Known limitations

- Save-location discovery is heuristic; cloud-only saves or games that do not
  write during the observed session may require manual selection.
- Only local save folders are backed up; no Steam/Epic cloud saves.
- No injection, Locale Emulator integration, or anti-cheat bypass.
- Fonts are not bundled; the UI falls back to the Windows system font
  `Microsoft YaHei UI`.
- The app targets Windows only.

## License and credits

Application code is licensed under **GNU GPL v3.0**; see [LICENSE](LICENSE) and
[COPYRIGHT](COPYRIGHT). Qt is used under LGPL-3.0 with dynamic linking.
Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md);
art provenance and model/license details are in [assets/CREDITS.md](assets/CREDITS.md).
Generated artwork is provided under CC BY 4.0. The sunset and rain themes use
NoobAI XL v1.1 with a style LoRA. The other illustrations use Anything V5 and
remain subject to CreativeML OpenRAIL-M restrictions.
