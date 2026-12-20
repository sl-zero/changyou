# 第三方软件与素材声明

畅游（ChangYou）0.1.0。应用代码以 GNU GPL v3.0 发布，全文见 [LICENSE](LICENSE)。
本文件汇总随应用分发或用于构建/测试的第三方组件与素材。若与上游许可证有冲突，
以上游许可证原文为准。

## 1. 应用代码

- 名称：ChangYou / 畅游
- 版本：0.1.0
- 许可：GNU General Public License v3.0（GPL-3.0）
- 版权：Copyright (C) 2026 ChangYou contributors
- 许可证全文：`LICENSE`（GNU 官方 GPL-3.0 文本）

## 2. Qt 6.8.3

- 用途：GUI、QML 引擎、Quick Controls、Svg、Concurrent、Qt Labs Platform
- 许可：**LGPL-3.0**（Qt 6.8 开源版；本应用仅动态链接）
- 链接方式：`dist/changyou/` 中的 `Qt6*.dll` 为 windeployqt 从 Qt 官方安装复制
  的未修改二进制；应用不静态链接 Qt，也不修改 Qt 源码。
- LGPL 合规说明：用户可以替换 `dist/changyou/` 下的 Qt DLL 以使用修改版 Qt；
  重新分发时请保留本声明与 Qt 许可证。
- Qt 许可证：
  - https://www.qt.io/licensing/open-source-lgpl-obligations
  - https://www.gnu.org/licenses/lgpl-3.0.html
- Qt 源码：
  - https://download.qt.io/official_releases/qt/6.8/6.8.3/submodules/
  - https://code.qt.io/cgit/qt/
- 使用的主要 Qt 模块：Core、Gui、Qml、Quick、QuickControls2、Svg、
  Concurrent（header-only `run()`，不单独分发 DLL）、Network、Widgets、
  Quick Effects、Quick Layouts、Labs Platform、Quick Dialogs。
- 随 `dist/changyou/` 分发的 Qt 库（windeployqt 输出）：
  `Qt6Core`、`Qt6Gui`、`Qt6Qml`、`Qt6QmlMeta`、`Qt6QmlModels`、
  `Qt6QmlWorkerScript`、`Qt6Quick`、`Qt6QuickControls2`、
  `Qt6QuickControls2Basic`、`Qt6QuickControls2BasicStyleImpl`、
  `Qt6QuickControls2FluentWinUI3StyleImpl`、`Qt6QuickControls2Fusion`、
  `Qt6QuickControls2FusionStyleImpl`、`Qt6QuickControls2Imagine`、
  `Qt6QuickControls2ImagineStyleImpl`、`Qt6QuickControls2Impl`、
  `Qt6QuickControls2Material`、`Qt6QuickControls2MaterialStyleImpl`、
  `Qt6QuickControls2Universal`、`Qt6QuickControls2UniversalStyleImpl`、
  `Qt6QuickControls2WindowsStyleImpl`、`Qt6QuickDialogs2`、
  `Qt6QuickDialogs2QuickImpl`、`Qt6QuickDialogs2Utils`、`Qt6QuickEffects`、
  `Qt6QuickLayouts`、`Qt6QuickShapes`、`Qt6QuickTemplates2`、`Qt6Svg`、
  `Qt6Widgets`、`Qt6OpenGL`、`Qt6Network`、`Qt6LabsPlatform`、
  `Qt6LabsFolderListModel`（均为 Qt 6.8.3，LGPL-3.0）。
- LGPL/GPL 全文随便携包放在 `dist/changyou/licenses/LGPL-3.0.txt` 与
  `dist/changyou/licenses/GPL-3.0.txt`。

## 3. nlohmann/json 3.11.3

- 用途：`library.json` 与备份 manifest 的解析/序列化
- 许可：MIT
- 版权：Copyright (c) 2013-2023 Niels Lohmann
- 来源：官方单头文件
  `https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp`
- 随仓库文件：`third_party/nlohmann/json.hpp`
  （SHA-256 `9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6`）
- 许可证：https://github.com/nlohmann/json/blob/v3.11.3/LICENSE.MIT

## 4. miniz 3.0.2

- 用途：备份 zip 的读写（deflate level 6）
- 许可：MIT
- 版权：Copyright 2013-2014 RAD Game Tools and Valve Software；
  Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC
- 来源：`https://codeload.github.com/richgel999/miniz/tar.gz/refs/tags/3.0.2`
- 随仓库目录：`third_party/miniz/`（含上游 `LICENSE`、`ChangeLog.md`；
  `MZ_VERSION` 为 11.0.2）
