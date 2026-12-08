# 畅游素材来源与许可

本文件记录 `assets/images/` 中每张正式素材的模型、seed、完整 prompt、参数、
生成日期与许可，以及 `assets/icons/` 的第三方图标来源。原始变体与
参考图保存在 `assets/raw/`（gitignore，不随仓库分发）。

## 0. 许可约定

- **生成图**（`assets/images/*.webp`、`assets/images/logo-emblem.png` 及其派生的
  `assets/icons/changyou.ico`）：按 **CC BY 4.0** 提供，署名
  “ChangYou contributors”，https://creativecommons.org/licenses/by/4.0/。
- **生成模型**：Anything V5 的模型许可为 **CreativeML OpenRAIL-M**
  （模型卡 https://civitai.com/models/9409）。OpenRAIL-M 的使用限制继续适用于
  上述生成图；生成图不得用于该许可禁止的用途。
- **Lucide 图标**：ISC；Feather 派生部分 MIT，全文见 `assets/icons/LICENSE`。
- 本文件与 README / THIRD_PARTY_NOTICES.md 使用同一套许可表述。

## 1. 生成环境

| 项目 | 值 |
|---|---|
| 生成日期 | 2026-12-06 |
| 工具 | 本机 AUTOMATIC1111 Stable Diffusion WebUI 1.10.1（秋叶整合包） |
| API | `http://127.0.0.1:7860/sdapi/v1/txt2img` |
| 模型 | Anything V5，`sd1.5\anything-v5.safetensors [7f96a1a9ca]` |
| 模型许可 | CreativeML OpenRAIL-M；模型卡 https://civitai.com/models/9409 |
| 采样器 | Euler a |
| Clip skip | 2 |
| Hires fix | 1.5×，denoise 0.40，`R-ESRGAN 4x+ Anime6B` |
| 后续处理 | Pillow 12.2.0：Lanczos 缩放、轻度色板校色、Logo 边缘 flood-fill 抠图 |
| 未使用 | EasyNegative、ADetailer、Ultimate SD Upscale、任何云端图像服务 |

生成脚本：`scripts/generate_art.py`；提示词与参数完整文档：
`docs/art-prompts.md`。所有素材均可用脚本按 seed 复现。

2026-12-08 新增的两张主题默认页使用 **ControlNet scribble_xdog**
（模型 `control_v11p_sd15_scribble_fp16 [4e6af23e]`）加手绘布局草图，
把人物/桌面/碟架固定在右侧、左侧留出 UI 文字空间；参数为 800×480 底图、
34 steps、CFG 7.5、Hires 1.5×、denoise 0.44。

## 2. 固定提示词

**Style block（所有资产，Logo 使用第 4.1 节变体）**

