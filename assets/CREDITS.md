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
  使用 Anything V5 的生成图；生成图不得用于该许可禁止的用途。
- **Lucide 图标**：ISC；Feather 派生部分 MIT，全文见 `assets/icons/LICENSE`。
- 本文件与 README / THIRD_PARTY_NOTICES.md 使用同一套许可表述。

## 1. 生成环境（主题默认页另见 4.11）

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

原始素材流程见 `scripts/generate_art.py` 和 `docs/art-prompts.md`。
两张主题默认页使用独立的 SDXL 流程，复现参数见第 4.11 节。

## 2. 固定提示词

**Style block（除主题默认页外，Logo 使用第 4.1 节变体）**

```text
anime illustration, soft pastel gradient, airy light, delicate lineart, clean composition, high detail, dreamy atmosphere, no text, no watermark, no logo, no signature, no extra objects
```

**Negative prompt（除主题默认页外）**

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
| `default-page-pink.webp` | 2000×800 | 826422 | 28 | 5.7 | 1344×640 | NoobAI XL v1.1 + LoRA 图生图 |
| `default-page-blue.webp` | 2000×800 | 134670 | 28 | 5.7 | 1344×640 | NoobAI XL v1.1 + LoRA 图生图 |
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

### 4.11 主题默认页（2026-12-20，2000×800）

