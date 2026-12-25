"""Unit tests for Oneko's XBM renderer, config/CLI builder, and C bitmap scaler."""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "gui"))

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PyQt6.QtGui import QGuiApplication

_APP = QGuiApplication.instance() or QGuiApplication([])

import oneko_gui
import xbm


def test_all_characters_and_poses_render() -> None:
    for meta in xbm.CHARACTERS:
        cid = str(meta["id"])
        for _pose_label, frames in xbm.PREVIEW_POSES:
            for frame in frames:
                for scale in (1, 2, 3):
                    img = xbm.render_sprite_image(
                        character_id=cid,
                        frame=frame,
                        fg_color="#112233",
                        bg_color="#ddeeff",
                        scale=scale,
                        assets_root=ROOT,
                    )
                    assert img.width() == 32 * scale
                    assert img.height() == 32 * scale


def test_build_oneko_args_defaults_and_overrides() -> None:
    sock = Path("/run/user/1000/oneko.sock")
    cfg = oneko_gui.sanitize_config({})
    args = oneko_gui.build_oneko_args(cfg, sock)
    assert "-neko" in args
    assert "-scale" in args and args[args.index("-scale") + 1] == "2"
    assert "-hide-on-fullscreen" in args
    assert "-hide-any-monitor" not in args
    assert "-clickthrough" in args
    assert "-nocursor" in args
    assert "-speed" not in args  # auto_speed is True

    custom = oneko_gui.sanitize_config(
        {
            "character": "tora",
            "scale": 5,
            "fg": "#ff00aa",
            "bg": "#001122",
            "reverse_video": True,
            "transparent_shape": False,
            "auto_speed": False,
            "speed": 42,
            "interval_ms": 250,
            "idle": 12,
            "offset_x": -10,
            "offset_y": 25,
            "follow_mode": "focus",
            "hide_on_fullscreen": True,
            "fullscreen_scope": "any_monitor",
            "clickthrough": False,
            "nocursor": False,
            "min_distance": 75,
            "max_distance": 320,
            "max_distance_mode": "comfort",
            "persistent_sleep": True,
        }
    )
    args2 = oneko_gui.build_oneko_args(custom, sock, manual_hidden=True)
    assert "-tora" in args2
    assert args2[args2.index("-scale") + 1] == "5"
    assert args2[args2.index("-speed") + 1] == "42"
    assert args2[args2.index("-time") + 1] == "250000"
    assert args2[args2.index("-idle") + 1] == "12"
    assert args2[args2.index("-position") + 1] == "-10+25"
    assert args2[args2.index("-min-distance") + 1] == "75"
    assert args2[args2.index("-max-distance") + 1] == "320"
    assert args2[args2.index("-max-distance-mode") + 1] == "comfort"
    assert "-persistent-sleep" in args2
    assert "-tofocus" in args2
    assert "-rv" in args2
    assert "-noshape" in args2
    assert "-hide-any-monitor" in args2
    assert "-start-hidden" in args2
    assert "-clickthrough" not in args2
    assert "-nocursor" not in args2


def test_c_scale_bitmap_exact_nearest_neighbor() -> None:
    """Compile and verify ScaleBitmap() from oneko.c across odd and even scale factors."""
    oneko_c = (ROOT / "oneko.c").read_text(encoding="utf-8")
    start = oneko_c.index("char*\nScaleBitmap(")
    end = oneko_c.index("\n/*\n *      ビットマップデータ", start)
    scale_fn = oneko_c[start:end]

    harness = f"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BITMAP_WIDTH 32
#define BITMAP_HEIGHT 32
char *ProgramName = "test";
int ScaleFactor = 1;

{scale_fn}