```text
anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

**Negative prompt（所有资产）**

```text
lowres, bad anatomy, bad hands, extra fingers, missing fingers, text, watermark, signature, jpeg artifacts, blurry, oversaturated, harsh shadows
```

资产专属负面词见各节。

## 3. 正式素材总表

| 文件 | 尺寸 | Seed | Steps | CFG | 底图 | 参考 |
|---|---|---:|---:|---:|---|---|
| `logo-emblem.png` | 256×256 RGBA | 20261209 | 28 | 7.0 | 512×512 | 无 |
| `hero-default.webp` | 2560×1440 | 20261306 | 26 | 7.0 | 768×432 | 无 |
| `empty-library.webp` | 1600×1000 | 20261406 | 26 | 7.0 | 768×512 | hero 20261306 `reference_only` |
| `default-page.webp` | 2000×1200 | 20261507 | 26 | 7.0 | 768×432 | hero 20261306 `reference_only`（旧版，保留但不再引用） |
| `default-page-pink.webp` | 2000×800 | 2026120863 | 34 | 7.5 | 800×480 | ControlNet scribble_xdog + 布局草图 |
| `default-page-blue.webp` | 2000×800 | 2026120861 | 34 | 7.5 | 800×480 | ControlNet scribble_xdog + 布局草图 |
| `cover-fallback-01.webp` | 600×900 | 20261606 | 26 | 7.0 | 512×768 | 无 |
| `cover-fallback-02.webp` | 600×900 | 20261707 | 26 | 7.0 | 512×768 | 无 |
| `cover-fallback-03.webp` | 600×900 | 20261807 | 26 | 7.0 | 512×768 | 无 |
| `cover-fallback-04.webp` | 600×900 | 20261906 | 26 | 7.0 | 512×768 | 无 |
| `cover-fallback-05.webp` | 600×900 | 20262008 | 26 | 7.0 | 512×768 | 无 |
| `cover-fallback-06.webp` | 600×900 | 20262108 | 26 | 7.0 | 512×768 | 无 |

`reference_only` 参数：module=`reference_only`，model=`None`，weight=`1.0`，
guidance_start=`0.0`，guidance_end=`0.35`，resize_mode=`Crop and Resize`，
control_mode=`Balanced`，pixel_perfect=`true`。

## 4. 各素材完整记录

### 4.1 `logo-emblem.png`（256×256，透明）

- Seed: 20261209；Steps 28；CFG 7.0；底图 512×512；Hires 1.5×；denoise 0.40
- 后处理：从四角 flood-fill 抠除纯白背景，1.2px 羽化，自动裁边，正方形补边；
  最终按 Lanczos 缩放为 256×256（原 1024×1024 生成图仅存于 gitignored 的
  `assets/raw/logo/`，避免 1.08MB 的 qrc 资源只为 30px 显示）
- Prompt（实际发送）：

```text
(masterpiece, best quality), anime emblem, a single stylized game controller resting on a small open book, heart-shaped glossy charm, pastel pink and light blue, lavender ribbon, soft white glow, flat vector-like anime illustration, centered symmetrical composition, plain pure white background, no characters, isolated emblem, no letters, no text, no watermark, no signature, no extra objects, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, isolated emblem, no letters, no text, no watermark, no signature, no extra objects
```

- Negative 追加：`background scenery, human, character, multiple controllers, frame, border, letters, words, drop shadow, 3d render`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.2 `hero-default.webp`（2560×1440）

- Seed: 20261306；Steps 26；CFG 7.0；底图 768×432；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
(depth of field), wide anime landscape background, bright airy pastel daytime, the left half of the image is completely empty soft blue and pink sky with a few petals, a small elegant fantasy library pavilion with arched windows, bookshelves and glowing paper lanterns on the right third, distant floating islands, soft clouds, gentle sunlight, clean uncluttered composition, no characters, no people, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`left side clutter, crowd, frame, border, letters, words, typography, writing, signature`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.3 `empty-library.webp`（1600×1000）

- Seed: 20261406；Steps 26；CFG 7.0；底图 768×512；Hires 1.5×；denoise 0.40
- ControlNet：`reference_only`，参考 `assets/raw/hero/20261306.png`
- Prompt（实际发送）：

```text
anime background, cozy empty wooden bookshelf in a light pastel room, a few floating books, soft sparkles and petals, pale pink and baby blue palette, cream white floor, delicate lineart, gentle rim light, centered composition, no characters, no people, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.4 `default-page.webp`（2000×1200）

- Seed: 20261507；Steps 26；CFG 7.0；底图 768×432；Hires 1.5×；denoise 0.40
- ControlNet：`reference_only`，参考 `assets/raw/hero/20261306.png`
- Prompt（实际发送）：