秋叶整合包 WebUI 1.10.1，本机调用 processing，仅启用内置扩展。
`sdxl/NoobAI-XL-v1.1.safetensors [6681e8e4b1]`，Euler a，Automatic，
1344×640，无 Hires fix。[模型卡](https://huggingface.co/Laxhar/noobai-XL-1.1)
标注 `fair-ai-public-license-1.0-sd`。两张图的项目署名沿用第 0 节。

**构图底稿** · `p3.png` · txt2img，seed 134670，24 steps，CFG 5.5

```text
masterpiece, best quality, very aesthetic, absurdres, anime illustration, asymmetrical composition, panoramic view, from behind, three-quarter rear view, 1girl, solo, adult woman, silver hair, long hair, bangs, black headphones, oversized white hoodie, black leggings, sitting, leaning back, relaxed, knees up, in a black gaming chair, side profile, facing left, looking at a (large glowing computer monitor displaying a fantasy landscape:1.25), keyboard, desk, cozy bedroom, potted plant, large window, cityscape, pink sunset, beautiful pink clouds, golden hour, pastel pink sky, warm sunlight, rim light, dust motes, cinematic lighting, detailed background, soft shading
Negative prompt: worst quality, low quality, lowres, bad anatomy, bad hands, extra fingers, extra limbs, multiple girls, text, signature, watermark, logo, blurry, split screen, looking at viewer, close-up, nsfw
```

场景和面部精修均使用本机 LoRA `BishoujoMangekyou_ILXL.safetensors [4d92a9bd63cb]`，
权重 0.55。LoRA 文件不随项目分发，许可与来源尚未独立核实。

**粉色晚霞** · `default-page-pink.webp` · img2img，输入 p3.png，seed 826422，28 steps，CFG 5.7，denoise 0.68

```text
masterpiece, best quality, highly detailed visual novel cg, painterly, hand drawn, wide shot, scenery, soft watercolor washes, delicate lineart, cel shading, gouache background, pastel colors, beautiful lighting, subtle ambient occlusion, 1girl, solo, adult woman, (very long straight black hair:1.3), blunt bangs, black headphones, oversized ivory knit sweater, long dark pleated skirt, black tights, (hugging own knees:1.25), curled up in a gaming chair, feet tucked under, relaxed, (side profile:1.25), facing left, from behind, looking at (computer screen displaying a moonlit fantasy landscape:1.2), glowing monitor, keyboard, wooden desk, mug, books, houseplant, big window, pink sunset clouds, distant city lights, clouds, curtains, wind, warm reflected light, soft shadows, slice of life, quiet atmosphere <lora:BishoujoMangekyou_ILXL:0.55>
Negative prompt: worst quality, low quality, lowres, bad anatomy, bad hands, extra fingers, extra limbs, multiple girls, text, signature, watermark, logo, blurry, split screen, looking at viewer, close-up, nsfw, bare feet, toes, shoes, feet, legs hanging down, short hair, white hair, silver hair, 3d, render, glossy, neon, oversaturated, photorealistic, realistic, lens flare, bloom, multiple monitors
```

**蓝色细雨** · `default-page-blue.webp` · img2img，seed 134670，28 steps，CFG 5.7，denoise 0.51

用未裁切的粉色精修图 ink5.png 做冷色引导。对每个像素取 Qt qGray 亮度 L，
将 RGB 向 (0.62L, 0.89L, 1.05L + 20) 线性插值，四舍五入并限制到 0–255。
权重为 `max(clamp((R-B+35)/50), 0.85*clamp((245-y)/100))`，
clamp 范围为 0–1，y 从顶部 0 开始。
用 mask.cpp 在脸部恢复部分暖色，生成 night.png 和人物保护蒙版 window.png，蒙版羽化 10 px，蒙版内容选原图，整图处理。

```text
(raindrops and delicate rain streaks on window glass:1.35), rainy blue hour, misty city skyline, masterpiece, best quality, highly detailed visual novel cg, painterly, hand drawn, wide shot, scenery, soft watercolor washes, delicate lineart, cel shading, gouache background, pastel colors, beautiful lighting, subtle ambient occlusion, 1girl, solo, adult woman, (very long straight black hair:1.3), blunt bangs, black headphones, oversized ivory knit sweater, long dark pleated skirt, black tights, (hugging own knees:1.25), curled up in a gaming chair, feet tucked under, relaxed, (side profile:1.25), facing left, from behind, looking at (computer screen displaying a moonlit fantasy landscape:1.2), glowing monitor, keyboard, wooden desk, mug, books, houseplant, big window, (rainy night:1.25), distant city lights in fog, rain running down the glass, curtains, cool reflected light, soft shadows, slice of life, quiet atmosphere <lora:BishoujoMangekyou_ILXL:0.55>
Negative prompt: worst quality, low quality, lowres, bad anatomy, bad hands, extra fingers, extra limbs, multiple girls, text, signature, watermark, logo, blurry, split screen, looking at viewer, close-up, nsfw, bare feet, toes, shoes, feet, legs hanging down, short hair, white hair, silver hair, 3d, render, glossy, neon, oversaturated, photorealistic, realistic, lens flare, bloom, multiple monitors, sunset, sun, pink clouds, sunrise, sunny
```

**面部精修** · 局部重绘，seed 231650，26 steps，CFG 5.8，denoise 0.62，LoRA 0.55

从 ink5.png 的 (648,132) 截取 192×192 像素并放大到 768×768。
在刘海下缘、眼睛、脸颊与嘴角区域使用 expression.png 蒙版，羽化 10 px，
蒙版内容选原图，处理整个裁片。两个主题保留 joy1.png 的眼神，嘴部换用下述闭口微笑版本，
细雨版降低肤色暖度，分别匹配显示器底色，保持原有视线与姿势。

```text
masterpiece, best quality, visual novel cg, close up, 1girl, solo, adult woman, beautiful anime face, side profile, facing left, (joyful smile:1.35), (open mouth smile:1.15), happy, excited, bright sparkling amber eye, eye highlights, blush, looking ahead at computer screen, very long straight black hair, blunt bangs, black headphones, soft pastel light, delicate lineart, soft cel shading <lora:BishoujoMangekyou_ILXL:0.55>
Negative prompt: worst quality, low quality, deformed, sad, crying, tears, frown, bored, angry, worried, expressionless, gloomy, sleepy, looking at viewer, bad eyes, text, watermark, nsfw, tongue out, teeth, realistic, 3d
```

**闭口微笑** · 第二张局部图 joy3.png 使用同一裁片与蒙版，seed 54671，
denoise 0.74，LoRA 0.45。将上面提示词中的 `(open mouth smile:1.15)`
替换为 `upturned mouth, cheerful smile`，其余采样参数与负面词不变。
仅融合嘴部区域，减小笑容弧度，淡化脸颊红晕。

两张原图分别为 ink5.png 和 wash4.png，取左上角为 (0,64) 的 1110×444 区域。
压低高亮青色的饱和度和亮度，再用 Qt SmoothTransformation 放大至 2000×800，
按原坐标融合脸部后以 WebP 质量 95 输出。本机中间文件、参数 JSON、
裁片工具 crop.cpp 和合成工具 smile.cpp 位于 `assets/raw/evening/`，未随仓库分发。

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
