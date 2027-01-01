# 畅游架构与数据流

本文是 0.2.0 的实现参考，说明分层、数据模型、进程/存档/备份三条主要流程，
以及构建与测试布局。此处只描述当前代码。

## 1. 分层

```mermaid
flowchart TB
  subgraph UI["QML 表示层 (qml/)"]
    Main["Main.qml\n窗口/标题栏/Hero/网格/托盘"]
    Dialogs["AddGameDialog / SaveWizardDialog\nBackupDialog / PropertiesDialog / SettingsDialog"]
    Components["GameCard / LibraryGrid / Sidebar\nHeroPanel / ContextMenu / AppIcon"]
  end

  subgraph APP["应用层 (src/app, Qt 允许)"]
    AppController["AppController\n库状态 / 启动 / 扫描 / 文件操作"]
    Model["GameListModel + HeroState\n视图过滤 / 排序 / Hero 状态机"]
    Wizard["SaveWizardController\n首次运行存档定位"]
    BackupCtl["BackupController\n异步备份/还原 + 保留策略"]
    Cover["CoverService\n图标/封面/Hero 图"]
  end

  subgraph CORE["核心层 (src/core, Qt-free)"]
    GameLibrary["GameLibrary + LibraryStore\nJSON 持久化 / 原子写 / .bak"]
    Scanner["ExeScanner\n候选 exe 扫描与评分"]
    Snapshot["SaveSnapshot + SaveLocator\n基线/重扫/候选评分"]
    Launcher["ProcessLauncher\nCreateProcessW + Job Object"]
    BackupSvc["BackupService\nzip 读写的 manifest/校验"]
    Path["PathUtils / TimeUtils / Logger / Ids"]
  end

  subgraph OS["Windows / 第三方"]
    Win32["Win32 API\nfile, process, shell, DWM, known folders"]
    Miniz["miniz 11.0.2 (MIT)"]
    Json["nlohmann/json 3.11.3 (MIT)"]
  end

  UI --> APP
  APP --> CORE
  CORE --> OS
  Miniz --> BackupSvc
  Json --> GameLibrary
  Json --> BackupSvc
```

- **QML**：只做呈现与交互，所有业务数据通过 `App`、`SaveWizard`、`Backup`
  三个上下文属性访问。`QmlBindings.h` 通过 `QML_FOREIGN` 和 `QML_SINGLETON`
  向 Qt 工具提供实际类型。工厂从当前引擎取回同一个 C++ 对象，所有权仍归宿主。
  主程序与测试共用一次注入，测试还会核对指针身份。颜色、字号和间距集中在 `qml/theme/Theme.qml`。
- **src/app**：Qt 适配层。持有 `GameLibrary`，把 C++ 结果转成 `QVariantMap`/
  `QVariantList`。进程跟踪、存档分析和备份操作由工作线程完成，回到 GUI 线程后再改模型。
- **src/core**：纯 C++20/STL + Win32，不包含任何 Qt 头文件；可被 GoogleTest
  直接链接，`changyou_core` 是静态库。
- **third_party**：`nlohmann/json.hpp` 与 `miniz` 随仓库提供；Lucide SVG 在
  `assets/icons/`（不是 `third_party/`）。GoogleTest 仅测试用，默认
  FetchContent，离线时用脚本落到 `third_party/googletest-src`。

### 1.1 卡片预览与主题过渡

`HeroState` 保存默认、预览与固定状态。`LibraryGrid` 为整个网格共用两个计时器。
指针在同一卡片停留 180 ms 后预览，移入间隙或移出卡片 250 ms 后恢复固定项，
没有固定项时回到默认页。短暂穿过间隙会取消返回计时。卡片只抬升图像层，
鼠标命中范围保持不变。右键菜单打开期间临时预览菜单目标，关闭后恢复原固定项。

方向键移动会滚动列表。网格按视口内的实际指针移动恢复悬停，避免静止的鼠标
选中滚到指针下方的卡片。键盘启动只接受当前列表可见的固定项或键盘选择。
搜索、排序、对话框和按钮各自处理输入。过滤或重置模型会取消旧卡片的延迟预览。

`HeroPanel` 异步加载两张主题插画，底图保持不透明，另一层在就绪后淡入淡出。
`Theme.rainMix` 在两组色板间连续过渡，默认 360 ms，减少动画时缩短到 140 ms。
此时控件跟随每一帧的主题色，暂停额外的颜色补间。侧栏悬停只改变浅色底纹的
不透明度。游戏专属图独立使用两层缓冲，只显示当前请求的结果。

