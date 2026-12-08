#!/usr/bin/env python3
"""Generate ChangYou artwork with the local Stable Diffusion WebUI API.

Only the local WebUI is used (http://127.0.0.1:7860). The script is the
executable counterpart of docs/art-prompts.md: prompts, seeds, sampler and
upscaler settings live here so every asset stays reproducible.

Usage:
    python scripts/generate_art.py list
    python scripts/generate_art.py check
    python scripts/generate_art.py generate --only hero
    python scripts/generate_art.py generate --only empty,default \
        --ref assets/raw/hero/20261206.png
    python scripts/generate_art.py process \
        --select logo=20261206 --select hero=20261206 ...

Raw images land in assets/raw/<asset>/<seed>.png (gitignored). Final, graded
images land in assets/images/.
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import sys
import time
from pathlib import Path

import requests
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageOps

ROOT = Path(__file__).resolve().parent.parent
RAW_DIR = ROOT / "assets" / "raw"
IMAGES_DIR = ROOT / "assets" / "images"
DEFAULT_URL = os.environ.get("SD_WEBUI_URL", "http://127.0.0.1:7860")
CHECKPOINT_HINT = "anything-v5"

BASE_SEED = 20261206

STYLE = (
    "anime illustration, soft pastel gradient, airy light, delicate lineart, "
    "clean composition, high detail, dreamy atmosphere, no text, no watermark, "
    "no logo, no signature, no extra objects"
)

NEGATIVE = (
    "lowres, bad anatomy, bad hands, extra fingers, missing fingers, text, "
    "watermark, signature, jpeg artifacts, blurry, oversaturated, harsh shadows"
)

LOGO_STYLE = (
    "anime illustration, soft pastel gradient, airy light, delicate lineart, "
    "clean composition, high detail, dreamy atmosphere, isolated emblem, "
    "no letters, no text, no watermark, no signature, no extra objects"
)

# Asset index drives the base seed: 20261206 + index * 100.
ASSETS = {
    "logo": {
        "index": 0,
        "prompt": (
            "(masterpiece, best quality), anime emblem, a single stylized game "
            "controller resting on a small open book, heart-shaped glossy charm, "
            "pastel pink and light blue, lavender ribbon, soft white glow, flat "
            "vector-like anime illustration, centered symmetrical composition, "
            "plain pure white background, no characters, isolated emblem, no "
            "letters, no text, no watermark, no signature, no extra objects"
        ),
        "negative_extra": (
            "background scenery, human, character, multiple controllers, frame, "
            "border, letters, words, drop shadow, 3d render"
        ),
        "width": 512,
        "height": 512,
        "steps": 28,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        # The UI displays the emblem at 30px (60px sourceSize); 256px keeps
        # the alpha edge crisp without shipping a 1 MB qrc asset.
        "target": (256, 256),
        "output": "logo-emblem.png",
        "transparent": True,
    },
    "hero": {
        "index": 1,
        "prompt": (
            "(depth of field), wide anime landscape background, bright airy "
            "pastel daytime, the left half of the image is completely empty soft "
            "blue and pink sky with a few petals, a small elegant fantasy library "
            "pavilion with arched windows, bookshelves and glowing paper lanterns "
            "on the right third, distant floating islands, soft clouds, gentle "
            "sunlight, clean uncluttered composition, no characters, no people"
        ),
        "negative_extra": (
            "left side clutter, crowd, frame, border, letters, words, typography, "
            "writing, signature"
        ),
        "width": 768,
        "height": 432,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (2560, 1440),
        "output": "hero-default.webp",
        "tint": (255, 143, 177),
    },
    "empty": {
        "index": 2,
        "prompt": (
            "anime background, cozy empty wooden bookshelf in a light pastel "
            "room, a few floating books, soft sparkles and petals, pale pink and "
            "baby blue palette, cream white floor, delicate lineart, gentle rim "
            "light, centered composition, no characters, no people, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 768,
        "height": 512,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (1600, 1000),
        "output": "empty-library.webp",
        "tint": (127, 183, 255),
    },
    "default": {
        "index": 3,
        "prompt": (
            "wide anime background, a small floating island with an arched pastel "
            "library, glowing books, floating lanterns, soft clouds and sparkles, "
            "twilight sky in lavender and periwinkle, gentle glow, delicate "
            "lineart, dreamy atmosphere, no characters, no people, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 768,
        "height": 432,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (2000, 1200),
        "output": "default-page.webp",
        "tint": (201, 184, 255),
    },
    "cover-01": {
        "index": 4,
        "prompt": (
            "anime background, riverside path with cherry blossom trees, pink "
            "petals floating on water, pastel pink and peach sky, distant red "
            "torii gate, soft morning light, no characters, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-01.webp",
        "tint": (255, 143, 177),
    },
    "cover-02": {
        "index": 5,
        "prompt": (
            "anime background, seaside lighthouse on a small grassy hill, calm "
            "turquoise ocean, white clouds, clear blue sky gradient, pastel blue "
            "palette, no characters, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-02.webp",
        "tint": (127, 183, 255),
    },
    "cover-03": {
        "index": 6,
        "prompt": (
            "anime background, moonlit castle on a floating island, large crescent "
            "moon, lavender night sky, glowing stars and fireflies, purple pastel "
            "palette, no characters, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-03.webp",
        "tint": (201, 184, 255),
    },
    "cover-04": {
        "index": 7,
        "prompt": (
            "anime background, enchanted mint green forest path, glowing "
            "mushrooms, soft sunbeams through leaves, pastel green and aqua "
            "palette, no characters, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-04.webp",
        "tint": (92, 200, 161),
    },
    "cover-05": {
        "index": 8,
        "prompt": (
            "anime background, old countryside train station at sunset, flower "
            "field, peach and coral sky, floating dandelion seeds, no characters, "
            "no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-05.webp",
        "tint": (255, 143, 177),
    },
    "cover-06": {
        "index": 9,
        "prompt": (
            "anime background, snowy shrine on a frozen lake, pale aurora in cyan "
            "and blue, falling snow, pastel winter palette, no characters, no text"
        ),
        "negative_extra": "people, character, crowd, frame, border, letters, words",
        "width": 512,
        "height": 768,
        "steps": 26,
        "cfg": 7.0,
        "hr_scale": 1.5,
        "denoise": 0.40,
        "target": (600, 900),
        "output": "cover-fallback-06.webp",
        "tint": (232, 247, 255),
    },
}


def base_seed(asset: str) -> int:
    return BASE_SEED + ASSETS[asset]["index"] * 100


def prompt_for(asset: str) -> str:
    spec = ASSETS[asset]
    style = LOGO_STYLE if asset == "logo" else STYLE
    return f"{spec['prompt']}, {style}"


def negative_for(asset: str) -> str:
    extra = ASSETS[asset].get("negative_extra", "")
    return f"{NEGATIVE}, {extra}" if extra else NEGATIVE


def api_get(url: str, path: str, timeout: int = 10):
    response = requests.get(url.rstrip("/") + path, timeout=timeout)
    response.raise_for_status()
    return response.json()


def check_api(url: str, check_controlnet: bool = True) -> None:
    options = api_get(url, "/sdapi/v1/options")
    model = str(options.get("sd_model_checkpoint", ""))
    print(f"WebUI: {url}")
    print(f"checkpoint: {model}")
    print(f"clip skip: {options.get('CLIP_stop_at_last_layers')}")
    if CHECKPOINT_HINT not in model.lower():
        print(
            "WARNING: expected Anything V5 (anything-v5); "
            "set the checkpoint before generating.",
            file=sys.stderr,
        )
    # The ControlNet extension is optional and only needed for reference_only
    # runs; do not fail (or even query it) when no --ref is supplied.
    if not check_controlnet:
        return
    try:
        modules = api_get(url, "/controlnet/module_list")
    except requests.RequestException as exc:
        print(f"ControlNet check skipped: {exc}", file=sys.stderr)
        return
    available = set(modules.get("module_list", []))
    print(f"ControlNet reference_only: {'reference_only' in available}")


def build_payload(asset: str, seed: int, ref_image: Path | None) -> dict:
    spec = ASSETS[asset]
    payload = {
        "prompt": prompt_for(asset),
        "negative_prompt": negative_for(asset),
        "steps": spec["steps"],
        "sampler_name": "Euler a",
        "cfg_scale": spec["cfg"],
        "width": spec["width"],
        "height": spec["height"],
        "seed": seed,
        "subseed": -1,
        "subseed_strength": 0,
        "batch_size": 1,
        "n_iter": 1,
        "clip_skip": 2,
        "enable_hr": True,
        "hr_scale": spec["hr_scale"],
        "hr_upscaler": "R-ESRGAN 4x+ Anime6B",
        "hr_second_pass_steps": 0,
        "denoising_strength": spec["denoise"],
        "save_images": False,
        "send_images": True,
    }

    if ref_image is not None:
        encoded = base64.b64encode(ref_image.read_bytes()).decode("ascii")
        payload["alwayson_scripts"] = {
            "ControlNet": {
                "args": [
                    {
                        "enabled": True,
                        "input_image": encoded,
                        "module": "reference_only",
                        "model": "None",
                        "weight": 1.0,
                        "guidance_start": 0.0,
                        "guidance_end": 0.35,
                        "resize_mode": "Crop and Resize",
                        "control_mode": "Balanced",
                        "pixel_perfect": True,
                    }
                ]
            }
        }
    return payload


def generate_one(url: str, asset: str, seed: int, ref_image: Path | None) -> Path:
    spec = ASSETS[asset]
    payload = build_payload(asset, seed, ref_image)
    started = time.time()
    try:
        response = requests.post(
            url.rstrip("/") + "/sdapi/v1/txt2img", json=payload, timeout=600
        )
        response.raise_for_status()
        data = response.json()
    except requests.RequestException as exc:
        raise SystemExit(
            f"{asset} seed {seed}: WebUI request failed: {exc}"
        ) from None
    except ValueError as exc:
        raise SystemExit(
            f"{asset} seed {seed}: invalid JSON from WebUI: {exc}"
        ) from None
    if not data.get("images"):
        raise RuntimeError(f"{asset} seed {seed}: API returned no images")
    image_b64 = data["images"][0]
    if "," in image_b64 and image_b64.startswith("data:"):
        image_b64 = image_b64.split(",", 1)[1]

    out_dir = RAW_DIR / asset
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / f"{seed}.png"
    out_path.write_bytes(base64.b64decode(image_b64))

    info = {}
    try:
        info = json.loads(data.get("info", "{}"))
    except (TypeError, ValueError):
        pass
    sidecar = {
        "asset": asset,
        "seed": seed,
        "requested_seed": payload["seed"],
        "actual_seed": info.get("seed", seed),
        "prompt": payload["prompt"],
        "negative_prompt": payload["negative_prompt"],
        "width": payload["width"],
        "height": payload["height"],
        "steps": payload["steps"],
        "sampler_name": payload["sampler_name"],
        "cfg_scale": payload["cfg_scale"],
        "clip_skip": payload["clip_skip"],
        "enable_hr": payload["enable_hr"],
        "hr_scale": payload["hr_scale"],
        "hr_upscaler": payload["hr_upscaler"],
        "denoising_strength": payload["denoising_strength"],
        "reference_only": ref_image.as_posix() if ref_image else None,
        "elapsed_seconds": round(time.time() - started, 2),
        "date": time.strftime("%Y-%m-%d"),
    }
    (out_dir / f"{seed}.json").write_text(
        json.dumps(sidecar, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    print(f"{asset}: seed {seed} -> {out_path.relative_to(ROOT)} "
          f"({sidecar['elapsed_seconds']}s)")
    return out_path


def parse_selection(values: list[str] | None) -> dict[str, int]:
    selection: dict[str, int] = {}
    for value in values or []:
        if "=" not in value:
            raise SystemExit(f"bad --select value (expected asset=seed): {value}")
        asset, seed = value.split("=", 1)
        if asset not in ASSETS:
            raise SystemExit(f"unknown asset in --select: {asset}")
        selection[asset] = int(seed)
    return selection


def remove_white_background(image: Image.Image) -> Image.Image:
    """Cut the connected near-white background to alpha and trim the result.

    A global brightness threshold also punches holes through light interior
    fills (the logo heart centre). Flood-filling from the four corners keeps
    enclosed light pixels opaque and only removes the outer background.
    """
    rgba = image.convert("RGBA")
    width, height = rgba.size
    marker = (255, 0, 255)
    work = rgba.convert("RGB")
    for seed in ((0, 0), (width - 1, 0), (0, height - 1),
                 (width - 1, height - 1)):
        if work.getpixel(seed) != marker:
            ImageDraw.floodfill(work, seed, marker, thresh=35)

    work_pixels = work.load()
    alpha = Image.new("L", (width, height), 255)
    alpha_pixels = alpha.load()
    for y in range(height):
        for x in range(width):
            if work_pixels[x, y] == marker:
                alpha_pixels[x, y] = 0

    # Feather the cut edge; the 1px blur softens the die-cut silhouette.
    alpha = alpha.filter(ImageFilter.GaussianBlur(1.2))
    rgba.putalpha(alpha)
    bbox = alpha.getbbox()
    if bbox:
        rgba = rgba.crop(bbox)
    return rgba


def pad_square(image: Image.Image, size: int) -> Image.Image:
    side = max(image.width, image.height)
    margin = max(1, int(side * 0.04))
    side += margin * 2
    canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    canvas.paste(image, ((side - image.width) // 2, (side - image.height) // 2),
                 image)
    return canvas.resize((size, size), Image.Resampling.LANCZOS)


def color_grade(image: Image.Image, tint: tuple[int, int, int] | None,
                strength: float = 0.10) -> Image.Image:
    """Nudge the image toward the #FFF7FB -> #E8F7FF palette."""
    top = (255, 247, 251)
    bottom = (232, 247, 255)
    width, height = image.size
    gradient = Image.new("RGB", (width, height))
    draw = ImageDraw.Draw(gradient)
    for y in range(height):
        t = y / max(1, height - 1)
        color = tuple(int(a + (b - a) * t) for a, b in zip(top, bottom))
        draw.line([(0, y), (width, y)], fill=color)
    graded = Image.blend(image, gradient, strength * 0.35)
    if tint:
        tint_layer = Image.new("RGB", image.size, tint)
        graded = Image.blend(graded, tint_layer, strength * 0.18)
    graded = ImageEnhance.Color(graded).enhance(0.94)
    graded = ImageEnhance.Brightness(graded).enhance(1.03)
    return graded


