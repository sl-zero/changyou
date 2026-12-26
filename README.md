# 畅游 (ChangYou)

[简体中文](README.md) | [English](README.en.md)

Windows 本地游戏启动器。把散落在磁盘里的游戏收进一个轻盈的书架：左栏导航、
右侧游戏库、Hero 预览、双击启动，并支持存档定位、备份与还原。

版本 **0.1.0** · GPL-3.0

![樱色晚霞主题首页](docs/screenshots/home.png)

<details>
<summary>查看「雨幕蓝调」主题</summary>

![雨幕蓝调主题首页](docs/screenshots/rain.png)

</details>

## 功能

- **游戏库 / Hero**：库、最近、收藏三个视图；悬停卡片在 Hero 区预览，单击
  固定，双击启动。首页可直接切换「樱色晚霞」与「雨幕蓝调」，侧栏、卡片和弹窗同步换色。
- **添加游戏**：选择文件夹后异步扫描（可取消），按文件名、大小、产品名等
  信号排序候选 exe；也可直接选择 exe。添加时可填启动参数、工作目录、自定义
  封面；封面优先使用 exe 图标，低分辨率图标以模糊背景 + 居中图标呈现，完全
  没有图标时使用游戏名文字封面。
- **启动与时长**：Win32 `CreateProcessW` + Job Object 跟踪整个进程树；
  运行中卡片显示“运行中”，关闭游戏后记录本次游玩时长（少于 10 秒不记录）。
- **存档定位**：向导结合目录快照、文件修改时间和 Windows 目录变更通知，
  按文件类型、路径、会话内写入等线索排序，显示候选依据。目录通知无法区分
  写入进程，请确认后再保存路径。监听不可用时仍会比较快照。
- **退出时自动备份**（默认关闭）在设置中开启并配置存档目录后，保持畅游运行，
  游戏进程树退出时检查存档。空目录或与最新备份逐文件内容相同则跳过。
  通过存档向导启动也会计时。
- **备份 / 还原**：把存档目录打包为 zip（含 manifest），每个游戏默认最多保留
  10 份；还原前自动备份当前存档。条目路径做 zip-slip 校验，备份文件先写
  `.tmp` 再原子替换；游戏运行时禁止备份/还原。还原在写入前校验所有目录的
  文件数量与总字节数，保留目标目录中的额外文件。中途写入失败会尝试回滚。
- **搜索 / 排序 / 收藏 / 托盘 / DPI**：`Ctrl+F` 搜索，按名称/最近游玩/总时长/
  添加时间排序；`Ctrl+O` 添加，`F5` 重载库，`Shift+F10` 打开右键菜单；
  支持 125%/150% 分数缩放和 1080×680 最小窗口。

## 环境要求

- Windows 10 22H2+ / Windows 11 x64
- Visual Studio 2022（“使用 C++ 的桌面开发”工作负载）
- CMake 3.21+
- Qt 6.8.3 MSVC 2022 64-bit

构建使用 Qt Quick、QuickControls2、Svg、Concurrent 和 QuickEffects。
GoogleTest 由 CMake 拉取，也可用下面的脚本离线准备。

## 构建

安装 Qt（无需 Qt 账号，可选）：

```powershell
powershell -ExecutionPolicy Bypass -File scripts/install-qt.ps1
```

脚本默认安装到 `C:/Qt`，可用 `-QtRoot` 改到其他位置。然后配置、构建、测试：

```powershell
$env:QT_ROOT = "C:/Qt/6.8.3/msvc2022_64"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="$env:QT_ROOT"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

也可以使用 CMake Presets：

```powershell
cmake --preset windows-msvc-debug
cmake --build --preset debug
ctest --preset debug
```

如果 CMake 拉取 GoogleTest 时 GitHub 不可达：

```powershell
powershell -ExecutionPolicy Bypass -File scripts/fetch-googletest.ps1
```

然后重新执行配置。

## 运行

未部署时把 Qt 的 `bin` 放进 `PATH`：

```powershell
$env:PATH = "C:/Qt/6.8.3/msvc2022_64/bin;$env:PATH"
.\build\Release\changyou.exe
```

测试时可用独立数据目录，避免污染 `%APPDATA%`：

```powershell
$env:CHANGYOU_DATA_DIR = "$PWD\.testdata\scratch"
.\build\Release\changyou.exe
```

## 数据目录与便携模式

解析顺序：

1. 环境变量 `CHANGYOU_DATA_DIR`（绝对路径）；
2. exe 同目录存在 `portable.flag` 时，使用 `<exe 目录>\data`；
3. 否则使用 `%APPDATA%\ChangYou`。

目录包含 `library.json`、`library.json.bak`、`settings.json`、`covers/`、
`logs/app.log` 和 `backups/<gameId>/`。库文件与设置先写临时文件再原子替换；
库文件损坏时回退 `.bak`。

便携模式：把 `changyou.exe` 所在目录整体复制走，在 exe 旁新建空文件
`portable.flag`，数据就会写到同目录的 `data/`。

## 打包便携版

```powershell
powershell -ExecutionPolicy Bypass -File scripts/deploy.ps1
```

脚本执行 Release 构建、`windeployqt`、VC143 运行库和许可证文本复制，产物在
`dist/changyou/`（已 gitignore）。

## 测试

`core_tests` 使用 GoogleTest，并通过 `gtest_discover_tests` 注册到 CTest；
[Windows CI](.github/workflows/windows.yml) 构建 Debug 和 Release，
通过 `-DCHANGYOU_UI_SMOKE=ON` 加测向导启动、计时、备份去重并生成双主题截图。
`TestGame` 是启动/存档测试用的
辅助可执行文件。

## 目录结构

```text
src/core/   纯 C++20 + Win32（库、扫描、存档定位、备份、启动）
src/app/    Qt 适配层与控制器（AppController、模型、向导、封面）
qml/        Qt Quick 界面（主窗口、Hero、卡片、对话框、软控件）
tests/      GoogleTest 用例与 TestGame 辅助程序
assets/     AI 生成美术、Lucide 图标与来源记录
docs/       架构、演示脚本、美术生成记录
```

数据流以及存档/备份算法见 [docs/architecture.md](docs/architecture.md)；
出图记录见 [docs/art-prompts.md](docs/art-prompts.md)。

## 已知限制

- 存档定位是启发式；云存档或本次运行不写盘的游戏可能需要手动指定。
- 只备份本地存档目录，不读取 Steam/Epic 云存档。
- 不做注入、不集成 Locale Emulator、不绕过反作弊。
- 未打包字体，正文使用系统 `Microsoft YaHei UI` 兜底。
- 仅支持 Windows。

## 许可与素材

应用代码以 **GNU GPL v3.0** 发布，见 [LICENSE](LICENSE) 与
[COPYRIGHT](COPYRIGHT)。Qt 以 LGPL-3.0 动态链接。第三方声明见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)；素材来源、模型与许可见
[assets/CREDITS.md](assets/CREDITS.md)。生成图按 CC BY 4.0 提供。
晚霞、细雨主题使用 NoobAI XL v1.1 与风格 LoRA。其余插画使用 Anything V5，
继续遵守 CreativeML OpenRAIL-M 的使用限制。