## 2. 数据模型

### 2.1 `library.json`

文件位于数据目录根，UTF-8，根对象 `schemaVersion = 1`、`games = [...]`。
写入时先写临时文件，成功后替换；替换前把旧文件复制为 `library.json.bak`。
读取失败时尝试 `.bak`，两者都失败才报错。

每个 `Game` 字段：

| 字段 | 类型 | 说明 |
|---|---|---|
| `id` | string | UUID v4，库内唯一 |
| `name` | string | 显示名 |
| `executable` | string | exe 绝对路径（UTF-8） |
| `arguments` | string | 启动参数原文，按 Windows 命令行规则拼接 |
| `workingDirectory` | string | 工作目录；空则用 exe 父目录 |
| `coverPath` | string | 相对数据目录，如 `covers/<hash>.png` |
| `heroPath` | string | 相对数据目录；空时用内置 Hero 背景 |
| `savePaths` | array | `{path, label, primary}`，path 为绝对路径 |
| `favorite` | bool | 收藏 |
| `playtimeSeconds` | int64 | 累计秒数 |
| `lastPlayedAt` | string | ISO 8601；从未启动为空 |
| `addedAt` | string | ISO 8601 |
| `launchCount` | int | 启动次数 |
| `notes` | string | 预留备注 |
| `launchNote` | string | 最近一次启动失败的可读原因 |
| `missing` | bool | exe 缺失时置位，UI 显示“路径失效” |

### 2.2 备份

`<dataDir>/backups/<gameId>/<YYYYMMDD-HHMMSS>-<FILETIME>.zip`（文件名不含冒号）。
zip 内固定包含：

```text
changyou-backup.json       manifest
saves/<i>/<相对路径>       第 i 个 savePaths 目录下的文件
```

manifest 字段：`schemaVersion`、`gameId`、`gameName`、`createdAt`、`appVersion`
与 `sources[]`（`index`、`path`、`label`、`fileCount`、`sizeBytes`）。列表只读取
manifest，不读存档负载。清单只记录目录级信息，读写上限同为 4 MiB。
列出备份时会拒绝异常的来源索引、文件数和字节数字段。存档内容不受该清单大小限制。

## 3. 启动与进程树

```mermaid
sequenceDiagram
  participant UI as QML
  participant AC as AppController
  participant PL as ProcessLauncher
  participant OS as Windows
  participant WT as watcher thread

  UI->>AC: launchGame(id)
  AC->>AC: 校验 exe 存在
  AC->>PL: launchProcess(request)
  PL->>OS: CreateProcessW(CREATE_SUSPENDED)
  PL->>OS: CreateJobObjectW
  PL->>OS: AssignProcessToJobObject
  PL->>OS: ResumeThread
  PL-->>AC: LaunchHandle(job,pid)
  AC->>AC: markLaunched / setRunning(true)
  AC->>WT: std::jthread(waitForProcessTree)
  loop 每 250 ms
    WT->>OS: QueryInformationJobObject\nJobObjectBasicAccountingInformation
  end
  OS-->>WT: ActiveProcesses == 0
  WT->>AC: invokeMethod(GUI 线程)
  AC->>AC: seconds >= 10 时 recordSession
  AC->>AC: setRunning(false), 关闭 job handle
```

要点：

- `CREATE_SUSPENDED` 消除“子进程先于入 Job 创建”的竞态；入 Job 后再 `ResumeThread`。
- Job 不设置 `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`；关闭 handle 只停止跟踪，
  不会杀掉游戏或它派生的子进程。
- 轮询 `ActiveProcesses` 而不是只等主进程，能覆盖 launcher → 游戏本体这类
  多层进程树；游戏退出后记录整棵树的墙钟时长。
- 控制器销毁时请求停止轮询并等待线程退出。Job 查询失败时保留运行保护并提示用户，不启动自动备份。
- 少于 10 秒的会话只结束运行态，不写入 `playtimeSeconds`。

## 4. 存档定位

### 4.1 扫描根

`SaveWizardController::buildOptions` 收集：

- exe 所在目录；
- 工作目录（若非空）；
- Known Folders：Documents、Saved Games、Roaming AppData、Local AppData、
  ProgramData；
- `%USERPROFILE%\AppData\LocalLow`（没有对应 KNOWNFOLDERID）。