def process_asset(asset: str, seed: int) -> Path:
    spec = ASSETS[asset]
    source = RAW_DIR / asset / f"{seed}.png"
    if not source.exists():
        raise SystemExit(f"missing raw image: {source}")

    image = Image.open(source).convert("RGB")
    target = tuple(spec["target"])

    if spec.get("transparent"):
        cutout = remove_white_background(image)
        if asset == "logo":
            final = pad_square(cutout, target[0])
        else:
            final = cutout.resize(target, Image.Resampling.LANCZOS)
        out_path = IMAGES_DIR / spec["output"]
        out_path.parent.mkdir(parents=True, exist_ok=True)
        final.save(out_path, "PNG", optimize=True)
    else:
        fitted = ImageOps.fit(
            image, target, method=Image.Resampling.LANCZOS, centering=(0.5, 0.5)
        )
        final = color_grade(fitted, spec.get("tint"))
        out_path = IMAGES_DIR / spec["output"]
        out_path.parent.mkdir(parents=True, exist_ok=True)
        final.save(out_path, "WEBP", quality=88, method=6)

    print(f"{asset}: {seed} -> {out_path.relative_to(ROOT)} "
          f"{final.width}x{final.height}")
    return out_path


def command_generate(args: argparse.Namespace) -> None:
    ref_image = Path(args.ref) if args.ref else None
    if ref_image is not None and not ref_image.exists():
        raise SystemExit(f"reference image not found: {ref_image}")
    # ControlNet is only queried when a reference image is actually used.
    check_api(args.url, check_controlnet=ref_image is not None)

    assets = list(ASSETS) if not args.only else [
        item.strip() for item in args.only.split(",") if item.strip()
    ]
    unknown = [item for item in assets if item not in ASSETS]
    if unknown:
        raise SystemExit(f"unknown assets: {', '.join(unknown)}")

    for asset in assets:
        base = args.seed_base + ASSETS[asset]["index"] * 100
        for variant in range(args.variants):
            generate_one(args.url, asset, base + variant, ref_image)


