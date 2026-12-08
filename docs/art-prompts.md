# 畅游本地 SD 美术生产记录

本文件固化本项目的本地 Stable Diffusion 出图流程。所有正式素材均由本机
WebUI（秋叶整合包）生成，未使用任何云端图像服务，也未用矢量图形或文字拼贴
冒充插画。原始图、参考图与中间产物保存在 `assets/raw/`（已 gitignore）。

## 1. 环境

| 项目 | 值 |
|---|---|
| WebUI | `local AUTOMATIC1111 WebUI`（AUTOMATIC1111 1.10.1） |
| 启动命令 | `webui.bat --api --nowebui --medvram --port 7860 --skip-python-version-check --ckpt models\Stable-diffusion\sd1.5\anything-v5.safetensors` |
| API | `http://127.0.0.1:7860/sdapi/v1/txt2img` |
| Checkpoint | `sd1.5\anything-v5.safetensors [7f96a1a9ca]`（Anything V5，SD1.5 动漫模型） |
| 许可 | CreativeML OpenRAIL-M；模型卡：https://civitai.com/models/9409 |
| GPU | RTX 4060 Ti 8GB（medvram） |
| 扩展 | ControlNet（`reference_only` / `lineart_anime`）、ADetailer、Ultimate SD Upscale、Dynamic Thresholding |

生成脚本：

```bash
python scripts/generate_art.py list
python scripts/generate_art.py generate --only hero
python scripts/generate_art.py generate --only empty,default \
  --ref assets/raw/hero/<seed>.png
python scripts/generate_art.py process --select logo=<seed> --select hero=<seed> ...
```

## 2. 风格与色板

**固定 style block**（除 Logo 外，所有资产追加在 prompt 末尾）：

```text
anime illustration, soft pastel gradient, airy light, delicate lineart,
clean composition, high detail, dreamy atmosphere, no text, no watermark,
no logo, no signature, no extra objects
```

**Negative prompt**（模型卡建议先不用 EasyNegative）：

```text
lowres, bad anatomy, bad hands, extra fingers, missing fingers, text,
watermark, signature, jpeg artifacts, blurry, oversaturated, harsh shadows
```

按资产追加的负面词：`people, character, crowd, frame, border, letters, words,
multiple controllers, background scenery`（见第 4 节）。

**8.2 色板**（出图后用 Pillow 轻度校色）：

| 角色 | Hex |
|---|---|
| 背景渐变起点 | `#FFF7FB` |
| 背景渐变中点 | `#EEF5FF` |
| 背景渐变终点 | `#E8F7FF` |
| 主强调 | `#FF8FB1` |
| 次强调 | `#7FB7FF` |
| 辅助紫 | `#C9B8FF` |
| 主文字 | `#3A3F58` |

校色方式：目标尺寸 Lanczos 缩放后，叠加 3.5% 的垂直渐变
（`#FFF7FB → #E8F7FF`）和 1.8% 的资产主题色，再降饱和度 6%、提亮 3%。
不追求硬性 LUT 映射，保留 SD 插画原有层次。

## 3. 基线参数

| 参数 | 值 |
|---|---|
| Sampler | `Euler a` |
| Steps | 24（封面/插画 26，Logo 28） |
| CFG | 7.0 |
| Clip skip | 2 |
| 封面底图 | 512×768（2:3） |
| Hero 底图 | 768×432（16:9） |
| 空库插画底图 | 768×512（3:2） |
| 默认页插画底图 | 768×432（16:9） |
| Logo 底图 | 512×512 |
| Hires fix | 1.5×，denoise 0.40，`R-ESRGAN 4x+ Anime6B` |
| 最终缩放 | Pillow Lanczos 到目标尺寸（见第 5 节） |
| ADetailer | 不使用（全部为场景/静物，无人物） |
| Ultimate SD Upscale | 备用；本次用 Hires 1.5× + Lanczos 已满足 2K 目标 |

**种子策略**：基准 seed `20261206`。每个资产分配
`20261206 + assetIndex * 100`，四个变体为 `base + 0..3`。选定后把实际
seed 写入 `assets/CREDITS.md`，可用第 1 节命令复现。

## 4. 资产提示词

所有 prompt 末尾追加第 2 节 style block 与 negative。表内“主题色”用于
出图后的轻度着色，不是 prompt 的一部分。

### 4.1 Logo 徽记（无文字）

Logo 需要独立图形，故 style block 去掉 `no logo`、加入
`isolated emblem, no letters`；其余词保持一致。