`maxDepth = 5`，跳过 `temp/packages/microsoft/google/...` 等目录；不跟随
reparse point（符号链接/junction）。基线、实时监听和差分都排除当前数据目录下的
`backups` 子树，避免其他游戏还原时产生的临时文件耗尽监听名额。按完整路径段比较，
同名的其他目录和 `backups-other` 不受影响。

### 4.2 基线与差分

1. `captureBefore` 记录目录基线，再由 `SaveWatch` 使用异步
   `ReadDirectoryChangesW` 监听新增、修改和重命名后的专用存档文件。
   各根目录使用 32 KiB 缓冲区，整个会话最多记录 4096 条不同路径，仅驻留内存。
2. 向导内启动与普通启动共用 `AppController::launchGame` 和进程树计时。
   关闭向导不会中断计时。外部启动时，用户等基线就绪后自行启动、存档、退出，
   再点击“分析外部存档”。此时从 `ready` 直接进入 `analyzing`，不持有外部
   进程句柄，不计时，也不触发自动备份。分析时停止监听，取消时释放监听资源。
3. `findCandidates` 重新扫描，在当前仍然存在且满足深度与排除规则的文件中
   匹配通知。监听失败、缓冲区溢出或漏报时仍按基线和写入时间判断。通知无法
   证明写入进程的身份，用户需要确认候选。
4. 重叠根目录中的同一目录只统计一次。展示样本上限为 10，评分统计全部文件。
5. 存档目录名 +4，存档类扩展 +3，会话中变动的专用格式（如 `.sav`、
   `.rpgsave`、`.rmmzsave`、`.pcsave`、`.pcgsave`）再加 4。
   对通用的 `.dat`，只有在 `save`、`saves`、`savedata`、`save_*`、`存档` 或 `セーブ`
   目录收到实际文件通知才给这项加分。路径含游戏名 +3，用户数据根 +2，
   1–200 文件且小于 200 MiB +2，本次修改、新建各 +2。缓存、日志等目录扣 5，
   全 CG、全存档或 backup 扣 3，文件数超过 500 扣 3。
6. 向导只显示本次会话新建或修改的目录。已有目录还需匹配游戏名、存档目录名
   或上面的存档变动证据。界面按展示顺序标出名次，默认不勾选。
   用户确认后才写入 `savePaths`。多选时排名最靠前的已选目录为主存档。
7. `AppController::setSavePaths` 返回本次更新是否成功。若备份锁或写盘失败
   拒绝了更新，即使原路径相同，向导也保留选择供重试。成功后写一条本机
   `Save selection` 日志，包含游戏 ID、来源、候选数和以 1 开始的勾选名次。
   来源为 `launcher`、`external` 或 `manual`，手动指定不带名次。
   该条记录不含路径。其他日志可能含本机路径。实际存档正确性仍需人工核对。

### 4.3 性能

`normalizeForCompare`（`weakly_canonical` + 小写）较贵。`findCandidates` 以
目录 UTF-8 路径为 key 缓存归一化结果，目录回调和该目录下每个文件复用同一个
key。目录监听先规范化根路径，再拼接经过大小写和分隔符转换的相对名。匹配事件时
同样复用目录键，减少逐文件查询。

存档向导的基线和差分在 `QtConcurrent::run` 中执行。更换游戏、取消、保存选择或销毁
控制器都会请求停止旧扫描。遍历在根目录和条目之间检查 `std::stop_token`，正在执行的
文件系统调用仍需返回。GUI 线程再次核对 generation，防止迟到的结果覆盖新会话。
添加游戏的文件夹扫描独立运行，使用自己的 generation。

## 5. 备份与还原

### 5.1 创建

自动备份默认关闭。开启后，进程树正常结束且配置了存档路径时进入串行队列。
排队和执行期间，禁止重启对应游戏或变更其存档配置。目录为空时跳过自动备份。
如果最新归档的路径、文件数与字节数相符，逐项比较相对文件名和内容，完全一致
则跳过。手动备份和还原前快照始终创建。

1. 存档根目录必须存在，使用绝对路径，不经过重解析点且不与备份目录重叠。枚举时跳过子树中的重解析点。
2. 记录文件集合、大小和最后写入时间。每次只打开一个源文件，只允许共享读取。
   如果文件仍被写入，或属性与枚举结果不同，终止本次备份。miniz 通过回调分块压缩到
   `<UUID>.tmp`，比较时流式解压并核对实际字节数、内容和 CRC。源文件被读取时，
   其他程序新开写句柄可能暂时失败。
