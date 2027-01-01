# 畅游 (ChangYou)

[简体中文](README.md) | [English](README.en.md)

Windows 本地游戏启动器。把散落在磁盘里的游戏收进一个轻盈的书架：左栏导航、
右侧游戏库、Hero 预览、双击启动，并支持存档定位、备份与还原。

[下载 v0.2.0 Windows x64 便携版](https://github.com/sl-zero/changyou/releases/download/v0.2.0/ChangYou-0.2.0-win64.zip) · [更新说明](https://github.com/sl-zero/changyou/releases/tag/v0.2.0) · GPL-3.0

解压后打开 `changyou/changyou.exe`。便携版默认将游戏库和备份保存在程序旁的 `data/` 中。
从旧版升级时请先关闭畅游，备份原数据目录，并将新版解压到新位置。
如需沿用 `%APPDATA%\ChangYou` 游戏库，请在首次启动前移除新版目录里的 `portable.flag`。

![樱色晚霞主题首页](docs/screenshots/home.png)

<details>
<summary>查看「雨幕蓝调」主题</summary>

![雨幕蓝调主题首页](docs/screenshots/rain.png)

</details>

## 用示例库体验

[三分钟演示指南](docs/demo-script.md) 使用项目自带的 `TestGame`，在独立目录中完成
启动计时、定位存档、备份和还原。下图中的游戏名、时长和归档均为演示数据。

![樱色晚霞主题的六款示例游戏](docs/screenshots/library.png)

<details>
<summary>观看 10 秒操作演示，了解主题切换、悬停预览和单击固定</summary>

![切换为雨幕蓝调，预览后移出回到首页，固定一张卡片再临时预览另一张](docs/screenshots/interaction.webp)

</details>

<details>
<summary>查看「雨幕蓝调」下的备份管理窗口</summary>

![雨幕蓝调主题的示例备份列表](docs/screenshots/backups.png)

</details>

## 功能

- **游戏库与预览**　悬停卡片可在上方预览，移到卡片间隙或移出游戏库后回到首页。
  单击固定后，可以继续预览其他卡片，移开时会回到固定的游戏。按 `Esc` 取消固定，
  双击卡片直接启动。首页可在「樱色晚霞」和「雨幕蓝调」之间平滑切换。
- **添加游戏**：选择文件夹后异步扫描（可取消），按文件名、大小、产品名等
  信号排序候选 exe；也可直接选择 exe。添加时可填启动参数、工作目录、自定义
  封面；封面优先使用 exe 图标，低分辨率图标以模糊背景 + 居中图标呈现，完全
  没有图标时使用游戏名文字封面。
- **启动与时长**：Win32 `CreateProcessW` + Job Object 跟踪整个进程树；
  运行中卡片显示“运行中”，关闭游戏后记录本次游玩时长（少于 10 秒不记录）。
- **存档定位**：向导结合目录快照、文件修改时间和 Windows 目录变更通知，
  展示目录排名及写入依据。通知无法区分写入进程，候选默认不勾选。
  核对后选中正确目录并保存。多选时，排名最靠前的已选目录为主存档。
  监听不可用时仍会比较快照，找不到时可手动指定。
- **从其他入口启动**时，先打开“定位存档”，等“分析外部存档”按钮出现。
  保持向导打开，从平时的入口启动游戏，实际存档并退出后再点该按钮。
  外部启动只用于定位，畅游无法跟踪其运行状态、计时或在退出时自动备份。
  备份或还原前请自行确认游戏已经完全退出。
- **退出时自动备份**（默认关闭）在设置中开启并配置存档目录后，保持畅游运行，
  游戏进程树退出时检查存档。空目录或与最新备份逐文件内容相同则跳过。
  通过存档向导启动也会计时。
- **备份 / 还原**：把存档目录打包为 zip（含 manifest），每个游戏默认最多保留
  10 份；还原前自动备份当前存档。条目路径做 zip-slip 校验，备份文件先写
  `.tmp` 再原子替换；游戏运行时禁止备份/还原。还原在写入前校验所有目录的
  文件数量与总字节数，保留目标目录中的额外文件。中途写入失败会尝试回滚。
- **键盘操作**　按 `Ctrl+F` 搜索，`Ctrl+O` 添加，`F5` 重载。方向键选择游戏，
  `Enter` 或空格启动已固定的游戏，没有固定时启动方向键选中的游戏。
  `Shift+F10` 或菜单键打开游戏菜单。输入搜索词时，`Esc` 会先清空搜索。
- **浏览与显示**　支持最近游玩、收藏、四种排序、托盘、125% 和 150% 缩放，
  常规最小窗口为 1080×680。小屏幕会按桌面可用区域适当缩小。
- **属性编辑**　切换到存档定位、备份管理或关闭窗口前，可保存草稿、放弃修改或继续编辑。
  还原确认会列出目标文件夹，路径或顺序与备份不符时会提示核对。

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

脚本默认用 `build/portable` 构建 Release，关闭界面测试入口，复制 Qt、VC143 运行库与
许可证，并创建空的 `portable.flag`。首次打包输出 `dist/changyou/` 和
`dist/ChangYou-win64.zip`。直接解压到任意空目录，只会出现一个 `changyou/` 文件夹。
运行其中的 `changyou.exe`，个人数据会保存在其旁边的 `data/` 下。

再次使用默认命令会保留旧产物并建立时间戳目录。可用 `-QtDir`、`-BuildDir`、
`-DistDir` 和 `-ArchivePath` 指定路径。自定义输出目录和 ZIP 路径必须尚未使用。
脚本在生成 ZIP 后逐文件比对 SHA-256，拒绝包含本机数据、测试程序或链接的目录。

## 测试

`core_tests` 使用 GoogleTest，由 `gtest_discover_tests` 注册到 CTest。
[Windows CI](.github/workflows/windows.yml) 构建 Debug 和 Release，Release 另存两套主题截图。
要在本地加测交互、计时、备份去重和还原回滚，使用包含 Qt Test 的 Qt 安装，
在构建命令中给 CMake 配置步骤加上 `-DCHANGYOU_UI_SMOKE=ON`，
并在运行 CTest 前将 Qt 的 `bin` 加到 `PATH`。
交互测试使用临时游戏库、`TestGame` 和模拟输入，跳过原生文件选择窗口。
制作便携包时使用单独的构建目录，并保持 `CHANGYOU_UI_SMOKE=OFF`。
运行 `cmake --build build --config Release --target all_qmllint` 可检查 QML 类型和绑定。
CTest 还会使用临时数据检查便携包目录结构和存档选择记录的脱敏处理。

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
