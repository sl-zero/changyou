# 畅游架构与数据流

本文是 0.1.0 的实现参考，说明分层、数据模型、进程/存档/备份三条主要流程，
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
  三个上下文属性访问；字体/颜色/尺寸集中在 `qml/theme/Theme.qml`。
- **src/app**：Qt 适配层。持有 `GameLibrary`，把 C++ 结果转成 `QVariantMap`/
  `QVariantList`；线程边界只在文件扫描与备份/还原，结果回到 GUI 线程后再改模型。
- **src/core**：纯 C++20/STL + Win32，不包含任何 Qt 头文件；可被 GoogleTest
  直接链接，`changyou_core` 是静态库。
- **third_party**：`nlohmann/json.hpp` 与 `miniz` 随仓库提供；Lucide SVG 在
  `assets/icons/`（不是 `third_party/`）。GoogleTest 仅测试用，默认
  FetchContent，离线时用脚本落到 `third_party/googletest-src`。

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

`<dataDir>/backups/<gameId>/<YYYYMMDD-HHMMSS>.zip`（文件名不含冒号）。
zip 内固定包含：

```text
changyou-backup.json       manifest
saves/<i>/<相对路径>       第 i 个 savePaths 目录下的文件
```

manifest 字段：`schemaVersion`、`gameId`、`gameName`、`createdAt`、`appVersion`
与 `sources[]`（`index`、`path`、`label`、`fileCount`、`sizeBytes`）。列表只读取
manifest，不读存档负载。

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
  AC->>WT: std::thread(waitForProcessTree)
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
reparse point（符号链接/junction）。

### 4.2 基线与差分

1. `captureBefore` 记录目录基线，再由 `SaveWatch` 使用异步
   `ReadDirectoryChangesW` 监听新增、修改和重命名后的专用存档文件。
   各根目录使用 32 KiB 缓冲区，整个会话最多记录 4096 条不同路径，仅驻留内存。
2. 向导与普通启动共用 `AppController::launchGame` 和进程树计时。关闭向导
   不会中断计时。分析时停止监听，取消时释放监听资源。
3. `findCandidates` 重新扫描，在当前仍然存在且满足深度与排除规则的文件中
   匹配通知。监听失败、缓冲区溢出或漏报时仍按基线和写入时间判断。通知无法
   证明写入进程的身份，用户需要确认候选。
4. 重叠根目录中的同一目录只统计一次。展示样本上限为 10，评分统计全部文件。
5. 存档目录名 +4，存档类扩展 +3，会话中变动的专用格式（如 `.sav`、
   `.rpgsave`、`.rmmzsave`）再加 4。路径含游戏名 +3，用户数据根 +2，
   1–200 文件且小于 200 MiB +2，本次修改、新建各 +2。缓存、日志等目录扣 5，
   全 CG、全存档或 backup 扣 3，文件数超过 500 扣 3。
6. 向导只显示本次会话新建或修改的目录。已有目录还需匹配游戏名、存档目录名
   或变化的专用存档。用户选择并确认后才写入 `savePaths`。

### 4.3 性能

`normalizeForCompare`（`weakly_canonical` + 小写）较贵。`findCandidates` 以
目录 UTF-8 路径为 key 缓存归一化结果，目录回调和该目录下每个文件复用同一个
key，不再逐文件规范化父目录。历史测量（引入目录监听前，真实用户配置，`logs/app.log`）：

- baseline：822–949 ms；analysis：2054–2171 ms；合计约 3 秒，低于 30 秒上限。
- 存档向导的 baseline/analysis 在 `SaveWizardController` 的 `std::thread` 中
  执行；添加游戏的文件夹扫描则在 `AppController` 中走 `QtConcurrent::run`。
  两者都在完成后回 GUI 线程发布结果；取消只丢弃结果（generation 校验），
  已开始的文件遍历可能仍会完成。

## 5. 备份与还原

### 5.1 创建

自动备份默认关闭。开启后，进程树正常结束且配置了存档路径时进入串行队列。
排队和执行期间，禁止重启对应游戏或变更其存档配置。目录为空时跳过自动备份。
如果最新归档的路径、文件数与字节数相符，逐项比较相对文件名和内容，完全一致
则跳过。手动备份和还原前快照始终创建。

1. 校验每个 `savePaths[i]` 存在且是目录；递归收集普通文件，跳过 reparse point。
2. 生成 manifest；用 miniz 以 deflate level 6 写入 `changyou-backup.json` 和
   `saves/<i>/<相对路径>`。
3. 先写 `<name>.zip.tmp`，flush 后用
   `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` 原子替换为
   `<name>.zip`。
4. 列表/保留策略：`BackupController::applyRetention` 使用
   `App.backupRetention`（5/10/20，0 = 不限；默认 10），超出删除最旧的 zip
   （只删 zip，不删目录）。备份窗口可手动删除单份 zip 或打开备份文件夹。

### 5.2 还原

1. 读取并校验 manifest 的 `schemaVersion`、`sources` 数量与目标数量一致，
   并逐项比较 `sources[i].path` 与当前目标路径（大小写/分隔符归一化）；不一致
   时在写入前拒绝。
2. 在写入任何目标前，对**每个** zip 条目做 `isSafeZipEntry`：拒绝空名、绝对
   路径、盘符、冒号、NUL 和任何 `..` 段；反斜杠按分隔符处理。
3. 解压到 `<dataDir>/backups/.tmp-<pid>-<tick>-<n>/`，再次用安全路径拼接，
   在首次写入前核对每组来源的索引、文件数和总字节数。失败时清理临时目录。
4. 还原前自动调用一次 `createBackup`（pre-restore 快照）；失败则中止还原。
   复制阶段失败时用该快照对同一组目标做一次 best-effort 回滚，再报告
   “还原失败，已尝试回滚”或“回滚失败”。
5. 把 `saves/<i>/` 内容复制到对应目标目录（覆盖同名文件，不删除目标中多出的
   文件）。复制成功后运行保留策略。
6. 游戏运行中禁止备份/还原；关闭对话框允许后台继续，处理期间阻止从应用内退出。

## 6. 封面与资源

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

启用 `CHANGYOU_UI_SMOKE` 后，CTest 还会在临时数据目录中运行两次 TestGame，
检查向导定位、进程树退出计时、自动备份与内容去重。Windows CI 会另外加载
完整 QML 窗口，切换主题并保存截图。预览包关闭测试入口后重新构建。