3. 发布和判定重复前，重新枚举并比对文件集合及元数据。它无法提供跨文件的原子快照，
   同大小且保留时间戳的并发替换仍可能漏检。支持 `FileDispositionInfo` 时，先标记
   临时文件在关闭时删除。压缩、刷新和复核通过后才撤销标记，关闭文件并用
   `MoveFileExW(MOVEFILE_WRITE_THROUGH)` 发布。重名时递增时间后缀重试，保留原归档。
   不支持该标记时依靠析构清理。异常断电或撤销标记后中断仍可能留下临时文件。
   旧版秒级文件名仍可读取。列表只展示清单游戏 ID 与当前游戏一致的备份。
4. `BackupController` 把清单读取、删除和保留清理放在后台，同一时间只执行一个磁盘任务。
   切换游戏时立即清空旧结果。多次刷新仅继续读取最后一次请求的游戏，旧结果不会重新显示。
   `loading` 表示只读刷新，`busy` 包括等待执行的自动备份。游戏退出排队后立即锁定该游戏的存档。
5. `readListing` 在成功备份或还原后按保留数清理旧 ZIP（5、10、20 或不限，默认 10）。
   枚举不完整时不执行清理。部分文件被占用时，列表保留删除失败的条目并显示提示。
   窗口可手动删除单份 ZIP 或打开备份文件夹。右键菜单列出最近八份，其他记录可在备份管理窗口查看。

### 5.2 还原

1. 游戏运行或备份队列忙时禁止还原。列表会标记目录数量、路径或顺序不符的归档。
   确认后工作线程重新查找所选归档、核对当前路径，再创建还原前快照。任一步失败立即中止。
2. 核心层检查清单版本、游戏 ID 和来源，比较归一化的实际路径。逐项检查 ZIP 名称，
   拒绝绝对路径、盘符、冒号、NUL、路径穿越及结尾的点或空格。
3. 解压前按来源核对 ZIP 中央目录中的文件数和未压缩字节数。拒绝重复清单、额外来源和
   超出声明的内容。分块解压到 `<dataDir>/backups/.tmp-<pid>-<tick>-<n>/`，
   再次核对每组实际文件数和总字节数，防止同名条目覆盖后混入还原。所有目标均须通过
   检查，拒绝重解析点和多硬链接文件。
4. 将 `saves/<i>/` 复制到对应目录，覆盖同名文件，保留目标中的额外文件。
   校验失败时不写目标。复制失败时先尝试清理本次新增的文件，再由控制器用还原前快照
   尝试恢复。回滚失败会单独提示并保留快照。还原成功后才运行保留策略。
5. 关闭对话框允许后台继续工作。任务排队或执行时阻止从应用内退出。

## 6. 封面与资源

- 游戏卡片与 `AppController::gameDetails` 共用 `GameListModel::imageSize` 的图片尺寸缓存。
  切换收藏、更新时长不清空缓存。更换封面时只失效相关路径，F5 重新加载时全部重读。
  每行保存显示名称与折叠大小写的排序键，减少反复进行 UTF-8 转换。

- `CoverService` 用 Win32 图标/Shell API 读取 exe 图标；无图标时使用
  `assets/images/cover-fallback-0*.webp` 之一，并以 id 哈希稳定选择。
- 所有正式图片、Lucide SVG、应用 `.ico` 通过 `qt_add_resources`
  （前缀 `/assets`，`BASE assets`）编进 qrc，部署时不需要额外资源目录。
- 字体不打包，使用系统 `Microsoft YaHei UI`。

## 7. 构建与测试布局

```text
CMakeLists.txt
  changyou_core (STATIC)  src/core/*.cpp        Qt-free, links shell32/ole32/version/miniz
  changyou (WIN32 exe)    src/app/*.cpp + qml/   Qt Quick/QuickControls2/Svg/Concurrent
                           + qrc art/icons
  changyou.rc             generated from src/app/changyou.rc.in
                           icon + asInvoker/longPathAware manifest + VERSIONINFO
  TestGame                 tests/helper/TestGame.cpp   启动/长会话测试替身
  core_tests               tests/core/* + tests/app/test_hero_state.cpp
                           GTest::gtest_main + changyou_core
```

