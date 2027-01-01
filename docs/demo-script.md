# 畅游三分钟演示

演示使用项目自带的 `TestGame.exe`。每次运行准备脚本都会生成独立的六款示例游戏，
名称、封面、历史时长均为展示数据。所有演示写入都应位于本次的 `.testdata/demo-…` 目录。
请只在本次生成的示例库中改写和还原测试存档。

[观看约 10 秒的实际窗口录制](screenshots/interaction.webp)。录制使用单独的六张示例卡片，
光标和点击标记由 Qt Test 演示程序绘制。

## 准备

先按 [README](../README.md) 完成 Release 构建。在项目根目录打开 PowerShell。
若 Qt 不在示例位置，把第一行换成本机的 Qt 安装目录。

```powershell
$env:QT_ROOT = "C:/Qt/6.8.3/msvc2022_64"
$env:PATH = "$env:QT_ROOT/bin;$env:PATH"
$demo = & .\scripts\new-demo-library.ps1 -ErrorAction Stop
if (!$demo.DataDir -or !(Test-Path -LiteralPath "$($demo.DataDir)\library.json")) {
    throw "Demo library unavailable"
}
$oldData = $env:CHANGYOU_DATA_DIR
try {
    $env:CHANGYOU_DATA_DIR = $demo.DataDir
    Start-Process -FilePath "$PWD\build\Release\changyou.exe"
} finally {
    $env:CHANGYOU_DATA_DIR = $oldData
}
$demo
```

保留这个终端。确认界面中有“暮色航线”等六张卡片，设置里的数据目录与
`$demo.DataDir` 一致。脚本不会启动游戏，演示结束后日常库仍使用原来的设置。

![示例游戏库](screenshots/library.png)

## 0:00–0:35　选中卡片

切换一次主题，悬停卡片再移到卡片间隙，观察上方回到首页。
单击“暮色航线”固定，预览另一张卡片后移开，确认上方回到“暮色航线”。
点击齿轮查看属性和工作目录，
按 Esc 关闭。按 Ctrl+F 搜索“暮色”，再按 Esc 恢复列表。
打开排序下拉框，用方向键移动高亮，回车确认。需要时重新选中“暮色航线”。

## 0:35–1:20　观察一次写入

点“定位存档”，等基线完成后在向导里点“启动游戏”。TestGame 会在自己的
工作目录写入 `save/slot1.sav`，运行约 12 秒后退出。向导自动分析。
核对写入依据和候选路径，只勾选 `$demo.Slot` 所在的 `save` 目录并点“保存”。

```powershell
$slot = Get-Item -LiteralPath $demo.Slot -ErrorAction Stop
if ($slot.Directory.Parent.FullName -ne (Join-Path (Split-Path $demo.DataDir) $demo.Game)) {
    throw "Unexpected demo slot"
}
$before = (Get-FileHash -LiteralPath $slot.FullName -Algorithm SHA256).Hash
Get-Content -LiteralPath $slot.FullName
```

原始内容应为 `save`。可以说明快照和目录通知能提供写入线索，最终由用户核对。

## 1:20–2:30　备份并验证还原

右键“暮色航线”选择“备份存档”，等“存档备份完成”提示。
确认当前终端的 `$slot` 是刚才的演示文件，再改写该文件。

```powershell
[IO.File]::WriteAllText($slot.FullName, "demo-change")
(Get-FileHash -LiteralPath $slot.FullName -Algorithm SHA256).Hash -ne $before
```

应显示 `True`。右键选择“还原存档”，选中刚创建的备份。确认目标是本次
示例目录后再点“还原”。等待完成提示，执行以下检查。

```powershell
(Get-FileHash -LiteralPath $slot.FullName -Algorithm SHA256).Hash -eq $before
Get-Content -LiteralPath $slot.FullName
```

应依次显示 `True` 和 `save`。还原前会生成当前存档的快照。
可在属性页打开备份窗口，说明手动备份、还原前快照以及保留份数。
下图使用了另外准备的三份演示归档，新库起初没有备份。

![备份管理窗口](screenshots/backups.png)

## 2:30–3:00　说明适用范围

- 由畅游启动时，Job Object 跟踪进程树，运行不足 10 秒的会话不计时。
- 使用其他启动器时，等基线就绪后保持向导打开，保存并退出游戏后再点
  “分析外部存档”。外部启动的进程不受畅游跟踪，手动操作前需确认游戏已经退出。
- 自动备份默认关闭。开启后，空存档和内容与最新归档相同的自动备份会跳过。
- 演示完关闭畅游。再次运行准备脚本会创建新的目录，便于重新演示。

## 录制交互动图（可选）

在启用 `-DCHANGYOU_UI_SMOKE=ON` 的 Release 构建中运行以下命令。
沿用准备步骤的 Qt 环境。测试会创建临时游戏库，在空目录内生成 960×600 的
PNG 序列。文件名为帧号和距开头的毫秒数，合成时用相邻时间戳之差作为帧时长。
预览包不包含该录制入口。

```powershell
$oldMotion = $env:CHANGYOU_MOTION_DIR
try {
    $frames = New-Item -ItemType Directory -Path (".testdata/tour-" + [guid]::NewGuid().ToString("N"))
    $env:CHANGYOU_MOTION_DIR = $frames.FullName
    $tour = Start-Process -FilePath "$PWD/build/Release/changyou.exe" -ArgumentList "--tour-smoke" -PassThru -Wait -WindowStyle Hidden
    if ($tour.ExitCode) { throw "Tour failed with exit code $($tour.ExitCode)" }
    $frames.FullName
} finally {
    $env:CHANGYOU_MOTION_DIR = $oldMotion
}
```

## 测量主题切换（可选）

在同一测试构建上加 `--timings-only` 可以跳过截图和编码。测试会创建六款示例游戏，
打开 1280×800 窗口，等待 800 毫秒后交替切换六次，按 `QQuickWindow::frameSwapped`
记录每次过渡的 Qt 帧交换次数、换算速率、P95 和最长间隔（毫秒）。统计包含首尾等待。
窗口合成、显示器刷新率和显卡驱动都可能影响实际观感。测量时请避免操作窗口或运行其他高负载任务。

```powershell
$oldLogging = $env:QT_FORCE_STDERR_LOGGING
try {
    $log = Join-Path $env:TEMP ("changyou-motion-" + [guid]::NewGuid().ToString("N") + ".log")
    $env:QT_FORCE_STDERR_LOGGING = "1"
    $run = Start-Process -FilePath "$PWD/build/Release/changyou.exe" -ArgumentList "--tour-smoke","--timings-only" -PassThru -Wait -WindowStyle Hidden -RedirectStandardError $log
    if ($run.ExitCode) { throw "Measurement failed. See $log" }
    Get-Content -LiteralPath $log | Select-String "Theme run="
} finally {
    $env:QT_FORCE_STDERR_LOGGING = $oldLogging
}
```