```text
(masterpiece, best quality), anime emblem, a single stylized game controller
resting on a small open book, heart-shaped glossy charm, pastel pink and light
blue, lavender ribbon, soft white glow, flat vector-like anime illustration,
centered symmetrical composition, plain pure white background, no characters,
isolated emblem, no letters, no text, no watermark, no signature,
no extra objects
```

负面追加：`background scenery, human, character, multiple controllers, frame,
border, letters, words, drop shadow, 3d render`

生成 512×512，Hires 1.5×；Pillow 按亮度阈值抠除纯白背景、自动裁边、
补成透明 PNG，最终 Lanczos 缩放为 256×256（UI 仅以 30px 显示，更大的
源图会浪费 qrc 体积）。

### 4.2 默认 Hero 背景（左侧 40% 负空间）

```text
(depth of field), wide anime landscape background, bright airy pastel daytime,
the left half of the image is completely empty soft blue and pink sky with a
few petals, a small elegant fantasy library pavilion with arched windows,
bookshelves and glowing paper lanterns on the right third, distant floating
islands, soft clouds, gentle sunlight, clean uncluttered composition,
no characters, no people
```

负面追加：`left side clutter, crowd, frame, border, letters, words`

生成 768×432，Hires 1.5×；Pillow 放大到 2560×1440。此图同时作为后续
`empty` / `default` 的 ControlNet `reference_only` 参考，以统一画风。

### 4.3 空库插画（1600×1000）

```text
anime background, cozy empty wooden bookshelf in a light pastel room, a few
floating books, soft sparkles and petals, pale pink and baby blue palette,
cream white floor, delicate lineart, gentle rim light, centered composition,
no characters, no people, no text
```

生成 768×512，Hires 1.5×；参考 Hero 的 `reference_only`。

### 4.4 默认页插画（2000×1200）

```text
wide anime background, a small floating island with an arched pastel library,
glowing books, floating lanterns, soft clouds and sparkles, twilight sky in
lavender and periwinkle, gentle glow, delicate lineart, dreamy atmosphere,
no characters, no people, no text
```

生成 768×432，Hires 1.5×；参考 Hero 的 `reference_only`。

### 4.5 Fallback 封面（600×900，六张）

统一负面追加：`people, character, crowd, frame, border, letters, words`。
每张 512×768，Hires 1.5×，不做 reference_only（保持六种色调差异）。

| 文件 | 主题色 | Prompt |
|---|---|---|
| `cover-fallback-01.webp` | `#FF8FB1` | `anime background, riverside path with cherry blossom trees, pink petals floating on water, pastel pink and peach sky, distant red torii gate, soft morning light, no characters, no text` |
| `cover-fallback-02.webp` | `#7FB7FF` | `anime background, seaside lighthouse on a small grassy hill, calm turquoise ocean, white clouds, clear blue sky gradient, pastel blue palette, no characters, no text` |
| `cover-fallback-03.webp` | `#C9B8FF` | `anime background, moonlit castle on a floating island, large crescent moon, lavender night sky, glowing stars and fireflies, purple pastel palette, no characters, no text` |
| `cover-fallback-04.webp` | `#5CC8A1` | `anime background, enchanted mint green forest path, glowing mushrooms, soft sunbeams through leaves, pastel green and aqua palette, no characters, no text` |
| `cover-fallback-05.webp` | `#FF8FB1` | `anime background, old countryside train station at sunset, flower field, peach and coral sky, floating dandelion seeds, no characters, no text` |
| `cover-fallback-06.webp` | `#E8F7FF` | `anime background, snowy shrine on a frozen lake, pale aurora in cyan and blue, falling snow, pastel winter palette, no characters, no text` |

### 4.6 装饰花瓣（可选，未采用）

尝试过 4 张 512×512 的“花瓣/光斑”变体，但模型倾向于补出人物或整枝花树，
缩到 24–48px 后只剩粉色色块，不适合作为装饰层。为保持性能与画面干净，
本版本不启用装饰粒子；Hero 与封面中的花瓣已由插画本身提供。

### 4.7 主题默认页（2026-12-08，2000×800）

默认页改为随主色调切换的两张 2.5:1 插画。构图由手绘布局草图 +
ControlNet `scribble_xdog`（`control_v11p_sd15_scribble_fp16 [4e6af23e]`，
weight 0.72，guidance 0.0–0.7）锁定：左侧空墙留 UI 文字空间，右侧黑长直
少女坐在电竞椅上面对显示器，右边是实体游戏盒立架，背后落地窗。
参数：800×480，34 steps，CFG 7.5，Euler a，clip skip 2，Hires 1.5×，
denoise 0.44；Pillow 居中/偏低裁切到 2.5:1 后 Lanczos 放大到 2000×800。