`gtest_discover_tests` 为每个用例注册 CTest，`ENVIRONMENT` 传入
`TEST_GAME_PATH`。测试覆盖路径/日志/库/扫描/进程/存档评分/
快照/备份（含 zip-slip、类型混淆 manifest、截断负载）/Hero 状态机。

`Packaging.PortableRoot` 在临时目录验证单层 `changyou/`、中文名和拒绝覆盖。
`Acceptance.SaveObservations` 使用合成日志测试重复操作、手动指定和候选排名。
`scripts/read-save-observations.ps1` 只读解析这些记录，输出中省略游戏名称、标识符和路径。

`Model.ImageCacheAndSorting` 验证名称排序、过滤、图片元数据和路径去重。
`Interaction.Pages` 与 `Interaction.CompactPages` 分别覆盖 1080×680 常规窗口和模拟
960×540 工作区，包括草稿保护、长路径、失效入口、空状态、还原前检查和菜单。
`Session.BackupListing` 验证列表切换、路径变更与删除部分失败后的实际状态。

启用 `CHANGYOU_UI_SMOKE` 后，`Interaction.Library` 和 `Interaction.SaveWizard`
使用 Qt Test 向离屏窗口发送鼠标和键盘事件，验证齿轮、排序、搜索、添加游戏后的默认
向导、外部写入和手动指定。文件选择器从返回值开始测试。测试向导通过
`ScanScope::GameFoldersOnly` 把扫描限制在测试游戏和工作目录，常规入口使用全部候选根。

`Interaction.HeroPreview` 与 `Interaction.Navigation` 复现卡片间隙、快速移入移出、
固定、筛选、右键菜单、滚动与键盘启动。`Interaction.Sidebar` 与
`Interaction.ThemeTransition` 用 `grabToImage()` 异步取得场景帧，按图像实际尺寸映射坐标，
检查悬停亮度、切换时的异常亮帧、控件颜色同步及快速反向切换。同步读取整个窗口会在
部分 D3D11 设备上阻塞渲染。离屏软件后端无法完整呈现 `MultiEffect` 插画，测试也检查
每个采样点是否有完整底图。检查实际插画效果时请在 Windows 图形后端运行
`--sidebar-smoke` 和 `--theme-smoke`。测试使用临时库和 `TestGame`。
[演示指南](demo-script.md) 说明了如何单独测量帧交换间隔。

CTest 还在临时目录用 TestGame 验证向导、进程树计时、
自动备份与去重、还原回滚以及多个游戏接连退出时的排队和解锁。Windows CI 还会加载
完整 QML 窗口并保存双主题截图。使用隔离的合成游戏库时，可将 `CHANGYOU_CAPTURE_SCENE`
设为 `library`、`properties` 或 `backup` 来检查第一张卡片及弹窗。
设置 `CHANGYOU_CAPTURE_MINIMUM=1` 可检查最小窗口。预览包关闭测试入口后重新构建。

### 7.1 可选的本机压力测试

`save_stress` 不参与默认构建、CTest 或便携打包。已配置 Windows 构建目录后，从项目根执行以下命令。

```powershell
cmake --build build --config Release --target save_stress
.\build\Release\save_stress.exe --large
.\build\Release\save_stress.exe --churn
.\build\Release\save_stress.exe --scan
.\build\Release\save_stress.exe --soak 1200 mixed
```

| 参数 | 输入及检查 |
| --- | --- |
| `--large` | 固定种子生成 100 MiB 低压缩率数据，测量创建、去重和还原，另行逐字节比较 |
| `--churn` | 写临时 ZIP 时新增槽位，要求拒绝发布且上一份备份仍可还原 |
| `--scan` | 在两个重叠根中写入 25,000 个干扰文件和 5,000 个槽位，分四轮检查计数与候选，单列写入时间 |
| `--soak 秒数 [mixed]` | 连续监听 64 个槽位，每轮写 8 个，每四轮提前释放一次快照。混合模式轮换 8 种扩展名，每 32 轮执行一次备份、去重、覆盖、还原和删除测试备份 |
| `--sample 目录` | 仅给出经授权、已隔离的单层普通文件副本。验证还原内容并模拟保留旧时间戳的改名，记录与 8 个干扰目录竞争的排名 |

每次运行在系统临时目录新建独立子目录，正常完成后清理。输出为逐行 JSON，检查失败返回非零。
`private_KiB` 是当前私有提交量，`peak_commit_KiB` 和 `peak_working_set_KiB` 是该测试进程
自启动以来的提交量和工作集峰值。比较峰值时应分别启动新进程。