```text
wide anime background, a small floating island with an arched pastel library, glowing books, floating lanterns, soft clouds and sparkles, twilight sky in lavender and periwinkle, gentle glow, delicate lineart, dreamy atmosphere, no characters, no people, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.5 `cover-fallback-01.webp`（600×900）

- Seed: 20261606；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, riverside path with cherry blossom trees, pink petals floating on water, pastel pink and peach sky, distant red torii gate, soft morning light, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.6 `cover-fallback-02.webp`（600×900）

- Seed: 20261707；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, seaside lighthouse on a small grassy hill, calm turquoise ocean, white clouds, clear blue sky gradient, pastel blue palette, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.7 `cover-fallback-03.webp`（600×900）

- Seed: 20261807；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, moonlit castle on a floating island, large crescent moon, lavender night sky, glowing stars and fireflies, purple pastel palette, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）
- 已知瑕疵：画面中有两轮月亮（AI 常见的重复天体），当前仅在 3:4 封面小尺寸
  显示，未影响可读性；如后续重生成可修正。

### 4.8 `cover-fallback-04.webp`（600×900）

- Seed: 20261906；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, enchanted mint green forest path, glowing mushrooms, soft sunbeams through leaves, pastel green and aqua palette, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.9 `cover-fallback-05.webp`（600×900）

- Seed: 20262008；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, old countryside train station at sunset, flower field, peach and coral sky, floating dandelion seeds, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）
- 已知瑕疵：天空有若干细长条纹（AI 伪影），在 3:4 封面小尺寸下不明显；
  未重生成。

### 4.10 `cover-fallback-06.webp`（600×900）

- Seed: 20262108；Steps 26；CFG 7.0；底图 512×768；Hires 1.5×；denoise 0.40
- Prompt（实际发送）：

```text
anime background, snowy shrine on a frozen lake, pale aurora in cyan and blue, falling snow, pastel winter palette, no characters, no text, anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

- Negative 追加：`people, character, crowd, frame, border, letters, words`
- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

### 4.11 主题默认页（2026-12-08，2000×800）

两张图共用同一宽幅构图：左侧空墙留 UI 文字空间，右侧黑长直少女坐在电竞椅上、
面对显示器，右边是装满实体游戏盒的立架，背后是落地窗。粉色版为晚霞，
蓝色版为细雨。ControlNet 参数：module=`scribble_xdog`，
model=`control_v11p_sd15_scribble_fp16 [4e6af23e]`，weight=`0.72`，
guidance_start=`0.0`，guidance_end=`0.7`，resize_mode=`Crop and Resize`，
control_mode=`Balanced`，pixel_perfect=`true`。底图 800×480，Hires 1.5×，
denoise 0.44，steps 34，CFG 7.5，Euler a，clip skip 2。

**`default-page-pink.webp`** — Seed 2026120863

```text
(masterpiece, best quality, ultra-detailed), anime illustration, cozy game room at sunset, warm pink and peach sunset light, glowing orange-pink sky and clouds outside the open floor-to-ceiling window, golden hour rim light, soft lens glow, dreamy atmosphere, (a beautiful anime girl with long straight black hair:1.3), seen from behind, sitting on a pink gaming chair, facing a computer monitor with a glowing screen, oversized cream knit sweater, headphones around her neck, wooden desk with keyboard and mouse, a tall floor-standing shelf filled with colorful physical game cases and game boxes on the right, left third is a plain empty wall washed by soft light, soft warm monitor glow, detailed hair strands, detailed knit texture, cinematic lighting, depth of field, no text, no logo
```

Negative：

```text
lowres, worst quality, low quality, bad anatomy, bad hands, extra fingers, missing fingers, deformed, blurry, jpeg artifacts, text, watermark, signature, logo, letters, words, readable text, books, bookshelf, multiple girls, face visible, looking at viewer, cleavage, nsfw, frame, border, blue, rain, wet, overcast, grey, night, sci-fi, grid, space, stars, neon lines, plant, picture frame, speakers, red hair, brown hair, pink hair, teal chair, harsh shadows, oversaturated
```

**`default-page-blue.webp`** — Seed 2026120861