粉色（`default-page-pink.webp`，seed 2026120863）：

```text
(masterpiece, best quality, ultra-detailed), anime illustration, cozy game room at sunset, warm pink and peach sunset light, glowing orange-pink sky and clouds outside the open floor-to-ceiling window, golden hour rim light, soft lens glow, dreamy atmosphere, (a beautiful anime girl with long straight black hair:1.3), seen from behind, sitting on a pink gaming chair, facing a computer monitor with a glowing screen, oversized cream knit sweater, headphones around her neck, wooden desk with keyboard and mouse, a tall floor-standing shelf filled with colorful physical game cases and game boxes on the right, left third is a plain empty wall washed by soft light, soft warm monitor glow, detailed hair strands, detailed knit texture, cinematic lighting, depth of field, no text, no logo
```

蓝色（`default-page-blue.webp`，seed 2026120861）：

```text
(masterpiece, best quality, ultra-detailed), anime illustration, cozy game room at blue hour, heavy rain outside, water droplets and rain streaks on the floor-to-ceiling window, blurred city bokeh, cool blue and grey palette, a beautiful anime girl with long straight black hair, seen from behind, sitting on a pastel gaming chair, facing a computer monitor, oversized cream knit sweater, headphones around her neck, wooden desk with keyboard and mouse, a tall floor-standing shelf filled with colorful physical game cases and game boxes on the right, left third is a plain wall with soft light, soft cyan monitor glow, wet reflections, detailed hair strands, detailed knit texture, cinematic lighting, depth of field, no text, no logo
```

完整负面词和逐图记录见 `assets/CREDITS.md` 第 4.11 节。

**最终后期**：原图的显示器屏幕是半透明的，会和背后窗景/条纹墙融合。最终 WebP
用 Pillow 将屏幕覆盖为不透明深色游戏屏，补厚黑边框、阴影、玻璃高光和纯图形
UI；再用人物轮廓蒙版把显示器压到人物后面，让头发/手臂遮住屏幕右缘；粉色版
同时移除左侧多出的斜屏并重建墙面。人物用 denoise 0.42 的 img2img 重绘为
黑长直 + 浅色针织外套（seed 2026120921）；蓝色版由同一构图做冷色双色调 +
轻微雨滴。seed/prompt 对应原始生成图，最终成图是上述确定性后期结果。

## 5. 目标尺寸与输出

| 资产 | 原始出图 | 最终 |
|---|---|---|
| `logo-emblem.png` | 768×768 | 256×256 RGBA |
| `hero-default.webp` | 1152×648 | 2560×1440 |
| `empty-library.webp` | 1152×768 | 1600×1000（居中裁 8:5） |
| `default-page.webp` | 1152×648 | 2000×1200（居中裁 5:3） |
| `cover-fallback-0N.webp` | 768×1152 | 600×900 |

## 6. ControlNet `reference_only` 说明

后续背景资产沿用 Hero 的构图与光照，payload 中追加：

```json
"alwayson_scripts": {
  "ControlNet": {
    "args": [{
      "enabled": true,
      "input_image": "<base64 of selected hero PNG>",
      "module": "reference_only",
      "model": "None",
      "weight": 1.0,
      "guidance_start": 0.0,
      "guidance_end": 0.35,
      "resize_mode": "Crop and Resize",
      "control_mode": "Balanced",
      "pixel_perfect": true
    }]
  }
}
```

若 reference_only 使画面发灰或偏色，将 `guidance_end` 降到 0.35 以下，
或直接关闭参考（`--no-ref`）。本次实际使用情况见 `assets/CREDITS.md`。

## 7. 图标与字体

- 图标：Lucide Static v1.88.0（ISC），从 unpkg 固定版本下载 SVG，
  不使用 AI 生成图标。清单见 `assets/icons/` 与 `assets/CREDITS.md`。
- 字体：尝试下载得意黑 / 思源黑体失败（GitHub release 在当前离线网络不可达，
  jsDelivr 无对应包），继续使用系统 `Microsoft YaHei UI` 兜底；
  QML 不生成任何文字位图。

## 8. 选图与验收

每个资产生成 4 个变体，逐张用图像查看器检查：色板、构图、无文字/水印、
无多余肢体或物体、放大无脏点。选定 seed 记录在 `assets/CREDITS.md`。
最终在 1280×800 窗口截图验收 Hero 左侧留白、fallback 封面、标题栏徽记与
整体色板一致性。