int main(void) {{
    unsigned char src[BITMAP_HEIGHT * (BITMAP_WIDTH / 8)];
    memset(src, 0, sizeof(src));
    /* Set a checkerboard + diagonal + edge pattern across byte boundaries */
    for (int y = 0; y < BITMAP_HEIGHT; y++) {{
        for (int x = 0; x < BITMAP_WIDTH; x++) {{
            if (((x + y) % 3 == 0) || (x == y) || (x == 31 && y == 0) || (x == 0 && y == 31)) {{
                src[(x / 8) + y * 4] |= (unsigned char)(1u << (x % 8));
            }}
        }}
    }}

    int scales[] = {{1, 2, 3, 4, 5, 6, 7, 8}};
    for (size_t si = 0; si < sizeof(scales)/sizeof(scales[0]); si++) {{
        ScaleFactor = scales[si];
        unsigned char *dst = (unsigned char *)ScaleBitmap((char *)src);
        int dstRowBytes = (BITMAP_WIDTH * ScaleFactor) / 8;
        for (int dy = 0; dy < BITMAP_HEIGHT * ScaleFactor; dy++) {{
            for (int dx = 0; dx < BITMAP_WIDTH * ScaleFactor; dx++) {{
                int sx = dx / ScaleFactor;
                int sy = dy / ScaleFactor;
                int expected = (src[(sx / 8) + sy * 4] >> (sx % 8)) & 1;
                int actual = (dst[(dx / 8) + dy * dstRowBytes] >> (dx % 8)) & 1;
                if (actual != expected) {{
                    fprintf(stderr, "Mismatch at scale=%d (%d,%d): expected %d got %d\\n",
                            ScaleFactor, dx, dy, expected, actual);
                    free(dst);
                    return 1;
                }}
            }}
        }}
        free(dst);
    }}
    printf("ScaleBitmap verified for scales 1..8\\n");
    return 0;
}}
"""
    with tempfile.TemporaryDirectory() as tmpdir:
        c_file = Path(tmpdir) / "test_scale.c"
        exe = Path(tmpdir) / "test_scale"
        c_file.write_text(harness, encoding="utf-8")
        cc = os.environ.get("CC", "cc")
        subprocess.run([cc, "-O2", "-Wall", "-Werror", "-o", str(exe), str(c_file)], check=True)
        out = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
        assert "ScaleBitmap verified" in out.stdout


def test_snooze_formatting_and_config_sanitization() -> None:
    assert oneko_gui.format_duration_short(45) == "45s"
    assert oneko_gui.format_duration_short(300) == "5m"
    assert oneko_gui.format_duration_short(4 * 3600) == "4h"
    assert oneko_gui.format_duration_short(3 * 3600 + 25 * 60) == "3h 25m"

    now = 1_800_000_000.0
    text = oneko_gui.format_snooze_until(now + 1800, now_ts=now)
    assert "Snoozed until" in text and "30m left" in text

    cfg = oneko_gui.sanitize_config({"snooze_until": 1234567890.5})
    assert "snooze_until" not in cfg


def test_save_config_follows_symlink(monkeypatch, tmp_path) -> None:
    repo_cfg = tmp_path / "repo" / "config.json"
    repo_cfg.parent.mkdir(parents=True)
    repo_cfg.write_text("{}", encoding="utf-8")

    xdg_cfg = tmp_path / "xdg_config"
    link_path = xdg_cfg / "oneko" / "config.json"
    link_path.parent.mkdir(parents=True)
    link_path.symlink_to(repo_cfg)

    monkeypatch.setenv("XDG_CONFIG_HOME", str(xdg_cfg))
    oneko_gui.save_config(oneko_gui.sanitize_config({"character": "tora", "scale": 4}))

    assert link_path.is_symlink()
    assert link_path.resolve() == repo_cfg.resolve()
    assert '"character": "tora"' in repo_cfg.read_text(encoding="utf-8")


def test_translucency_sigmoid_and_cli_args() -> None:
    cfg = oneko_gui.sanitize_config({})
    assert cfg["translucency_enabled"] is True
    assert cfg["base_translucency"] == 25
    assert cfg["close_translucency_enabled"] is True
    assert cfg["max_translucency"] == 80
    assert cfg["close_range"] == 120
    assert cfg["fade_start_enabled"] is True
    assert cfg["fade_start_range"] == 360

    # Endpoints and midpoint of normalized sigmoid
    assert abs(oneko_gui.compute_translucency_percent(0, cfg) - 80.0) < 1e-6
    assert abs(oneko_gui.compute_translucency_percent(120, cfg) - 80.0) < 1e-6
    assert abs(oneko_gui.compute_translucency_percent(240, cfg) - 52.5) < 1e-6
    assert abs(oneko_gui.compute_translucency_percent(360, cfg) - 25.0) < 1e-6
    assert abs(oneko_gui.compute_translucency_percent(900, cfg) - 25.0) < 1e-6

    # Monotonically decreasing translucency across the sigmoid range
    samples = [oneko_gui.compute_translucency_percent(d, cfg) for d in range(120, 361, 20)]
    assert all(samples[i] >= samples[i + 1] for i in range(len(samples) - 1))

    # Step mode when fade_start_enabled is False
    step_cfg = oneko_gui.sanitize_config({"fade_start_enabled": False})
    assert oneko_gui.compute_translucency_percent(119, step_cfg) == 80.0
    assert oneko_gui.compute_translucency_percent(121, step_cfg) == 25.0

    # Baseline-only when close_translucency_enabled is False
    base_cfg = oneko_gui.sanitize_config({"close_translucency_enabled": False})
    assert oneko_gui.compute_translucency_percent(0, base_cfg) == 25.0

    # Opaque when disabled
    off_cfg = oneko_gui.sanitize_config({"translucency_enabled": False})
    assert oneko_gui.compute_translucency_percent(0, off_cfg) == 0.0

    # CLI flags
    sock = Path("/run/user/1000/oneko.sock")
    args_default = oneko_gui.build_oneko_args(cfg, sock)
    assert "-translucency" in args_default
    assert args_default[args_default.index("-base-translucency") + 1] == "25"
    assert args_default[args_default.index("-max-translucency") + 1] == "80"
    assert args_default[args_default.index("-close-range") + 1] == "120"
    assert args_default[args_default.index("-fade-start-range") + 1] == "360"

    args_off = oneko_gui.build_oneko_args(off_cfg, sock)
    assert "-no-translucency" in args_off


def test_wander_config_and_cli_args() -> None:
    sock = Path("/run/user/1000/oneko.sock")
    cfg = oneko_gui.sanitize_config({})
    assert cfg["wander_enabled"] is True
    assert cfg["wander_min_sec"] == 30
    assert cfg["wander_max_sec"] == 90
    assert cfg["wander_radius"] == 450

    # Clamp max >= min
    clamped = oneko_gui.sanitize_config({"wander_min_sec": 60, "wander_max_sec": 10})
    assert clamped["wander_max_sec"] == 60

    args = oneko_gui.build_oneko_args(cfg, sock)
    assert "-wander" in args
    assert args[args.index("-wander-min") + 1] == "30"
    assert args[args.index("-wander-max") + 1] == "90"
    assert args[args.index("-wander-radius") + 1] == "450"

    off_args = oneko_gui.build_oneko_args(
        oneko_gui.sanitize_config({"wander_enabled": False}), sock
    )
    assert "-no-wander" in off_args


def test_zoomies_config_and_cli_args() -> None:
    sock = Path("/run/user/1000/oneko.sock")
    cfg = oneko_gui.sanitize_config({})
    assert cfg["zoomies_enabled"] is True
    assert cfg["zoomies_min_min"] == 15
    assert cfg["zoomies_max_min"] == 45
    assert cfg["zoomies_duration_sec"] == 15

    clamped = oneko_gui.sanitize_config({"zoomies_min_min": 60, "zoomies_max_min": 10})
    assert clamped["zoomies_max_min"] == 60

    args = oneko_gui.build_oneko_args(cfg, sock)
    assert "-zoomies" in args
    assert args[args.index("-zoomies-min") + 1] == "900"
    assert args[args.index("-zoomies-max") + 1] == "2700"
    assert args[args.index("-zoomies-duration") + 1] == "15"

    off_args = oneko_gui.build_oneko_args(
        oneko_gui.sanitize_config({"zoomies_enabled": False}), sock
    )
    assert "-no-zoomies" in off_args


def test_mind_config_cli_args_and_telemetry_parser() -> None:
    sock = Path("/run/user/1000/oneko.sock")
    cfg = oneko_gui.sanitize_config({})
    assert cfg["mind_enabled"] is True
    assert cfg["mind_playfulness"] == 55
    assert cfg["mind_boldness"] == 55
    assert cfg["mind_sociability"] == 55
    assert cfg["mind_energy"] == 55

    clamped = oneko_gui.sanitize_config(
        {
            "mind_playfulness": 250,
            "mind_boldness": -10,
            "mind_sociability": 88,
            "mind_energy": 15,
        }
    )
    assert clamped["mind_playfulness"] == 100
    assert clamped["mind_boldness"] == 0
    assert clamped["mind_sociability"] == 88
    assert clamped["mind_energy"] == 15

    args = oneko_gui.build_oneko_args(clamped, sock)
    assert "-mind" in args
    assert args[args.index("-mind-playfulness") + 1] == "100"
    assert args[args.index("-mind-boldness") + 1] == "0"
    assert args[args.index("-mind-sociability") + 1] == "88"
    assert args[args.index("-mind-energy") + 1] == "15"

    off_args = oneko_gui.build_oneko_args(
        oneko_gui.sanitize_config({"mind_enabled": False}), sock
    )
    assert "-no-mind" in off_args
    assert "-mind" not in off_args

    sample = (
        "enabled=1 mood=curious energy=0.74 arousal=0.38 curiosity=0.69 "
        "nervousness=0.12 attention=0.31 boredom=0.25 trust=0.62 grooming=0.34 "
        "play=0.55 bold=0.55 social=0.55 energetic=0.15 thought=Stalking something interesting"
    )
    parsed = oneko_gui.parse_mind_status(sample)
    assert parsed is not None
    assert parsed["enabled"] is True
    assert parsed["mood"] == "curious"
    assert abs(parsed["curiosity"] - 0.69) < 1e-6
    assert abs(parsed["grooming"] - 0.34) < 1e-6
    assert abs(parsed["energetic"] - 0.15) < 1e-6
    assert parsed["thought"] == "Stalking something interesting"

    assert oneko_gui.parse_mind_status("") is None
    assert oneko_gui.parse_mind_status("OK") is None


def test_toys_config_and_cli_args() -> None:
    sock = Path("/run/user/1000/oneko.sock")
    cfg = oneko_gui.sanitize_config({})
    assert cfg["toys_enabled"] is True
    assert cfg["toys_min_min"] == 4
    assert cfg["toys_max_min"] == 12
    assert cfg["toys_duration_sec"] == 90

    clamped = oneko_gui.sanitize_config(
        {"toys_min_min": 20, "toys_max_min": 5, "toys_duration_sec": 3}
    )
    assert clamped["toys_min_min"] == 20
    assert clamped["toys_max_min"] == 20
    assert clamped["toys_duration_sec"] == 10

    args = oneko_gui.build_oneko_args(cfg, sock)
    assert "-toys" in args
    assert args[args.index("-toys-min") + 1] == "240"
    assert args[args.index("-toys-max") + 1] == "720"
    assert args[args.index("-toys-duration") + 1] == "90"

    off_args = oneko_gui.build_oneko_args(
        oneko_gui.sanitize_config({"toys_enabled": False}), sock
    )
    assert "-no-toys" in off_args
    assert "-toys" not in off_args