def command_process(args: argparse.Namespace) -> None:
    selection = parse_selection(args.select)
    selection_file = RAW_DIR / "selected.json"
    if not selection and selection_file.exists():
        selection = {
            key: int(value)
            for key, value in json.loads(selection_file.read_text("utf-8")).items()
        }
    if not selection:
        raise SystemExit("no selection; pass --select asset=seed or write "
                         f"{selection_file.relative_to(ROOT)}")
    missing = [asset for asset in selection if asset not in ASSETS]
    if missing:
        raise SystemExit(f"unknown selected assets: {', '.join(missing)}")

    selection_file.parent.mkdir(parents=True, exist_ok=True)
    selection_file.write_text(
        json.dumps(selection, indent=2, sort_keys=True), encoding="utf-8"
    )
    for asset, seed in selection.items():
        process_asset(asset, seed)


def command_list(_: argparse.Namespace) -> None:
    for asset, spec in ASSETS.items():
        print(f"{asset:10s} base_seed={base_seed(asset)} "
              f"{spec['width']}x{spec['height']} -> "
              f"{spec['target'][0]}x{spec['target'][1]} {spec['output']}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default=DEFAULT_URL,
                        help=f"WebUI base URL (default {DEFAULT_URL})")
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("list", help="list assets, seeds and target sizes")
    sub.add_parser("check", help="verify checkpoint and ControlNet availability")

    generate = sub.add_parser("generate", help="generate raw variants")
    generate.add_argument("--only", default="",
                          help="comma-separated asset names (default: all)")
    generate.add_argument("--variants", type=int, default=4)
    generate.add_argument("--seed-base", type=int, default=BASE_SEED)
    generate.add_argument("--ref", default="",
                          help="optional ControlNet reference_only image")
    generate.set_defaults(func=command_generate)

    process = sub.add_parser("process", help="grade and resize selected raw images")
    process.add_argument("--select", action="append", default=[],
                         help="asset=seed, repeatable")
    process.set_defaults(func=command_process)

    args = parser.parse_args()
    try:
        if args.command == "list":
            command_list(args)
        elif args.command == "check":
            check_api(args.url)
        else:
            args.func(args)
    except requests.RequestException as exc:
        raise SystemExit(f"WebUI request failed: {exc}") from None


if __name__ == "__main__":
    main()