```text
(masterpiece, best quality, ultra-detailed), anime illustration, cozy game room at blue hour, heavy rain outside, water droplets and rain streaks on the floor-to-ceiling window, blurred city bokeh, cool blue and grey palette, a beautiful anime girl with long straight black hair, seen from behind, sitting on a pastel gaming chair, facing a computer monitor, oversized cream knit sweater, headphones around her neck, wooden desk with keyboard and mouse, a tall floor-standing shelf filled with colorful physical game cases and game boxes on the right, left third is a plain wall with soft light, soft cyan monitor glow, wet reflections, detailed hair strands, detailed knit texture, cinematic lighting, depth of field, no text, no logo
```

Negative：

```text
lowres, worst quality, low quality, bad anatomy, bad hands, extra fingers, missing fingers, deformed, blurry, jpeg artifacts, text, watermark, signature, logo, letters, words, readable text, books, bookshelf, multiple girls, face visible, looking at viewer, cleavage, nsfw, frame, border, pink, sunset, warm light, orange, sci-fi, grid, space, stars, neon lines, plant, harsh shadows, oversaturated
```

- 生成图许可：CC BY 4.0（署名 ChangYou contributors）；模型许可：CreativeML OpenRAIL-M（其使用限制仍适用于生成图）

**后期修正（2026-12-08）**：原生成图的显示器屏幕是半透明的，和背后窗景/条纹墙融在一起。
最终素材用 Pillow + 低强度 img2img 做了局部后期：粉色版移除左侧多出的斜屏并重建墙面；
显示器改成不透明深色游戏屏（厚黑边框、阴影、纯图形 UI，无文字），并用人物轮廓
蒙版压到人物后面。人物在 img2img（denoise 0.42，seed 2026120921）下重绘为
**黑长直 + 浅色针织外套**，头发与外套有清晰分离。蓝色版由同一张粉色成图做
**冷色双色调 + 轻微雨滴**，保证构图、发型、外套关系完全一致。
因此上表的 seed/prompt 对应原始生成图，最终 WebP 是在其上的确定性后期结果。

## 5. 图标（非 AI 生成）

Lucide Static v1.88.0，ISC License，固定版本从 unpkg 下载：

```text
https://unpkg.com/lucide-static@1.88.0/icons/<name>.svg
```

| 文件 | 用途 |
|---|---|
| `library.svg` | 侧栏“库” |
| `clock.svg` | 侧栏“最近” |
| `heart.svg` | 侧栏“收藏” |
| `plus.svg` | 添加游戏 |
| `settings.svg` | 设置 |
| `minus.svg` / `square.svg` / `copy.svg` / `x.svg` | 标题栏最小化/最大化/还原/关闭 |
| `gamepad-2.svg` | 默认页收藏计数 |
| `folder.svg` / `folder-open.svg` | 存档文件夹相关（预留） |
| `save.svg` / `rotate-ccw.svg` / `archive-restore.svg` | 备份与还原（预留） |
| `search.svg` / `play.svg` / `more-horizontal.svg` | 搜索/启动/更多（预留） |
| `external-link.svg` / `trash-2.svg` | 外部打开/移除（预留） |

许可全文：`assets/icons/LICENSE`（ISC License）。该文件与上游
`lucide-static@1.88.0` 包的 `LICENSE` 逐字节一致（2026-12-06 用 unpkg 校验），
并保留了 Feather 派生图标的 MIT 段落。所有图标为 24×24 viewBox 线性图标，
QML 中通过 `MultiEffect` 统一着色，未混用 emoji 或位图图标。

## 6. 字体

本版本未打包字体。正文与标题继续使用系统 `Microsoft YaHei UI` 兜底。
得意黑（Smiley Sans）与思源黑体的 GitHub release 在当前网络不可达，
jsDelivr 也没有对应 npm 包，按本项目的约定保留系统字体并在
`docs/art-prompts.md` 中说明，未使用 AI 生成任何文字。
