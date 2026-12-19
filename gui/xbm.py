"""XBM sprite loader and nearest-neighbor renderer for Oneko characters."""

from __future__ import annotations

import os
import re
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from PyQt6.QtGui import QColor, QImage, QPixmap

CHARACTERS: List[Dict[str, object]] = [
    {
        "id": "neko",
        "label": "Neko (classic cat)",
        "dir": "neko",
        "suffix": "",
        "mask_dir": "neko",
        "mask_suffix": "_mask",
        "default_speed": 13,
        "default_interval_ms": 125,
        "default_idle": 6,
    },
    {
        "id": "tora",
        "label": "Tora (tabby cat)",
        "dir": "tora",
        "suffix": "_tora",
        "mask_dir": "neko",
        "mask_suffix": "_mask",
        "default_speed": 16,
        "default_interval_ms": 125,
        "default_idle": 6,
    },
    {
        "id": "dog",
        "label": "Dog",
        "dir": "dog",
        "suffix": "_dog",
        "mask_dir": "dog",
        "mask_suffix": "_dog_mask",
        "default_speed": 10,
        "default_interval_ms": 125,
        "default_idle": 6,
    },
    {
        "id": "bsd_daemon",
        "label": "BSD daemon",
        "dir": "bsd",
        "suffix": "_bsd",
        "mask_dir": "bsd",
        "mask_suffix": "_bsd_mask",
        "default_speed": 16,
        "default_interval_ms": 300,
        "default_idle": 6,
    },
    {
        "id": "sakura",
        "label": "Sakura",
        "dir": "sakura",
        "suffix": "_sakura",
        "mask_dir": "sakura",
        "mask_suffix": "_sakura_mask",
        "default_speed": 13,
        "default_interval_ms": 125,
        "default_idle": 6,
    },
    {
        "id": "tomoyo",
        "label": "Tomoyo",
        "dir": "tomoyo",
        "suffix": "_tomoyo",
        "mask_dir": "tomoyo",
        "mask_suffix": "_tomoyo_mask",
        "default_speed": 10,
        "default_interval_ms": 125,
        "default_idle": 6,
    },
]

CHARACTER_BY_ID: Dict[str, Dict[str, object]] = {c["id"]: c for c in CHARACTERS}

PREVIEW_POSES: List[Tuple[str, List[str]]] = [
    ("Running right", ["right1", "right2"]),
    ("Sitting & washing", ["mati2", "jare2"]),
    ("Scratching", ["kaki1", "kaki2"]),
    ("Sleeping", ["sleep1", "sleep2"]),
    ("Alert", ["awake", "mati2"]),
    ("Yawning", ["mati3", "mati2"]),
]

_HEX_RE = re.compile(r"0[xX][0-9a-fA-F]+")
_WIDTH_RE = re.compile(r"#define\s+\S+_width\s+(\d+)")
_HEIGHT_RE = re.compile(r"#define\s+\S+_height\s+(\d+)")

_XBM_CACHE: Dict[Path, Tuple[int, int, bytes]] = {}


def parse_xbm(path: Path) -> Tuple[int, int, bytes]:
    cached = _XBM_CACHE.get(path)
    if cached is not None:
        return cached
    text = path.read_text(encoding="ascii", errors="ignore")
    w_match = _WIDTH_RE.search(text)
    h_match = _HEIGHT_RE.search(text)
    width = int(w_match.group(1)) if w_match else 32
    height = int(h_match.group(1)) if h_match else 32
    brace_start = text.find("{")
    body = text[brace_start:] if brace_start != -1 else text
    raw = bytes(int(tok, 16) & 0xFF for tok in _HEX_RE.findall(body))
    result = (width, height, raw)
    _XBM_CACHE[path] = result
    return result


def find_assets_root() -> Path:
    env_dir = os.environ.get("ONEKO_DATA_DIR")
    if env_dir:
        p = Path(env_dir)
        if (p / "bitmaps").is_dir():
            return p
    here = Path(__file__).resolve()
    for candidate in (here.parent.parent, here.parent.parent / "share" / "oneko"):
        if (candidate / "bitmaps").is_dir():
            return candidate
    return here.parent.parent


def render_sprite_image(
    character_id: str,
    frame: str,
    fg_color: str,
    bg_color: str,
    scale: int = 1,
    transparent_shape: bool = True,
    reverse_video: bool = False,
    dimmed: bool = False,
    opacity: float = 1.0,
    assets_root: Optional[Path] = None,
) -> QImage:
    root = assets_root or find_assets_root()
    meta = CHARACTER_BY_ID.get(character_id, CHARACTERS[0])

    bmp_path = root / "bitmaps" / str(meta["dir"]) / f"{frame}{meta['suffix']}.xbm"
    msk_path = root / "bitmasks" / str(meta["mask_dir"]) / f"{frame}{meta['mask_suffix']}.xbm"

    width, height, bmp_bytes = parse_xbm(bmp_path)
    if msk_path.is_file():
        _, _, msk_bytes = parse_xbm(msk_path)
    else:
        msk_bytes = bytes([0xFF] * len(bmp_bytes))

    fg = QColor(fg_color)
    if not fg.isValid():
        fg = QColor("#000000")
    bg = QColor(bg_color)
    if not bg.isValid():
        bg = QColor("#ffffff")
    if reverse_video:
        fg, bg = bg, fg
    alpha_val = max(0, min(255, int(round(max(0.0, min(1.0, opacity)) * 255))))
    if dimmed:
        alpha_val = min(alpha_val, 135)
    fg.setAlpha(alpha_val)
    bg.setAlpha(alpha_val)

    scale = max(1, min(16, int(scale)))
    img = QImage(width * scale, height * scale, QImage.Format.Format_ARGB32)
    img.fill(0)

    row_bytes = (width + 7) // 8
    fg_rgba = fg.rgba()
    bg_rgba = bg.rgba()

    for y in range(height):
        row_off = y * row_bytes
        for x in range(width):
            byte_idx = row_off + (x >> 3)
            bit_mask = 1 << (x & 7)
            if transparent_shape and byte_idx < len(msk_bytes):
                if not (msk_bytes[byte_idx] & bit_mask):
                    continue
            is_fg = byte_idx < len(bmp_bytes) and bool(bmp_bytes[byte_idx] & bit_mask)
            pixel = fg_rgba if is_fg else bg_rgba
            y0 = y * scale
            x0 = x * scale
            for dy in range(scale):
                for dx in range(scale):
                    img.setPixel(x0 + dx, y0 + dy, pixel)

    return img


def render_sprite_pixmap(
    character_id: str,
    frame: str,
    fg_color: str,
    bg_color: str,
    scale: int = 1,
    transparent_shape: bool = True,
    reverse_video: bool = False,
    dimmed: bool = False,
    opacity: float = 1.0,
    assets_root: Optional[Path] = None,
) -> QPixmap:
    return QPixmap.fromImage(
        render_sprite_image(
            character_id=character_id,
            frame=frame,
            fg_color=fg_color,
            bg_color=bg_color,
            scale=scale,
            transparent_shape=transparent_shape,
            reverse_video=reverse_video,
            dimmed=dimmed,
            opacity=opacity,
            assets_root=assets_root,
        )
    )