- 许可证：`third_party/miniz/LICENSE`，或
  https://github.com/richgel999/miniz/blob/3.0.2/LICENSE

## 5. GoogleTest 1.15.2

- 用途：仅测试（`core_tests`），不随 `dist/changyou/` 分发
- 许可：BSD-3-Clause
- 版权：Copyright 2008, Google Inc.
- 获取：CMake FetchContent，或 `scripts/fetch-googletest.ps1` 下载到
  `third_party/googletest-src/`（gitignored）
- 来源：https://github.com/google/googletest/tree/v1.15.2
- 许可证：https://github.com/google/googletest/blob/v1.15.2/LICENSE

## 6. Lucide Static 1.88.0

- 用途：`assets/icons/*.svg` 线性图标（库、最近、收藏、添加、设置、窗口控制、
  存档/备份等）
- 许可：ISC；其中部分图标派生自 Feather，适用 MIT
- 版权：Copyright (c) 2026 Lucide Icons and Contributors；
  Feather 部分 Copyright (c) 2013-present Cole Bemis
- 来源：固定版本 `https://unpkg.com/lucide-static@1.88.0/icons/<name>.svg`
- 许可证全文：`assets/icons/LICENSE`（ISC + Feather MIT 清单）
- 说明：本仓库**没有**打包 Phosphor 图标；计划文档中的 Phosphor 条目未实际使用。

## 7. 字体

- 本版本**未打包任何字体**。
- UI 使用系统 `Microsoft YaHei UI`（微软雅黑 UI）兜底；该字体随 Windows 提供，
  不随本应用分发，因此不附带 OFL 字体许可证。
- 非中文 Windows 上可能回退到其他系统字体，字形与行高会不同。

## 8. AI 美术素材

- 文件：`assets/images/*.webp`、`assets/images/logo-emblem.png`（以及由其生成的
  `assets/icons/changyou.ico`）
- 生成方式：本机 AUTOMATIC1111 Stable Diffusion WebUI 1.10.1。
  两张主题默认页使用 NoobAI XL v1.1 和本地 LoRA `BishoujoMangekyou_ILXL`，其余插画使用 Anything V5（SD1.5）。LoRA 不随项目分发，其许可尚未独立核实。
- Anything V5 模型许可：**CreativeML OpenRAIL-M**
  - 模型卡：https://civitai.com/models/9409
  - 许可证：https://huggingface.co/spaces/CompVis/stable-diffusion-license
- 生成图许可：本项目将上述生成图按 **CC BY 4.0** 提供（署名：ChangYou
  contributors，https://creativecommons.org/licenses/by/4.0/）。
  Anything V5 生成图继续遵守 OpenRAIL-M 的使用限制。
  NoobAI XL v1.1 的[模型卡](https://huggingface.co/Laxhar/noobai-XL-1.1)标注为 `fair-ai-public-license-1.0-sd`。
- 完整模型、seed、prompt、参数、后处理与已知瑕疵：`assets/CREDITS.md`
  提示词文档：`docs/art-prompts.md`。
- 原始未裁切变体保存在 `assets/raw/`（gitignored，不随仓库/发行版分发）。

## 9. 运行时与 Windows 组件

- **MSVC 运行库**：`dist/changyou/` 随包提供
  `msvcp140.dll`、`msvcp140_1.dll`、`msvcp140_2.dll`、`vcruntime140.dll`、`vcruntime140_1.dll`，由 Visual Studio
  2022 的 `VC/Redist/MSVC/<ver>/x64/Microsoft.VC143.CRT` 复制。它们是 Microsoft
  Visual C++ 可再发行组件，按 Microsoft 的 Visual Studio 许可条款再分发；
  目标系统仍需 Windows 10 22H2+/11 自带的 Universal CRT。
- **DirectX/D3D**：`D3Dcompiler_47.dll` 由 windeployqt 从 Qt/Windows SDK 复制，
  属于 Microsoft DirectX 可再发行组件。
- **软件 OpenGL**：`opengl32sw.dll` 为 Qt 随附的 Mesa/llvmpipe 软件渲染器，
  遵循其上游许可（Mesa 的 MIT 风格许可）；仅在无可用 GPU 驱动时使用。
- Windows SDK / Visual Studio 2022：仅构建期使用，不随仓库提交。
- 本项目没有运行时网络请求，也没有遥测。
- 如发现遗漏的第三方代码或素材，请在仓库 issue 中指出，我们会补充声明。

## 10. 项目版权

- `COPYRIGHT` 与 `licenses/COPYRIGHT`：Copyright (C) 2026 ChangYou contributors。
- 应用代码 GPL-3.0；第三方与素材许可以上各节为准。
