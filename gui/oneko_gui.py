#!/usr/bin/env python3
"""Oneko tray controller, KWin fullscreen bridge, and Qt6 configuration GUI."""

from __future__ import annotations

import argparse
import copy
from datetime import datetime
import json
import math
import os
import signal
import socket
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional

from PyQt6.QtCore import (
    QObject,
    QProcess,
    Qt,
    QTimer,
    pyqtSignal,
    pyqtSlot,
)
from PyQt6.QtDBus import (
    QDBusConnection,
    QDBusInterface,
    QDBusMessage,
)
from PyQt6.QtGui import (
    QAction,
    QActionGroup,
    QBrush,
    QColor,
    QIcon,
    QPainter,
    QPainterPath,
    QPen,
    QPixmap,
)
from PyQt6.QtWidgets import (
    QApplication,
    QButtonGroup,
    QCheckBox,
    QColorDialog,
    QComboBox,
    QDialog,
    QFormLayout,
    QFrame,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMenu,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QRadioButton,
    QScrollArea,
    QSlider,
    QSpinBox,
    QSystemTrayIcon,
    QTabWidget,
    QVBoxLayout,
    QWidget,
)

from xbm import (
    CHARACTER_BY_ID,
    CHARACTERS,
    PREVIEW_POSES,
    find_assets_root,
    render_sprite_pixmap,
)

DBUS_SERVICE = "io.github.mgomezch.Oneko"
DBUS_PATH = "/Oneko"
DBUS_INTERFACE = "io.github.mgomezch.Oneko"
KWIN_SCRIPT_PLUGIN_NAME = "oneko_fullscreen_watcher"

COLOR_PRESETS = [
    ("Classic", "#000000", "#ffffff"),
    ("Tuxedo", "#18181b", "#f4f4f5"),
    ("Calico", "#7c2d12", "#fdba74"),
    ("Midnight", "#e2e8f0", "#1e293b"),
    ("Sakura", "#9d174d", "#fce7f3"),
    ("Terminal", "#14532d", "#4ade80"),
]

MIND_PRESETS = [
    ("Balanced", 55, 55, 55, 55, "A bit of everything: curious, playful, and moderately bold."),
    ("Shy & skittish", 45, 15, 35, 45, "Startles easily, keeps extra distance, warms up slowly."),
    ("Chaos gremlin", 95, 85, 65, 95, "High-energy mischief, short naps, frequent zoomies, fearless play."),
    ("Clingy cuddlebug", 60, 75, 95, 60, "Craves attention, trusts quickly, loves lingering nearby."),
    ("Aloof observer", 30, 70, 20, 40, "Independent and calm; watches quietly and strolls on its own terms."),
    ("Sleepy loaf", 25, 60, 45, 15, "Tires quickly, takes long cozy naps, and wakes up leisurely."),
]

MIND_DRIVE_SPECS = [
    ("energy", "Energy"),
    ("arousal", "Arousal"),
    ("curiosity", "Curiosity"),
    ("nervousness", "Nervousness"),
    ("attention", "Attention need"),
    ("boredom", "Boredom"),
    ("trust", "Trust"),
    ("grooming", "Grooming need"),
]

MIND_MOOD_LABELS = {
    "napping": "Napping",
    "content": "Content",
    "curious": "Curious",
    "playful": "Playful",
    "attention": "Seeking attention",
    "nervous": "Nervous",
    "exploring": "Exploring",
    "zoomies": "Zoomies!",
    "classic": "Classic (mind off)",
}

DEFAULT_CONFIG: Dict[str, Any] = {
    "character": "neko",
    "scale": 2,
    "fg": "#000000",
    "bg": "#ffffff",
    "reverse_video": False,
    "transparent_shape": True,
    "auto_speed": True,
    "speed": 13,
    "interval_ms": 125,
    "idle": 6,
    "min_distance": 0,
    "max_distance": 0,
    "max_distance_mode": "off",  # "off" | "comfort" | "attention" | "leash"
    "persistent_sleep": False,
    "wander_enabled": True,
    "wander_min_sec": 30,
    "wander_max_sec": 90,
    "wander_radius": 450,
    "zoomies_enabled": True,
    "zoomies_min_min": 15,
    "zoomies_max_min": 45,
    "zoomies_duration_sec": 15,
    "mind_enabled": True,
    "mind_playfulness": 55,
    "mind_boldness": 55,
    "mind_sociability": 55,
    "mind_energy": 55,
    "toys_enabled": True,
    "toys_min_min": 4,
    "toys_max_min": 12,
    "toys_duration_sec": 90,
    "offset_x": 0,
    "offset_y": 0,
    "follow_mode": "cursor",  # "cursor" | "focus" | "window_name"
    "target_window_name": "",
    "hide_on_fullscreen": True,
    "fullscreen_scope": "same_monitor",  # "same_monitor" | "any_monitor"
    "clickthrough": True,
    "nocursor": True,
    "translucency_enabled": True,
    "base_translucency": 25,
    "close_translucency_enabled": True,
    "max_translucency": 80,
    "close_range": 120,
    "fade_start_enabled": True,
    "fade_start_range": 360,
}

def compute_translucency_percent(distance: float, cfg: Dict[str, Any]) -> float:
    """Compute effective translucency (0..100%) matching oneko.c's sigmoid curve."""
    if not cfg.get("translucency_enabled", True):
        return 0.0
    t_base = float(cfg.get("base_translucency", 25))
    t_max = float(cfg.get("max_translucency", 80))
    if not cfg.get("close_translucency_enabled", True):
        return t_base
    r_close = float(cfg.get("close_range", 120))
    r_start = float(cfg.get("fade_start_range", 360))
    if distance <= r_close:
        return t_max
    if not cfg.get("fade_start_enabled", True) or r_start <= r_close:
        return t_base
    if distance >= r_start:
        return t_base
    k = 10.0
    u = (distance - r_close) / (r_start - r_close)
    s0 = 1.0 / (1.0 + math.exp(0.5 * k))
    s1 = 1.0 / (1.0 + math.exp(-0.5 * k))
    su = 1.0 / (1.0 + math.exp(-k * (u - 0.5)))
    norm = (su - s0) / (s1 - s0)
    return t_max + (t_base - t_max) * norm


def parse_mind_status(line: str) -> Optional[Dict[str, Any]]:
    """Parse a MIND_STATUS telemetry line from oneko into structured fields."""
    text = (line or "").strip()
    if not text or "=" not in text:
        return None
    thought = ""
    if " thought=" in text:
        prefix, thought = text.split(" thought=", 1)
    elif text.startswith("thought="):
        prefix, thought = "", text[len("thought=") :]
    else:
        prefix = text

    parsed: Dict[str, Any] = {"thought": thought.strip()}
    float_keys = {
        "energy",
        "arousal",
        "curiosity",
        "nervousness",
        "attention",
        "boredom",
        "trust",
        "grooming",
        "play",
        "bold",
        "social",
        "energetic",
    }
    for token in prefix.split():
        if "=" not in token:
            continue
        k, v = token.split("=", 1)
        if k == "enabled":
            parsed[k] = v == "1"
        elif k in float_keys:
            try:
                parsed[k] = max(0.0, min(1.0, float(v)))
            except ValueError:
                parsed[k] = 0.0
        else:
            parsed[k] = v
    if "mood" not in parsed:
        return None
    return parsed

SNOOZE_PRESETS = [
    ("5 minutes", 5),
    ("30 minutes", 30),
    ("4 hours", 4 * 60),
    ("24 hours", 24 * 60),
]


def format_duration_short(seconds: float) -> str:
    total = max(0, int(round(seconds)))
    if total < 60:
        return f"{total}s"
    mins = (total + 59) // 60
    if mins < 60:
        return f"{mins}m"
    hours, rem_mins = divmod(mins, 60)
    if rem_mins == 0:
        return f"{hours}h"
    return f"{hours}h {rem_mins}m"


def format_snooze_until(until_ts: float, now_ts: Optional[float] = None) -> str:
    now = time.time() if now_ts is None else now_ts
    remaining = max(0.0, until_ts - now)
    target_dt = datetime.fromtimestamp(until_ts)
    now_dt = datetime.fromtimestamp(now)
    if target_dt.date() == now_dt.date():
        when = target_dt.strftime("%H:%M")
    else:
        when = target_dt.strftime("%b %d %H:%M")
    return f"Snoozed until {when} ({format_duration_short(remaining)} left)"


def config_path() -> Path:
    xdg = os.environ.get("XDG_CONFIG_HOME")
    base = Path(xdg) if xdg else Path.home() / ".config"
    return base / "oneko" / "config.json"


def state_path() -> Path:
    xdg = os.environ.get("XDG_STATE_HOME")
    base = Path(xdg) if xdg else Path.home() / ".local" / "state"
    return base / "oneko" / "state.json"


def load_state() -> Dict[str, Any]:
    path = state_path()
    if path.is_file():
        try:
            raw = json.loads(path.read_text(encoding="utf-8"))
            if isinstance(raw, dict):
                until = max(0.0, float(raw.get("snooze_until", 0.0) or 0.0))
                return {"snooze_until": until}
        except Exception as exc:
            print(f"oneko-tray: failed to read {path}: {exc}", file=sys.stderr)
    return {"snooze_until": 0.0}


def save_state(state: Dict[str, Any]) -> None:
    path = state_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(state, indent=2) + "\n", encoding="utf-8")
    os.replace(tmp, path)


def runtime_socket_path() -> Path:
    xdg_rt = os.environ.get("XDG_RUNTIME_DIR")
    if xdg_rt and Path(xdg_rt).is_dir():
        return Path(xdg_rt) / "oneko.sock"
    return Path(f"/tmp/oneko-{os.getuid()}.sock")


def find_oneko_binary() -> str:
    env_bin = os.environ.get("ONEKO_BIN")
    if env_bin and os.access(env_bin, os.X_OK):
        return env_bin
    here = Path(__file__).resolve()
    for candidate in (
        here.parent.parent / "oneko",
        here.parent.parent / "bin" / "oneko",
        here.parent / "oneko",
    ):
        if candidate.is_file() and os.access(candidate, os.X_OK):
            return str(candidate)
    return "oneko"


def find_kwin_script() -> Optional[Path]:
    env_script = os.environ.get("ONEKO_KWIN_SCRIPT")
    if env_script and Path(env_script).is_file():
        return Path(env_script)
    here = Path(__file__).resolve()
    for candidate in (
        here.parent.parent / "kwin" / "oneko-fullscreen-watcher.js",
        find_assets_root() / "kwin" / "oneko-fullscreen-watcher.js",
    ):
        if candidate.is_file():
            return candidate
    return None


def load_config() -> Dict[str, Any]:
    cfg = copy.deepcopy(DEFAULT_CONFIG)
    path = config_path()
    if path.is_file():
        try:
            raw = json.loads(path.read_text(encoding="utf-8"))
            if isinstance(raw, dict):
                cfg.update(raw)
        except Exception as exc:
            print(f"oneko-tray: failed to read {path}: {exc}", file=sys.stderr)
    return sanitize_config(cfg)


def sanitize_config(cfg: Dict[str, Any]) -> Dict[str, Any]:
    out = copy.deepcopy(DEFAULT_CONFIG)
    out.update(cfg)
    if out["character"] not in CHARACTER_BY_ID:
        out["character"] = "neko"
    out["scale"] = max(1, min(16, int(out["scale"])))
    for key, fallback in (("fg", "#000000"), ("bg", "#ffffff")):
        c = QColor(str(out[key]))
        out[key] = c.name() if c.isValid() else fallback
    out["reverse_video"] = bool(out["reverse_video"])
    out["transparent_shape"] = bool(out["transparent_shape"])
    out["auto_speed"] = bool(out["auto_speed"])
    out["speed"] = max(1, min(200, int(out["speed"])))
    out["interval_ms"] = max(20, min(2000, int(out["interval_ms"])))
    out["idle"] = max(1, min(200, int(out["idle"])))
    out["min_distance"] = max(0, min(2000, int(out["min_distance"])))
    out["max_distance"] = max(0, min(5000, int(out["max_distance"])))
    if out["max_distance_mode"] not in ("off", "comfort", "attention", "leash"):
        out["max_distance_mode"] = "off"
    out["persistent_sleep"] = bool(out["persistent_sleep"])
    out["wander_enabled"] = bool(out["wander_enabled"])
    out["wander_min_sec"] = max(1, min(3600, int(out["wander_min_sec"])))
    out["wander_max_sec"] = max(out["wander_min_sec"], min(3600, int(out["wander_max_sec"])))
    out["wander_radius"] = max(0, min(5000, int(out["wander_radius"])))
    out["zoomies_enabled"] = bool(out["zoomies_enabled"])
    out["zoomies_min_min"] = max(1, min(1440, int(out["zoomies_min_min"])))
    out["zoomies_max_min"] = max(out["zoomies_min_min"], min(1440, int(out["zoomies_max_min"])))
    out["zoomies_duration_sec"] = max(3, min(300, int(out["zoomies_duration_sec"])))
    out["mind_enabled"] = bool(out["mind_enabled"])
    out["mind_playfulness"] = max(0, min(100, int(out["mind_playfulness"])))
    out["mind_boldness"] = max(0, min(100, int(out["mind_boldness"])))
    out["mind_sociability"] = max(0, min(100, int(out["mind_sociability"])))
    out["mind_energy"] = max(0, min(100, int(out["mind_energy"])))
    out["toys_enabled"] = bool(out["toys_enabled"])
    out["toys_min_min"] = max(1, min(1440, int(out["toys_min_min"])))
    out["toys_max_min"] = max(out["toys_min_min"], min(1440, int(out["toys_max_min"])))
    out["toys_duration_sec"] = max(10, min(3600, int(out["toys_duration_sec"])))
    out["offset_x"] = max(-500, min(500, int(out["offset_x"])))
    out["offset_y"] = max(-500, min(500, int(out["offset_y"])))
    if out["follow_mode"] not in ("cursor", "focus", "window_name"):
        out["follow_mode"] = "cursor"
    out["target_window_name"] = str(out["target_window_name"]).strip()
    out["hide_on_fullscreen"] = bool(out["hide_on_fullscreen"])
    if out["fullscreen_scope"] not in ("same_monitor", "any_monitor"):
        out["fullscreen_scope"] = "same_monitor"
    out["clickthrough"] = bool(out["clickthrough"])
    out["nocursor"] = bool(out["nocursor"])
    out["translucency_enabled"] = bool(out["translucency_enabled"])
    out["base_translucency"] = max(0, min(100, int(out["base_translucency"])))
    out["close_translucency_enabled"] = bool(out["close_translucency_enabled"])
    out["max_translucency"] = max(0, min(100, int(out["max_translucency"])))
    out["close_range"] = max(0, min(5000, int(out["close_range"])))
    out["fade_start_enabled"] = bool(out["fade_start_enabled"])
    out["fade_start_range"] = max(0, min(5000, int(out["fade_start_range"])))
    out.pop("snooze_until", None)
    return out


def save_config(cfg: Dict[str, Any]) -> None:
    path = config_path()
    target = path.resolve() if path.is_symlink() else path
    clean = sanitize_config(cfg)
    try:
        target.parent.mkdir(parents=True, exist_ok=True)
        tmp = target.with_suffix(".json.tmp")
        tmp.write_text(json.dumps(clean, indent=2) + "\n", encoding="utf-8")
        os.replace(tmp, target)
    except OSError as exc:
        print(f"oneko-tray: could not save config to {target}: {exc}", file=sys.stderr)


def build_oneko_args(
    cfg: Dict[str, Any],
    sock_path: Path,
    manual_hidden: bool = False,
) -> List[str]:
    args: List[str] = [
        f"-{cfg['character']}",
        "-scale",
        str(cfg["scale"]),
        "-fg",
        str(cfg["fg"]),
        "-bg",
        str(cfg["bg"]),
        "-time",
        str(int(cfg["interval_ms"]) * 1000),
        "-idle",
        str(cfg["idle"]),
        "-control-socket",
        str(sock_path),
    ]
    if not cfg["auto_speed"]:
        args.extend(["-speed", str(cfg["speed"])])
    if cfg["reverse_video"]:
        args.append("-rv")
    if not cfg["transparent_shape"]:
        args.append("-noshape")
    if cfg["offset_x"] != 0 or cfg["offset_y"] != 0:
        args.extend(["-position", f"{int(cfg['offset_x']):+d}{int(cfg['offset_y']):+d}"])
    if cfg["follow_mode"] == "focus":
        args.append("-tofocus")
    elif cfg["follow_mode"] == "window_name" and cfg["target_window_name"]:
        args.extend(["-toname", cfg["target_window_name"]])
    if cfg["clickthrough"]:
        args.append("-clickthrough")
    if cfg["min_distance"] > 0:
        args.extend(["-min-distance", str(cfg["min_distance"])])
    if cfg["max_distance_mode"] != "off" and cfg["max_distance"] > 0:
        args.extend(["-max-distance", str(cfg["max_distance"])])
        args.extend(["-max-distance-mode", str(cfg["max_distance_mode"])])
    if cfg["persistent_sleep"]:
        args.append("-persistent-sleep")
    if cfg["wander_enabled"]:
        args.extend(
            [
                "-wander",
                "-wander-min",
                str(cfg["wander_min_sec"]),
                "-wander-max",
                str(cfg["wander_max_sec"]),
                "-wander-radius",
                str(cfg["wander_radius"]),
            ]
        )
    else:
        args.append("-no-wander")
    if cfg["zoomies_enabled"]:
        args.extend(
            [
                "-zoomies",
                "-zoomies-min",
                str(int(cfg["zoomies_min_min"]) * 60),
                "-zoomies-max",
                str(int(cfg["zoomies_max_min"]) * 60),
                "-zoomies-duration",
                str(int(cfg["zoomies_duration_sec"])),
            ]
        )
    else:
        args.append("-no-zoomies")
    if cfg["mind_enabled"]:
        args.extend(
            [
                "-mind",
                "-mind-playfulness",
                str(int(cfg["mind_playfulness"])),
                "-mind-boldness",
                str(int(cfg["mind_boldness"])),
                "-mind-sociability",
                str(int(cfg["mind_sociability"])),
                "-mind-energy",
                str(int(cfg["mind_energy"])),
            ]
        )
    else:
        args.append("-no-mind")
    if cfg["toys_enabled"]:
        args.extend(
            [
                "-toys",
                "-toys-min",
                str(int(cfg["toys_min_min"]) * 60),
                "-toys-max",
                str(int(cfg["toys_max_min"]) * 60),
                "-toys-duration",
                str(int(cfg["toys_duration_sec"])),
            ]
        )
    else:
        args.append("-no-toys")
    if cfg["nocursor"]:
        args.append("-nocursor")
    if cfg["translucency_enabled"]:
        args.extend(["-translucency", "-base-translucency", str(cfg["base_translucency"])])
        if cfg["close_translucency_enabled"]:
            args.extend(
                [
                    "-max-translucency",
                    str(cfg["max_translucency"]),
                    "-close-range",
                    str(cfg["close_range"]),
                ]
            )
            if cfg["fade_start_enabled"]:
                args.extend(["-fade-start-range", str(cfg["fade_start_range"])])
            else:
                args.append("-no-fade-start")
        else:
            args.append("-no-close-translucency")
    else:
        args.append("-no-translucency")
    if cfg["hide_on_fullscreen"]:
        args.append("-hide-on-fullscreen")
    if cfg["fullscreen_scope"] == "any_monitor":
        args.append("-hide-any-monitor")
    if manual_hidden:
        args.append("-start-hidden")
    return args


class OnekoDBusObject(QObject):
    """Dedicated QObject exposing Oneko's session D-Bus control methods."""

    def __init__(self, controller: "OnekoController") -> None:
        super().__init__(controller)
        self._controller = controller

    @pyqtSlot(str)
    def SetFullscreenOutputs(self, outputs_csv: str) -> None:
        outputs = [tok.strip() for tok in outputs_csv.split(",") if tok.strip()]
        self._controller.set_fullscreen_outputs(outputs)

    @pyqtSlot(int, int)
    def SetCursorPos(self, x: int, y: int) -> None:
        self._controller.set_cursor_pos(x, y)

    @pyqtSlot(int, int, int, int)
    def SetActiveWindow(self, x: int, y: int, width: int, height: int) -> None:
        self._controller.set_active_window(x, y, width, height)

    @pyqtSlot()
    def OpenSettings(self) -> None:
        self._controller.request_open_settings.emit()

    @pyqtSlot()
    def ToggleVisible(self) -> None:
        self._controller.toggle_manual_hidden()

    @pyqtSlot(int)
    def SnoozeMinutes(self, minutes: int) -> None:
        if minutes > 0:
            self._controller.snooze_seconds(int(minutes) * 60)

    @pyqtSlot(int)
    def SnoozeSeconds(self, seconds: int) -> None:
        if seconds > 0:
            self._controller.snooze_seconds(int(seconds))

    @pyqtSlot()
    def CancelSnooze(self) -> None:
        self._controller.cancel_snooze()

    @pyqtSlot()
    def TriggerZoomies(self) -> None:
        self._controller.trigger_zoomies()

    @pyqtSlot(str)
    def SendMindStimulus(self, stimulus: str) -> None:
        self._controller.send_mind_stimulus(stimulus)

    @pyqtSlot(result=str)
    def GetMindStatus(self) -> str:
        return self._controller.query_mind_status_raw()

    @pyqtSlot(str)
    def SpawnToy(self, toy_type: str) -> None:
        self._controller.spawn_toy(toy_type)

    @pyqtSlot()
    def ClearToy(self) -> None:
        self._controller.clear_toy()

    @pyqtSlot(result=str)
    def GetToyStatus(self) -> str:
        return self._controller.query_toy_status_raw()

    @pyqtSlot(result=str)
    def GetStatus(self) -> str:
        return self._controller.status_summary()


class KWinFullscreenBridge(QObject):
    """Loads the KWin 6 fullscreen watcher script and reloads it if KWin restarts."""

    def __init__(self, parent: Optional[QObject] = None) -> None:
        super().__init__(parent)
        self._script_path = find_kwin_script()
        self._loaded = False

        bus = QDBusConnection.sessionBus()
        bus.connect(
            "org.freedesktop.DBus",
            "/org/freedesktop/DBus",
            "org.freedesktop.DBus",
            "NameOwnerChanged",
            self._on_name_owner_changed,
        )

    @pyqtSlot(str, str, str)
    def _on_name_owner_changed(self, name: str, old_owner: str, new_owner: str) -> None:
        if name == "org.kde.KWin" and new_owner:
            QTimer.singleShot(500, self.load_script)

    def load_script(self) -> bool:
        if not self._script_path or not self._script_path.is_file():
            return False
        bus = QDBusConnection.sessionBus()
        if not bus.isConnected():
            return False

        scripting = QDBusInterface(
            "org.kde.KWin",
            "/Scripting",
            "org.kde.kwin.Scripting",
            bus,
        )
        if not scripting.isValid():
            return False

        scripting.call("unloadScript", KWIN_SCRIPT_PLUGIN_NAME)
        reply = scripting.call("loadScript", str(self._script_path), KWIN_SCRIPT_PLUGIN_NAME)
        if reply.type() == QDBusMessage.MessageType.ErrorMessage or not reply.arguments():
            print(
                f"oneko-tray: failed to load KWin script: {reply.errorMessage()}",
                file=sys.stderr,
            )
            return False

        script_id = reply.arguments()[0]
        if isinstance(script_id, int) and script_id >= 0:
            runner = QDBusInterface(
                "org.kde.KWin",
                f"/Scripting/Script{script_id}",
                "org.kde.kwin.Script",
                bus,
            )
            if runner.isValid():
                runner.call("run")
            else:
                scripting.call("start")
            self._loaded = True
            return True
        return False

    def unload_script(self) -> None:
        if not self._loaded:
            return
        bus = QDBusConnection.sessionBus()
        if not bus.isConnected():
            return
        scripting = QDBusInterface(
            "org.kde.KWin",
            "/Scripting",
            "org.kde.kwin.Scripting",
            bus,
        )
        if scripting.isValid():
            scripting.call("unloadScript", KWIN_SCRIPT_PLUGIN_NAME)
        self._loaded = False


class OnekoController(QObject):
    """Supervises the oneko C child process and coordinates live config/fullscreen state."""

    state_changed = pyqtSignal()
    request_open_settings = pyqtSignal()

    def __init__(self, parent: Optional[QObject] = None) -> None:
        super().__init__(parent)
        self.config: Dict[str, Any] = load_config()
        self._state: Dict[str, Any] = load_state()
        self.socket_path: Path = runtime_socket_path()
        self.manual_hidden: bool = False
        self.fullscreen_outputs: List[str] = []
        self.kwin_active: bool = False
        self._last_cursor: Optional[tuple[int, int]] = None
        self._last_active_window: Optional[tuple[int, int, int, int]] = None
        self._stream_sock: Optional[socket.socket] = None
        self._stopping: bool = False
        self._restarting: bool = False
        self._sync_attempts: int = 0

        self._proc = QProcess(self)
        self._proc.setProcessChannelMode(QProcess.ProcessChannelMode.ForwardedChannels)
        self._proc.finished.connect(self._on_process_finished)

        self._sync_timer = QTimer(self)
        self._sync_timer.setSingleShot(True)
        self._sync_timer.timeout.connect(self._sync_state_to_child)

        self._restart_timer = QTimer(self)
        self._restart_timer.setSingleShot(True)
        self._restart_timer.timeout.connect(self.start_child)

        self._snooze_timer = QTimer(self)
        self._snooze_timer.setSingleShot(True)
        self._snooze_timer.timeout.connect(self._on_snooze_tick)

        self._kwin = KWinFullscreenBridge(self)

        # Restore persisted snooze deadline if still in the future.
        saved_until = float(self._state.get("snooze_until", 0.0))
        if saved_until > time.time():
            self.manual_hidden = True
            self._schedule_snooze_tick()
        elif saved_until > 0.0:
            self._state["snooze_until"] = 0.0
            save_state(self._state)

    def start(self) -> None:
        self._stopping = False
        self.start_child()
        self.kwin_active = self._kwin.load_script()
        self.state_changed.emit()

    def stop(self) -> None:
        self._stopping = True
        self._restart_timer.stop()
        self._sync_timer.stop()
        self._snooze_timer.stop()
        self._kwin.unload_script()
        self._stop_child()

    def start_child(self) -> None:
        if self._stopping:
            return
        if self._proc.state() != QProcess.ProcessState.NotRunning:
            return
        binary = find_oneko_binary()
        args = build_oneko_args(self.config, self.socket_path, self.manual_hidden)
        self._proc.start(binary, args)
        self._sync_attempts = 0
        self._sync_timer.start(100)
        self.state_changed.emit()

    def _close_stream_socket(self) -> None:
        if self._stream_sock is not None:
            try:
                self._stream_sock.close()
            except OSError:
                pass
            self._stream_sock = None

    def _send_stream_line(self, line: str) -> bool:
        if not self.socket_path.exists():
            self._close_stream_socket()
            return False
        payload = (line + "\n").encode("utf-8")
        for _ in range(2):
            if self._stream_sock is None:
                try:
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.settimeout(0.2)
                    s.connect(str(self.socket_path))
                    s.setblocking(False)
                    self._stream_sock = s
                except OSError:
                    self._close_stream_socket()
                    return False
            try:
                self._stream_sock.sendall(payload)
                return True
            except OSError:
                self._close_stream_socket()
        return False

    def _stop_child(self) -> None:
        self._close_stream_socket()
        if self._proc.state() == QProcess.ProcessState.NotRunning:
            return
        self._send_command("QUIT")
        if not self._proc.waitForFinished(1500):
            self._proc.terminate()
            if not self._proc.waitForFinished(1500):
                self._proc.kill()
                self._proc.waitForFinished(500)

    def restart_child(self) -> None:
        self._restarting = True
        self._stop_child()
        self._restarting = False
        self.start_child()

    def _on_process_finished(self, exit_code: int, exit_status: QProcess.ExitStatus) -> None:
        if not self._stopping and not self._restarting:
            print(
                f"oneko-tray: oneko exited unexpectedly (code={exit_code}), restarting...",
                file=sys.stderr,
            )
            self._restart_timer.start(1000)
        self.state_changed.emit()

    def _send_command(self, cmd: str) -> Optional[str]:
        if not self.socket_path.exists():
            return None
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
                s.settimeout(0.4)
                s.connect(str(self.socket_path))
                s.sendall((cmd + "\n").encode("utf-8"))
                return s.recv(1024).decode("utf-8", errors="ignore").strip()
        except OSError:
            return None

    def _sync_state_to_child(self) -> None:
        if self._stopping or self._proc.state() == QProcess.ProcessState.NotRunning:
            return
        if not self.socket_path.exists():
            self._sync_attempts += 1
            if self._sync_attempts < 25:
                self._sync_timer.start(80)
            return

        self._send_command(f"AUTO_HIDE {1 if self.config['hide_on_fullscreen'] else 0}")
        self._send_command(
            f"AUTO_HIDE_ANY {1 if self.config['fullscreen_scope'] == 'any_monitor' else 0}"
        )
        if self.kwin_active or self.fullscreen_outputs:
            joined = " ".join(self.fullscreen_outputs)
            cmd = f"FULLSCREEN_OUTPUTS {joined}".rstrip()
            self._send_command(cmd)
        if self._last_cursor is not None:
            self._send_stream_line(f"POINTER {self._last_cursor[0]} {self._last_cursor[1]}")
        if self._last_active_window is not None:
            x, y, w, h = self._last_active_window
            if w > 0 and h > 0:
                self._send_stream_line(f"ACTIVE_WINDOW {x} {y} {w} {h}")
            else:
                self._send_stream_line("ACTIVE_WINDOW")
        self._send_command(
            f"CHASE_CONFIG {int(self.config['min_distance'])} "
            f"{int(self.config['max_distance'])} "
            f"{self.config['max_distance_mode']} "
            f"{1 if self.config['persistent_sleep'] else 0}"
        )
        self._send_translucency_config(self.config)
        self._send_wander_config(self.config)
        self._send_zoomies_config(self.config)
        self._send_mind_config(self.config)
        self._send_toy_config(self.config)
        self._send_command("HIDE" if self.manual_hidden else "SHOW")
        self.state_changed.emit()

    def _send_toy_config(self, cfg: Dict[str, Any]) -> None:
        self._send_command(
            f"TOY_CONFIG "
            f"{1 if cfg['toys_enabled'] else 0} "
            f"{int(cfg['toys_min_min']) * 60} "
            f"{int(cfg['toys_max_min']) * 60} "
            f"{int(cfg['toys_duration_sec'])}"
        )

    def spawn_toy(self, toy_type: str = "") -> None:
        if self.manual_hidden:
            self.cancel_snooze()
        tt = str(toy_type).strip().lower()
        if tt in ("ball", "yarn", "mouse"):
            self._send_command(f"SPAWN_TOY {tt}")
        else:
            self._send_command("SPAWN_TOY")
        self.state_changed.emit()

    def clear_toy(self) -> None:
        self._send_command("CLEAR_TOY")
        self.state_changed.emit()

    def query_toy_status_raw(self) -> str:
        return self._send_command("TOY_STATUS") or ""

    def _send_mind_config(self, cfg: Dict[str, Any]) -> None:
        self._send_command(
            f"MIND_CONFIG "
            f"{1 if cfg['mind_enabled'] else 0} "
            f"{int(cfg['mind_playfulness'])} "
            f"{int(cfg['mind_boldness'])} "
            f"{int(cfg['mind_sociability'])} "
            f"{int(cfg['mind_energy'])}"
        )

    def send_mind_stimulus(self, stimulus: str) -> None:
        stim = str(stimulus).strip().lower()
        if stim not in ("pet", "play", "startle", "zoomies"):
            return
        if self.manual_hidden and stim in ("pet", "play", "zoomies"):
            self.cancel_snooze()
        self._send_command(f"MIND_STIMULUS {stim}")
        self.state_changed.emit()

    def query_mind_status_raw(self) -> str:
        return self._send_command("MIND_STATUS") or ""

    def query_mind_status(self) -> Optional[Dict[str, Any]]:
        raw = self._send_command("MIND_STATUS")
        if not raw:
            return None
        return parse_mind_status(raw)

    def _send_zoomies_config(self, cfg: Dict[str, Any]) -> None:
        self._send_command(
            f"ZOOMIES_CONFIG "
            f"{1 if cfg['zoomies_enabled'] else 0} "
            f"{int(cfg['zoomies_min_min']) * 60} "
            f"{int(cfg['zoomies_max_min']) * 60} "
            f"{int(cfg['zoomies_duration_sec'])}"
        )

    def trigger_zoomies(self) -> None:
        if self.manual_hidden:
            self.cancel_snooze()
        self._send_command("TRIGGER_ZOOMIES")
        self.state_changed.emit()

    def _send_wander_config(self, cfg: Dict[str, Any]) -> None:
        self._send_command(
            f"WANDER_CONFIG "
            f"{1 if cfg['wander_enabled'] else 0} "
            f"{int(cfg['wander_min_sec'])} "
            f"{int(cfg['wander_max_sec'])} "
            f"{int(cfg['wander_radius'])}"
        )

    def _send_translucency_config(self, cfg: Dict[str, Any]) -> None:
        self._send_command(
            f"TRANSLUCENCY_CONFIG "
            f"{1 if cfg['translucency_enabled'] else 0} "
            f"{int(cfg['base_translucency'])} "
            f"{1 if cfg['close_translucency_enabled'] else 0} "
            f"{int(cfg['max_translucency'])} "
            f"{int(cfg['close_range'])} "
            f"{1 if cfg['fade_start_enabled'] else 0} "
            f"{int(cfg['fade_start_range'])}"
        )

    def set_cursor_pos(self, x: int, y: int) -> None:
        self._last_cursor = (int(x), int(y))
        self._send_stream_line(f"POINTER {int(x)} {int(y)}")

    def set_active_window(self, x: int, y: int, width: int, height: int) -> None:
        self._last_active_window = (int(x), int(y), int(width), int(height))
        if width > 0 and height > 0:
            self._send_stream_line(f"ACTIVE_WINDOW {int(x)} {int(y)} {int(width)} {int(height)}")
        else:
            self._send_stream_line("ACTIVE_WINDOW")

    def set_fullscreen_outputs(self, outputs: List[str]) -> None:
        self.kwin_active = True
        self.fullscreen_outputs = outputs
        joined = " ".join(outputs)
        cmd = f"FULLSCREEN_OUTPUTS {joined}".rstrip()
        if self._send_command(cmd) is None:
            self._sync_attempts = 0
            self._sync_timer.start(100)
        self.state_changed.emit()

    def is_snoozed(self) -> bool:
        return float(self._state.get("snooze_until", 0.0)) > time.time()

    def snooze_until(self) -> float:
        return float(self._state.get("snooze_until", 0.0))

    def _schedule_snooze_tick(self) -> None:
        until = self.snooze_until()
        remaining = until - time.time()
        if remaining <= 0.0:
            self._snooze_timer.stop()
            return
        # Cap tick interval to 15s so suspend/resume and menu countdown stay fresh.
        delay_ms = min(15_000, max(200, int(remaining * 1000)))
        self._snooze_timer.start(delay_ms)

    def _on_snooze_tick(self) -> None:
        until = self.snooze_until()
        if until <= 0.0:
            return
        if time.time() >= until:
            self._state["snooze_until"] = 0.0
            save_state(self._state)
            self.manual_hidden = False
            self._send_command("SHOW")
            self.state_changed.emit()
        else:
            self._schedule_snooze_tick()
            self.state_changed.emit()

    def snooze_seconds(self, seconds: float) -> None:
        if seconds <= 0:
            return
        until = time.time() + float(seconds)
        self._state["snooze_until"] = until
        save_state(self._state)
        self.manual_hidden = True
        self._send_command("HIDE")
        self._schedule_snooze_tick()
        self.state_changed.emit()

    def cancel_snooze(self) -> None:
        self._snooze_timer.stop()
        if self._state.get("snooze_until", 0.0) != 0.0:
            self._state["snooze_until"] = 0.0
            save_state(self._state)
        self.manual_hidden = False
        self._send_command("SHOW")
        self.state_changed.emit()

    def set_manual_hidden(self, hidden: bool) -> None:
        self.manual_hidden = bool(hidden)
        self._snooze_timer.stop()
        if self._state.get("snooze_until", 0.0) != 0.0:
            self._state["snooze_until"] = 0.0
            save_state(self._state)
        self._send_command(
            f"CHASE_CONFIG {int(self.config['min_distance'])} "
            f"{int(self.config['max_distance'])} "
            f"{self.config['max_distance_mode']} "
            f"{1 if self.config['persistent_sleep'] else 0}"
        )
        self._send_translucency_config(self.config)
        self._send_wander_config(self.config)
        self._send_zoomies_config(self.config)
        self._send_mind_config(self.config)
        self._send_toy_config(self.config)
        self._send_command("HIDE" if self.manual_hidden else "SHOW")
        self.state_changed.emit()

    def toggle_manual_hidden(self) -> None:
        self.set_manual_hidden(not self.manual_hidden)

    def apply_config(self, new_cfg: Dict[str, Any]) -> None:
        clean = sanitize_config(new_cfg)
        old = self.config
        self.config = clean
        save_config(clean)

        live_only_keys = {
            "hide_on_fullscreen",
            "fullscreen_scope",
            "min_distance",
            "max_distance",
            "max_distance_mode",
            "persistent_sleep",
            "translucency_enabled",
            "base_translucency",
            "close_translucency_enabled",
            "max_translucency",
            "close_range",
            "fade_start_enabled",
            "fade_start_range",
            "wander_enabled",
            "wander_min_sec",
            "wander_max_sec",
            "wander_radius",
            "zoomies_enabled",
            "zoomies_min_min",
            "zoomies_max_min",
            "zoomies_duration_sec",
            "mind_enabled",
            "mind_playfulness",
            "mind_boldness",
            "mind_sociability",
            "mind_energy",
            "toys_enabled",
            "toys_min_min",
            "toys_max_min",
            "toys_duration_sec",
            "snooze_until",
        }
        changed_keys = {k for k in clean if clean.get(k) != old.get(k)}

        if not changed_keys:
            return
        if changed_keys.issubset(live_only_keys) and self._proc.state() != QProcess.ProcessState.NotRunning:
            self._send_command(f"AUTO_HIDE {1 if clean['hide_on_fullscreen'] else 0}")
            self._send_command(
                f"AUTO_HIDE_ANY {1 if clean['fullscreen_scope'] == 'any_monitor' else 0}"
            )
            self._send_command(
                f"CHASE_CONFIG {int(clean['min_distance'])} "
                f"{int(clean['max_distance'])} "
                f"{clean['max_distance_mode']} "
                f"{1 if clean['persistent_sleep'] else 0}"
            )
            self._send_translucency_config(clean)
            self._send_wander_config(clean)
            self._send_zoomies_config(clean)
            self._send_mind_config(clean)
            self._send_toy_config(clean)
            self.state_changed.emit()
        else:
            self.restart_child()

    def status_summary(self) -> str:
        if self._proc.state() == QProcess.ProcessState.NotRunning:
            return "Stopped"
        if self.is_snoozed():
            return format_snooze_until(self.snooze_until())
        if self.manual_hidden:
            return "Disabled (paused)"
        if self.config["hide_on_fullscreen"] and self.fullscreen_outputs:
            outs = ", ".join(self.fullscreen_outputs)
            if self.config["fullscreen_scope"] == "any_monitor":
                return f"Hidden (fullscreen on {outs})"
            return f"Fullscreen active on {outs}"
        char_name = CHARACTER_BY_ID.get(self.config["character"], CHARACTERS[0])["label"]
        return f"Running • {char_name} • {self.config['scale']}×"


class SpritePreviewWidget(QFrame):
    """Animated pixel-art preview widget with subtle checkerboard backdrop."""

    def __init__(self, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.setFrameShape(QFrame.Shape.StyledPanel)
        self.setFrameShadow(QFrame.Shadow.Sunken)
        self.setMinimumSize(180, 150)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setToolTip("Click to cycle preview animation pose")

        self._cfg: Dict[str, Any] = copy.deepcopy(DEFAULT_CONFIG)
        self._pose_index: int = 0
        self._frame_index: int = 0

        self._timer = QTimer(self)
        self._timer.timeout.connect(self._advance_frame)
        self._timer.start(220)

    def set_preview_config(self, cfg: Dict[str, Any]) -> None:
        self._cfg = copy.deepcopy(cfg)
        interval = max(80, min(600, int(cfg.get("interval_ms", 125))))
        self._timer.setInterval(interval)
        self.update()

    def current_pose_label(self) -> str:
        return PREVIEW_POSES[self._pose_index][0]

    def next_pose(self) -> None:
        self._pose_index = (self._pose_index + 1) % len(PREVIEW_POSES)
        self._frame_index = 0
        self.update()

    def mousePressEvent(self, event) -> None:
        self.next_pose()
        super().mousePressEvent(event)

    def _advance_frame(self) -> None:
        frames = PREVIEW_POSES[self._pose_index][1]
        self._frame_index = (self._frame_index + 1) % len(frames)
        self.update()

    def paintEvent(self, event) -> None:
        super().paintEvent(event)
        painter = QPainter(self)
        rect = self.contentsRect()

        # Subtle checkerboard background so both dark and light sprites stay crisp
        tile = 12
        c1 = QColor(128, 128, 128, 35)
        c2 = QColor(128, 128, 128, 65)
        for y in range(rect.top(), rect.bottom() + 1, tile):
            for x in range(rect.left(), rect.right() + 1, tile):
                is_alt = (((x - rect.left()) // tile) + ((y - rect.top()) // tile)) % 2 == 0
                painter.fillRect(x, y, tile, tile, QBrush(c1 if is_alt else c2))

        frames = PREVIEW_POSES[self._pose_index][1]
        frame_name = frames[self._frame_index % len(frames)]
        requested_scale = int(self._cfg.get("scale", 2))
        max_fit_scale = max(1, min(rect.width() // 32, rect.height() // 32))
        draw_scale = min(requested_scale, max_fit_scale)

        base_opacity = (
            1.0 - float(self._cfg.get("base_translucency", 0)) / 100.0
            if self._cfg.get("translucency_enabled", True)
            else 1.0
        )
        pix = render_sprite_pixmap(
            character_id=str(self._cfg.get("character", "neko")),
            frame=frame_name,
            fg_color=str(self._cfg.get("fg", "#000000")),
            bg_color=str(self._cfg.get("bg", "#ffffff")),
            scale=draw_scale,
            transparent_shape=bool(self._cfg.get("transparent_shape", True)),
            reverse_video=bool(self._cfg.get("reverse_video", False)),
            opacity=base_opacity,
        )
        px = rect.left() + (rect.width() - pix.width()) // 2
        py = rect.top() + (rect.height() - pix.height()) // 2
        painter.drawPixmap(px, py, pix)

        if draw_scale < requested_scale:
            painter.setPen(self.palette().text().color())
            painter.drawText(
                rect.adjusted(6, 4, -6, -4),
                Qt.AlignmentFlag.AlignBottom | Qt.AlignmentFlag.AlignRight,
                f"preview capped at {draw_scale}× (live: {requested_scale}×)",
            )


class ColorPickerRow(QWidget):
    """Color swatch button paired with a hex/X11 color line edit."""

    color_changed = pyqtSignal(str)

    def __init__(self, initial: str, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self._color = initial

        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(6)

        self._swatch = QPushButton()
        self._swatch.setFixedSize(36, 26)
        self._swatch.clicked.connect(self._open_dialog)

        self._edit = QLineEdit(initial)
        self._edit.setMaxLength(32)
        self._edit.textChanged.connect(self._on_text_changed)

        layout.addWidget(self._swatch)
        layout.addWidget(self._edit, 1)
        self._update_swatch()

    def color(self) -> str:
        return self._color

    def set_color(self, value: str) -> None:
        c = QColor(value)
        if not c.isValid():
            return
        self._color = c.name()
        if self._edit.text() != self._color:
            self._edit.blockSignals(True)
            self._edit.setText(self._color)
            self._edit.blockSignals(False)
        self._update_swatch()

    def _update_swatch(self) -> None:
        self._swatch.setStyleSheet(
            f"background-color: {self._color}; border: 1px solid palette(mid); border-radius: 3px;"
        )

    def _on_text_changed(self, text: str) -> None:
        c = QColor(text.strip())
        if c.isValid():
            self._color = c.name()
            self._update_swatch()
            self.color_changed.emit(self._color)

    def _open_dialog(self) -> None:
        chosen = QColorDialog.getColor(QColor(self._color), self, "Select color")
        if chosen.isValid():
            self.set_color(chosen.name())
            self.color_changed.emit(self._color)


class TranslucencyCurveWidget(QFrame):
    """Live plot showing distance-vs-translucency response (including sigmoid ramp)."""

    def __init__(self, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.setFrameShape(QFrame.Shape.StyledPanel)
        self.setFrameShadow(QFrame.Shadow.Sunken)
        self.setMinimumHeight(86)
        self._cfg: Dict[str, Any] = copy.deepcopy(DEFAULT_CONFIG)

    def set_config(self, cfg: Dict[str, Any]) -> None:
        self._cfg = copy.deepcopy(cfg)
        self.update()

    def paintEvent(self, event) -> None:
        super().paintEvent(event)
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
        rect = self.contentsRect().adjusted(36, 10, -12, -20)
        if rect.width() < 20 or rect.height() < 20:
            return

        r_close = int(self._cfg.get("close_range", 120))
        r_start = int(self._cfg.get("fade_start_range", 360))
        max_dist = max(400, int(max(r_close, r_start) * 1.35))

        def x_for(d: float) -> float:
            return rect.left() + (d / max_dist) * rect.width()

        def y_for(pct: float) -> float:
            return rect.bottom() - (pct / 100.0) * rect.height()

        # Subtle gridlines (0%, 50%, 100%)
        grid_pen = QPen(self.palette().mid().color(), 1, Qt.PenStyle.DotLine)
        painter.setPen(grid_pen)
        for pct in (0, 50, 100):
            y = int(round(y_for(pct)))
            painter.drawLine(rect.left(), y, rect.right(), y)

        text_color = self.palette().placeholderText().color()
        painter.setPen(text_color)
        painter.drawText(2, int(y_for(100)) + 4, "100%")
        painter.drawText(8, int(y_for(50)) + 4, "50%")
        painter.drawText(14, int(y_for(0)) + 4, "0%")
        painter.drawText(rect.left(), rect.bottom() + 14, "0 px")
        painter.drawText(rect.right() - 42, rect.bottom() + 14, f"{max_dist} px")

        # Range markers
        if self._cfg.get("translucency_enabled") and self._cfg.get("close_translucency_enabled"):
            marker_pen = QPen(self.palette().mid().color(), 1, Qt.PenStyle.DashLine)
            painter.setPen(marker_pen)
            xc = int(round(x_for(r_close)))
            painter.drawLine(xc, rect.top(), xc, rect.bottom())
            if self._cfg.get("fade_start_enabled") and r_start > r_close:
                xs = int(round(x_for(r_start)))
                painter.drawLine(xs, rect.top(), xs, rect.bottom())

        # Curve path
        accent = self.palette().highlight().color()
        path = QPainterPath()
        fill_path = QPainterPath()
        steps = max(40, rect.width() // 2)
        for i in range(steps + 1):
            d = (i / steps) * max_dist
            pct = compute_translucency_percent(d, self._cfg)
            px = x_for(d)
            py = y_for(pct)
            if i == 0:
                path.moveTo(px, py)
                fill_path.moveTo(px, rect.bottom())
                fill_path.lineTo(px, py)
            else:
                path.lineTo(px, py)
                fill_path.lineTo(px, py)
        fill_path.lineTo(rect.right(), rect.bottom())
        fill_path.closeSubpath()

        fill_color = QColor(accent)
        fill_color.setAlpha(45)
        painter.fillPath(fill_path, QBrush(fill_color))
        painter.setPen(QPen(accent, 2.0))
        painter.drawPath(path)


class SettingsDialog(QDialog):
    """Qt6 configuration window for Oneko."""

    def __init__(self, controller: OnekoController, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self._controller = controller
        self.setWindowTitle("Oneko settings")
        self.setMinimumWidth(520)

        self._build_ui()
        self.load_from_config(controller.config)
        controller.state_changed.connect(self._refresh_status)
        self._refresh_status()

        self._mind_poll_timer = QTimer(self)
        self._mind_poll_timer.setInterval(350)
        self._mind_poll_timer.timeout.connect(self._refresh_mind_telemetry)

    def showEvent(self, event) -> None:
        super().showEvent(event)
        self._refresh_mind_telemetry()
        self._mind_poll_timer.start()

    def hideEvent(self, event) -> None:
        self._mind_poll_timer.stop()
        super().hideEvent(event)

    def _build_ui(self) -> None:
        root = QVBoxLayout(self)
        root.setSpacing(10)

        # Preview header
        preview_row = QHBoxLayout()
        preview_row.setSpacing(12)

        self._preview = SpritePreviewWidget()
        preview_row.addWidget(self._preview, 1)

        preview_side = QVBoxLayout()
        self._preview_title = QLabel()
        self._preview_title.setStyleSheet("font-weight: 600; font-size: 14px;")
        self._preview_dims = QLabel()
        self._preview_pose = QLabel()
        self._cycle_pose_btn = QPushButton("Next pose")
        self._cycle_pose_btn.clicked.connect(self._on_next_pose)

        preview_side.addWidget(self._preview_title)
        preview_side.addWidget(self._preview_dims)
        preview_side.addWidget(self._preview_pose)
        preview_side.addStretch(1)
        preview_side.addWidget(self._cycle_pose_btn)
        preview_row.addLayout(preview_side)

        root.addLayout(preview_row)

        # Tabs
        tabs = QTabWidget()
        tabs.addTab(self._build_appearance_tab(), "Appearance")
        tabs.addTab(self._build_translucency_tab(), "Translucency")
        tabs.addTab(self._build_behavior_tab(), "Behavior")
        tabs.addTab(self._build_mind_tab(), "Mind")
        tabs.addTab(self._build_fullscreen_tab(), "Window && fullscreen")
        root.addWidget(tabs)

        # Status + actions
        self._status_label = QLabel()
        self._status_label.setStyleSheet("color: palette(placeholderText);")
        root.addWidget(self._status_label)

        btn_row = QHBoxLayout()
        reset_btn = QPushButton("Reset defaults")
        reset_btn.clicked.connect(self._on_reset_defaults)

        apply_btn = QPushButton("Apply")
        apply_btn.clicked.connect(self._on_apply)

        ok_btn = QPushButton("OK")
        ok_btn.setDefault(True)
        ok_btn.clicked.connect(self._on_ok)

        close_btn = QPushButton("Close")
        close_btn.clicked.connect(self.close)

        btn_row.addWidget(reset_btn)
        btn_row.addStretch(1)
        btn_row.addWidget(apply_btn)
        btn_row.addWidget(ok_btn)
        btn_row.addWidget(close_btn)
        root.addLayout(btn_row)

    def _build_appearance_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)

        form = QFormLayout()
        form.setSpacing(8)

        # Character picker with live sprite icons
        self._char_combo = QComboBox()
        for meta in CHARACTERS:
            icon_pix = render_sprite_pixmap(
                str(meta["id"]), "mati2", "#000000", "#ffffff", scale=1
            )
            self._char_combo.addItem(QIcon(icon_pix), str(meta["label"]), str(meta["id"]))
        self._char_combo.currentIndexChanged.connect(self._on_character_changed)
        form.addRow("Character:", self._char_combo)

        # Nearest-neighbor scale slider + spinbox
        scale_widget = QWidget()
        scale_layout = QHBoxLayout(scale_widget)
        scale_layout.setContentsMargins(0, 0, 0, 0)
        self._scale_slider = QSlider(Qt.Orientation.Horizontal)
        self._scale_slider.setRange(1, 8)
        self._scale_slider.setTickPosition(QSlider.TickPosition.TicksBelow)
        self._scale_slider.setTickInterval(1)
        self._scale_spin = QSpinBox()
        self._scale_spin.setRange(1, 16)
        self._scale_spin.setSuffix("×")
        self._scale_slider.valueChanged.connect(self._scale_spin.setValue)
        self._scale_spin.valueChanged.connect(self._on_scale_spin_changed)
        scale_layout.addWidget(self._scale_slider, 1)
        scale_layout.addWidget(self._scale_spin)
        form.addRow("Pixel scale:", scale_widget)

        # Colors
        self._fg_picker = ColorPickerRow("#000000")
        self._bg_picker = ColorPickerRow("#ffffff")
        self._fg_picker.color_changed.connect(self._sync_preview)
        self._bg_picker.color_changed.connect(self._sync_preview)

        swap_btn = QPushButton("Swap colors")
        swap_btn.clicked.connect(self._on_swap_colors)

        form.addRow("Foreground:", self._fg_picker)
        form.addRow("Background:", self._bg_picker)
        form.addRow("", swap_btn)

        # Quick presets
        presets_box = QWidget()
        presets_grid = QGridLayout(presets_box)
        presets_grid.setContentsMargins(0, 0, 0, 0)
        presets_grid.setSpacing(6)
        for idx, (label, fg, bg) in enumerate(COLOR_PRESETS):
            btn = QPushButton(label)
            btn.setToolTip(f"Foreground {fg}, background {bg}")
            btn.clicked.connect(lambda _checked=False, f=fg, b=bg: self._apply_preset(f, b))
            presets_grid.addWidget(btn, idx // 3, idx % 3)
        form.addRow("Color presets:", presets_box)

        self._transparent_check = QCheckBox("Transparent silhouette (XShape mask)")
        self._transparent_check.toggled.connect(self._sync_preview)
        self._reverse_check = QCheckBox("Reverse foreground and background (-rv)")
        self._reverse_check.toggled.connect(self._sync_preview)

        form.addRow("", self._transparent_check)
        form.addRow("", self._reverse_check)

        layout.addLayout(form)
        layout.addStretch(1)
        return page

    def _build_translucency_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setSpacing(10)

        self._translucent_check = QCheckBox("Enable translucency (partially see-through)")
        self._translucent_check.toggled.connect(self._on_translucency_ui_changed)
        layout.addWidget(self._translucent_check)

        base_group = QGroupBox("Baseline")
        base_form = QFormLayout(base_group)
        base_row = QWidget()
        base_layout = QHBoxLayout(base_row)
        base_layout.setContentsMargins(0, 0, 0, 0)
        self._base_trans_slider = QSlider(Qt.Orientation.Horizontal)
        self._base_trans_slider.setRange(0, 100)
        self._base_trans_spin = QSpinBox()
        self._base_trans_spin.setRange(0, 100)
        self._base_trans_spin.setSuffix("%")
        self._base_trans_slider.valueChanged.connect(self._base_trans_spin.setValue)
        self._base_trans_spin.valueChanged.connect(self._on_base_trans_changed)
        base_layout.addWidget(self._base_trans_slider, 1)
        base_layout.addWidget(self._base_trans_spin)
        base_form.addRow("Baseline translucency:", base_row)
        layout.addWidget(base_group)

        prox_group = QGroupBox("Pointer proximity fading")
        prox_form = QFormLayout(prox_group)
        prox_form.setSpacing(8)

        self._close_trans_check = QCheckBox("Increase translucency when pointer is close")
        self._close_trans_check.toggled.connect(self._on_translucency_ui_changed)
        prox_form.addRow("", self._close_trans_check)

        max_row = QWidget()
        max_layout = QHBoxLayout(max_row)
        max_layout.setContentsMargins(0, 0, 0, 0)
        self._max_trans_slider = QSlider(Qt.Orientation.Horizontal)
        self._max_trans_slider.setRange(0, 100)
        self._max_trans_spin = QSpinBox()
        self._max_trans_spin.setRange(0, 100)
        self._max_trans_spin.setSuffix("%")
        self._max_trans_slider.valueChanged.connect(self._max_trans_spin.setValue)
        self._max_trans_spin.valueChanged.connect(self._on_max_trans_changed)
        max_layout.addWidget(self._max_trans_slider, 1)
        max_layout.addWidget(self._max_trans_spin)
        prox_form.addRow("Maximum translucency:", max_row)

        self._close_range_spin = QSpinBox()
        self._close_range_spin.setRange(0, 2000)
        self._close_range_spin.setSingleStep(10)
        self._close_range_spin.setSuffix(" px")
        self._close_range_spin.setToolTip(
            "Full maximum translucency applies whenever the cursor is within this distance."
        )
        self._close_range_spin.valueChanged.connect(self._on_translucency_ui_changed)
        prox_form.addRow("Close range:", self._close_range_spin)

        self._fade_start_check = QCheckBox("Smooth sigmoid fade from outer range")
        self._fade_start_check.toggled.connect(self._on_translucency_ui_changed)
        prox_form.addRow("", self._fade_start_check)

        self._fade_start_spin = QSpinBox()
        self._fade_start_spin.setRange(0, 5000)
        self._fade_start_spin.setSingleStep(20)
        self._fade_start_spin.setSuffix(" px")
        self._fade_start_spin.setToolTip(
            "Distance where translucency begins smoothly shifting (via sigmoid) toward maximum."
        )
        self._fade_start_spin.valueChanged.connect(self._on_translucency_ui_changed)
        prox_form.addRow("Fade start range:", self._fade_start_spin)

        self._curve_widget = TranslucencyCurveWidget()
        prox_form.addRow("Response curve:", self._curve_widget)

        layout.addWidget(prox_group)
        layout.addStretch(1)
        return page

    def _build_behavior_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        form = QFormLayout()
        form.setSpacing(8)

        # Speed
        speed_row = QWidget()
        speed_layout = QHBoxLayout(speed_row)
        speed_layout.setContentsMargins(0, 0, 0, 0)
        self._auto_speed_check = QCheckBox("Auto (scales with size)")
        self._speed_spin = QSpinBox()
        self._speed_spin.setRange(1, 200)
        self._speed_spin.setSuffix(" px/step")
        self._auto_speed_check.toggled.connect(
            lambda checked: self._speed_spin.setEnabled(not checked)
        )
        speed_layout.addWidget(self._auto_speed_check)
        speed_layout.addWidget(self._speed_spin)
        form.addRow("Speed:", speed_row)

        # Interval
        self._interval_spin = QSpinBox()
        self._interval_spin.setRange(20, 2000)
        self._interval_spin.setSingleStep(5)
        self._interval_spin.setSuffix(" ms")
        self._interval_spin.valueChanged.connect(self._sync_preview)
        form.addRow("Frame interval:", self._interval_spin)

        # Idle distance
        self._idle_spin = QSpinBox()
        self._idle_spin.setRange(1, 200)
        self._idle_spin.setSuffix(" px")
        form.addRow("Wake threshold:", self._idle_spin)

        # Offset from cursor
        offset_row = QWidget()
        offset_layout = QHBoxLayout(offset_row)
        offset_layout.setContentsMargins(0, 0, 0, 0)
        self._offset_x_spin = QSpinBox()
        self._offset_x_spin.setRange(-500, 500)
        self._offset_x_spin.setPrefix("X ")
        self._offset_x_spin.setSuffix(" px")
        self._offset_y_spin = QSpinBox()
        self._offset_y_spin.setRange(-500, 500)
        self._offset_y_spin.setPrefix("Y ")
        self._offset_y_spin.setSuffix(" px")
        offset_layout.addWidget(self._offset_x_spin)
        offset_layout.addWidget(self._offset_y_spin)
        form.addRow("Cursor offset:", offset_row)

        # Follow mode
        self._follow_combo = QComboBox()
        self._follow_combo.addItem("Follow mouse cursor", "cursor")
        self._follow_combo.addItem("Run on top of focused window (-tofocus)", "focus")
        self._follow_combo.addItem("Chase window by title (-toname)", "window_name")
        self._follow_combo.currentIndexChanged.connect(self._update_follow_fields)
        form.addRow("Target mode:", self._follow_combo)

        self._target_name_edit = QLineEdit()
        self._target_name_edit.setPlaceholderText("Exact X11 window title")
        form.addRow("Target window title:", self._target_name_edit)

        layout.addLayout(form)

        # Chasing distances & sleeping behavior
        chase_group = QGroupBox("Chasing distances && sleeping")
        chase_form = QFormLayout(chase_group)
        chase_form.setSpacing(8)

        self._min_dist_spin = QSpinBox()
        self._min_dist_spin.setRange(0, 2000)
        self._min_dist_spin.setSingleStep(10)
        self._min_dist_spin.setSuffix(" px")
        self._min_dist_spin.setSpecialValueText("0 px (touch cursor)")
        self._min_dist_spin.setToolTip(
            "Personal space: stops chasing at this distance, and runs away if the cursor comes closer."
        )
        chase_form.addRow("Minimum distance:", self._min_dist_spin)

        self._max_mode_combo = QComboBox()
        self._max_mode_combo.addItem("Unlimited (always chase)", "off")
        self._max_mode_combo.addItem("Comfort zone (stay between min and max)", "comfort")
        self._max_mode_combo.addItem("Attention radius (only chase within max)", "attention")
        self._max_mode_combo.addItem("Elastic leash (catch up beyond max)", "leash")
        self._max_mode_combo.currentIndexChanged.connect(self._on_max_mode_changed)
        chase_form.addRow("Maximum distance mode:", self._max_mode_combo)

        self._max_dist_spin = QSpinBox()
        self._max_dist_spin.setRange(0, 5000)
        self._max_dist_spin.setSingleStep(20)
        self._max_dist_spin.setSuffix(" px")
        self._max_dist_spin.setSpecialValueText("0 px (disabled)")
        chase_form.addRow("Maximum distance:", self._max_dist_spin)

        self._max_mode_hint = QLabel()
        self._max_mode_hint.setWordWrap(True)
        self._max_mode_hint.setStyleSheet("color: palette(placeholderText); font-size: 11px;")
        chase_form.addRow("", self._max_mode_hint)

        self._persist_sleep_check = QCheckBox(
            "Persistent sleeping (while asleep, only wake when cursor passes over the cat)"
        )
        chase_form.addRow("", self._persist_sleep_check)

        layout.addWidget(chase_group)

        # Periodic autonomous wandering
        wander_group = QGroupBox("Periodic wandering")
        wander_form = QFormLayout(wander_group)
        wander_form.setSpacing(8)

        self._wander_check = QCheckBox(
            "Periodically wake up from sleep and walk around"
        )
        self._wander_check.toggled.connect(self._on_wander_ui_changed)
        wander_form.addRow("", self._wander_check)

        wander_int_row = QWidget()
        wander_int_layout = QHBoxLayout(wander_int_row)
        wander_int_layout.setContentsMargins(0, 0, 0, 0)
        self._wander_min_spin = QSpinBox()
        self._wander_min_spin.setRange(1, 3600)
        self._wander_min_spin.setSingleStep(5)
        self._wander_min_spin.setSuffix(" s")
        self._wander_min_spin.valueChanged.connect(self._on_wander_min_changed)

        self._wander_max_spin = QSpinBox()
        self._wander_max_spin.setRange(1, 3600)
        self._wander_max_spin.setSingleStep(5)
        self._wander_max_spin.setSuffix(" s")
        self._wander_max_spin.valueChanged.connect(self._on_wander_max_changed)

        wander_int_layout.addWidget(QLabel("Between"))
        wander_int_layout.addWidget(self._wander_min_spin)
        wander_int_layout.addWidget(QLabel("and"))
        wander_int_layout.addWidget(self._wander_max_spin)
        wander_int_layout.addStretch(1)
        wander_form.addRow("Sleep interval:", wander_int_row)

        self._wander_radius_spin = QSpinBox()
        self._wander_radius_spin.setRange(0, 5000)
        self._wander_radius_spin.setSingleStep(25)
        self._wander_radius_spin.setSuffix(" px")
        self._wander_radius_spin.setSpecialValueText("0 px (anywhere on screen)")
        self._wander_radius_spin.setToolTip(
            "Maximum distance from the cat's current spot for a stroll (0 = whole screen)."
        )
        wander_form.addRow("Max stroll distance:", self._wander_radius_spin)

        layout.addWidget(wander_group)

        # Zoomies bursts
        zoomies_group = QGroupBox("Zoomies")
        zoomies_form = QFormLayout(zoomies_group)
        zoomies_form.setSpacing(8)

        self._zoomies_check = QCheckBox(
            "Occasionally get the zoomies (vigorous running & pawing, no sleeping)"
        )
        self._zoomies_check.toggled.connect(self._on_zoomies_ui_changed)
        zoomies_form.addRow("", self._zoomies_check)

        z_int_row = QWidget()
        z_int_layout = QHBoxLayout(z_int_row)
        z_int_layout.setContentsMargins(0, 0, 0, 0)
        self._zoomies_min_spin = QSpinBox()
        self._zoomies_min_spin.setRange(1, 1440)
        self._zoomies_min_spin.setSingleStep(5)
        self._zoomies_min_spin.setSuffix(" min")
        self._zoomies_min_spin.valueChanged.connect(self._on_zoomies_min_changed)

        self._zoomies_max_spin = QSpinBox()
        self._zoomies_max_spin.setRange(1, 1440)
        self._zoomies_max_spin.setSingleStep(5)
        self._zoomies_max_spin.setSuffix(" min")
        self._zoomies_max_spin.valueChanged.connect(self._on_zoomies_max_changed)

        z_int_layout.addWidget(QLabel("Every"))
        z_int_layout.addWidget(self._zoomies_min_spin)
        z_int_layout.addWidget(QLabel("to"))
        z_int_layout.addWidget(self._zoomies_max_spin)
        z_int_layout.addStretch(1)
        zoomies_form.addRow("Frequency:", z_int_row)

        z_dur_row = QWidget()
        z_dur_layout = QHBoxLayout(z_dur_row)
        z_dur_layout.setContentsMargins(0, 0, 0, 0)
        self._zoomies_dur_spin = QSpinBox()
        self._zoomies_dur_spin.setRange(3, 300)
        self._zoomies_dur_spin.setSingleStep(5)
        self._zoomies_dur_spin.setSuffix(" s")

        trigger_z_btn = QPushButton("Trigger zoomies now")
        trigger_z_btn.clicked.connect(self._on_trigger_zoomies_now)

        z_dur_layout.addWidget(self._zoomies_dur_spin)
        z_dur_layout.addStretch(1)
        z_dur_layout.addWidget(trigger_z_btn)
        zoomies_form.addRow("Duration:", z_dur_row)

        layout.addWidget(zoomies_group)

        # Interactive physics toys
        toys_group = QGroupBox("Toys")
        toys_form = QFormLayout(toys_group)
        toys_form.setSpacing(8)

        self._toys_check = QCheckBox(
            "Occasionally find interactive toys (bouncing ball, yarn, toy mouse)"
        )
        self._toys_check.toggled.connect(self._on_toys_ui_changed)
        toys_form.addRow("", self._toys_check)

        t_int_row = QWidget()
        t_int_layout = QHBoxLayout(t_int_row)
        t_int_layout.setContentsMargins(0, 0, 0, 0)
        self._toys_min_spin = QSpinBox()
        self._toys_min_spin.setRange(1, 1440)
        self._toys_min_spin.setSingleStep(1)
        self._toys_min_spin.setSuffix(" min")
        self._toys_min_spin.valueChanged.connect(self._on_toys_min_changed)

        self._toys_max_spin = QSpinBox()
        self._toys_max_spin.setRange(1, 1440)
        self._toys_max_spin.setSingleStep(2)
        self._toys_max_spin.setSuffix(" min")
        self._toys_max_spin.valueChanged.connect(self._on_toys_max_changed)

        t_int_layout.addWidget(QLabel("Every"))
        t_int_layout.addWidget(self._toys_min_spin)
        t_int_layout.addWidget(QLabel("to"))
        t_int_layout.addWidget(self._toys_max_spin)
        t_int_layout.addStretch(1)
        toys_form.addRow("Find interval:", t_int_row)

        t_dur_row = QWidget()
        t_dur_layout = QHBoxLayout(t_dur_row)
        t_dur_layout.setContentsMargins(0, 0, 0, 0)
        self._toys_dur_spin = QSpinBox()
        self._toys_dur_spin.setRange(10, 3600)
        self._toys_dur_spin.setSingleStep(15)
        self._toys_dur_spin.setSuffix(" s")

        toss_toy_btn = QPushButton("Toss a toy")
        toss_toy_btn.clicked.connect(self._on_toss_toy_now)
        clear_toy_btn = QPushButton("Clear")
        clear_toy_btn.clicked.connect(self._controller.clear_toy)

        t_dur_layout.addWidget(self._toys_dur_spin)
        t_dur_layout.addStretch(1)
        t_dur_layout.addWidget(toss_toy_btn)
        t_dur_layout.addWidget(clear_toy_btn)
        toys_form.addRow("Linger time:", t_dur_row)

        toys_hint = QLabel(
            "Flick toys with your cursor to launch them across the screen; the cat bats and chases them depending on its mood."
        )
        toys_hint.setWordWrap(True)
        toys_hint.setStyleSheet("color: palette(placeholderText); font-size: 11px;")
        toys_form.addRow("", toys_hint)

        layout.addWidget(toys_group)
        layout.addStretch(1)

        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        scroll.setWidget(page)
        return scroll

    def _build_mind_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setSpacing(10)

        self._mind_enabled_check = QCheckBox(
            "Enable affective cat mind (emergent curiosity, playfulness, nervousness, attention & zoomies)"
        )
        self._mind_enabled_check.toggled.connect(self._on_mind_ui_changed)
        layout.addWidget(self._mind_enabled_check)

        # Personality traits + presets
        trait_group = QGroupBox("Personality")
        trait_form = QFormLayout(trait_group)
        trait_form.setSpacing(8)

        presets_box = QWidget()
        presets_grid = QGridLayout(presets_box)
        presets_grid.setContentsMargins(0, 0, 0, 0)
        presets_grid.setSpacing(6)
        self._mind_preset_btns: List[QPushButton] = []
        for idx, (label, play, bold, social, energy, tip) in enumerate(MIND_PRESETS):
            btn = QPushButton(label)
            btn.setToolTip(
                f"{tip}\nPlayfulness {play}%, Boldness {bold}%, Sociability {social}%, Activity {energy}%"
            )
            btn.clicked.connect(
                lambda _c=False, p=play, b=bold, s=social, e=energy: self._apply_mind_preset(
                    p, b, s, e
                )
            )
            presets_grid.addWidget(btn, idx // 3, idx % 3)
            self._mind_preset_btns.append(btn)
        trait_form.addRow("Presets:", presets_box)

        self._mind_trait_sliders: Dict[str, QSlider] = {}
        self._mind_trait_spins: Dict[str, QSpinBox] = {}
        trait_rows = [
            (
                "play",
                "Playfulness:",
                "Boosts cursor-wiggle chasing, playful darting, and hydraulic zoomies buildup.",
            ),
            (
                "bold",
                "Boldness:",
                "Resists startling from fast cursor lunges and calms down faster when nervous.",
            ),
            (
                "social",
                "Sociability:",
                "Builds desire for attention/interaction and warms up trust faster.",
            ),
            (
                "energy",
                "Activity level:",
                "How energetic the cat is: higher values slow energy drain while awake, speed up nap recovery, and spend more time awake vs sleeping.",
            ),
        ]
        for key, label, tip in trait_rows:
            row = QWidget()
            rl = QHBoxLayout(row)
            rl.setContentsMargins(0, 0, 0, 0)
            slider = QSlider(Qt.Orientation.Horizontal)
            slider.setRange(0, 100)
            slider.setToolTip(tip)
            spin = QSpinBox()
            spin.setRange(0, 100)
            spin.setSuffix("%")
            spin.setToolTip(tip)
            slider.valueChanged.connect(spin.setValue)
            spin.valueChanged.connect(
                lambda val, k=key: self._on_mind_trait_spin_changed(k, val)
            )
            rl.addWidget(slider, 1)
            rl.addWidget(spin)
            trait_form.addRow(label, row)
            self._mind_trait_sliders[key] = slider
            self._mind_trait_spins[key] = spin

        layout.addWidget(trait_group)

        # Live telemetry inspector
        live_group = QGroupBox("Live mind state")
        live_layout = QVBoxLayout(live_group)
        live_layout.setSpacing(6)

        mood_row = QHBoxLayout()
        self._mind_mood_label = QLabel("Mood: —")
        self._mind_mood_label.setStyleSheet("font-weight: 600; font-size: 13px;")
        self._mind_thought_label = QLabel("Waiting for telemetry…")
        self._mind_thought_label.setStyleSheet("color: palette(placeholderText); font-style: italic;")
        self._mind_thought_label.setWordWrap(True)
        mood_row.addWidget(self._mind_mood_label)
        mood_row.addSpacing(10)
        mood_row.addWidget(self._mind_thought_label, 1)
        live_layout.addLayout(mood_row)

        bars_form = QFormLayout()
        bars_form.setSpacing(4)
        self._mind_drive_bars: Dict[str, QProgressBar] = {}
        for key, label in MIND_DRIVE_SPECS:
            bar = QProgressBar()
            bar.setRange(0, 100)
            bar.setValue(0)
            bar.setTextVisible(True)
            bar.setFormat("%p%")
            bar.setFixedHeight(16)
            bars_form.addRow(f"{label}:", bar)
            self._mind_drive_bars[key] = bar
        live_layout.addLayout(bars_form)

        stim_row = QHBoxLayout()
        stim_row.setSpacing(6)
        self._mind_stim_btns: List[QPushButton] = []
        for label, stim, tip in (
            ("Pet", "pet", "Gentle reassurance: calms nervousness, builds trust, feels content."),
            ("Dangle toy", "play", "Sparks excitement and playful darting."),
            ("Startle", "startle", "Sudden spook: spikes nervousness and cautious recoil."),
            ("Zoomies!", "zoomies", "Unleashes an energetic zoomies burst immediately."),
        ):
            btn = QPushButton(label)
            btn.setToolTip(tip)
            btn.clicked.connect(lambda _c=False, s=stim: self._on_mind_stimulus(s))
            stim_row.addWidget(btn)
            self._mind_stim_btns.append(btn)
        toss_btn = QPushButton("Toss toy")
        toss_btn.setToolTip("Toss a bouncy ball, yarn ball, or toy mouse onto the screen.")
        toss_btn.clicked.connect(self._on_toss_toy_now)
        stim_row.addWidget(toss_btn)
        live_layout.addLayout(stim_row)

        layout.addWidget(live_group)
        layout.addStretch(1)

        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        scroll.setWidget(page)
        return scroll

    def _build_fullscreen_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setSpacing(10)

        fs_group = QGroupBox("Fullscreen auto-hide")
        fs_layout = QVBoxLayout(fs_group)

        self._hide_fs_check = QCheckBox("Automatically hide when a fullscreen application is present")
        fs_layout.addWidget(self._hide_fs_check)

        self._scope_same_radio = QRadioButton(
            "Only hide when fullscreen is on the same monitor as the cat"
        )
        self._scope_any_radio = QRadioButton(
            "Hide whenever any monitor has a fullscreen application"
        )
        self._scope_group = QButtonGroup(self)
        self._scope_group.addButton(self._scope_same_radio)
        self._scope_group.addButton(self._scope_any_radio)

        scope_indent = QVBoxLayout()
        scope_indent.setContentsMargins(20, 4, 0, 0)
        scope_indent.addWidget(self._scope_same_radio)
        scope_indent.addWidget(self._scope_any_radio)
        fs_layout.addLayout(scope_indent)

        self._hide_fs_check.toggled.connect(self._scope_same_radio.setEnabled)
        self._hide_fs_check.toggled.connect(self._scope_any_radio.setEnabled)

        layout.addWidget(fs_group)

        win_group = QGroupBox("Pointer && window behavior")
        win_layout = QVBoxLayout(win_group)

        self._clickthrough_check = QCheckBox("Click-through (let mouse clicks pass through the cat)")
        self._nocursor_check = QCheckBox("Keep normal desktop cursor (do not set mouse/bone cursor)")
        win_layout.addWidget(self._clickthrough_check)
        win_layout.addWidget(self._nocursor_check)

        layout.addWidget(win_group)
        layout.addStretch(1)
        return page

    def _on_scale_spin_changed(self, value: int) -> None:
        if 1 <= value <= 8 and self._scale_slider.value() != value:
            self._scale_slider.blockSignals(True)
            self._scale_slider.setValue(value)
            self._scale_slider.blockSignals(False)
        self._sync_preview()

    def _on_character_changed(self) -> None:
        char_id = self._char_combo.currentData()
        meta = CHARACTER_BY_ID.get(str(char_id), CHARACTERS[0])
        if self._auto_speed_check.isChecked():
            self._speed_spin.setValue(int(meta["default_speed"]))
        self._sync_preview()

    def _on_swap_colors(self) -> None:
        fg = self._fg_picker.color()
        bg = self._bg_picker.color()
        self._fg_picker.set_color(bg)
        self._bg_picker.set_color(fg)
        self._sync_preview()

    def _apply_preset(self, fg: str, bg: str) -> None:
        self._fg_picker.set_color(fg)
        self._bg_picker.set_color(bg)
        self._sync_preview()

    def _on_next_pose(self) -> None:
        self._preview.next_pose()
        self._preview_pose.setText(f"Pose: {self._preview.current_pose_label()}")

    def _update_follow_fields(self) -> None:
        is_named = self._follow_combo.currentData() == "window_name"
        self._target_name_edit.setEnabled(is_named)

    def _on_base_trans_changed(self, value: int) -> None:
        if self._base_trans_slider.value() != value:
            self._base_trans_slider.blockSignals(True)
            self._base_trans_slider.setValue(value)
            self._base_trans_slider.blockSignals(False)
        self._on_translucency_ui_changed()

    def _on_max_trans_changed(self, value: int) -> None:
        if self._max_trans_slider.value() != value:
            self._max_trans_slider.blockSignals(True)
            self._max_trans_slider.setValue(value)
            self._max_trans_slider.blockSignals(False)
        self._on_translucency_ui_changed()

    def _on_translucency_ui_changed(self) -> None:
        en = self._translucent_check.isChecked()
        close_en = en and self._close_trans_check.isChecked()
        fade_en = close_en and self._fade_start_check.isChecked()

        self._base_trans_slider.setEnabled(en)
        self._base_trans_spin.setEnabled(en)
        self._close_trans_check.setEnabled(en)
        self._max_trans_slider.setEnabled(close_en)
        self._max_trans_spin.setEnabled(close_en)
        self._close_range_spin.setEnabled(close_en)
        self._fade_start_check.setEnabled(close_en)
        self._fade_start_spin.setEnabled(fade_en)

        self._sync_preview()

    def _on_max_mode_changed(self) -> None:
        mode = str(self._max_mode_combo.currentData())
        enabled = mode != "off"
        self._max_dist_spin.setEnabled(enabled)
        if enabled and self._max_dist_spin.value() == 0:
            self._max_dist_spin.setValue(max(250, self._min_dist_spin.value() + 150))
        hints = {
            "off": "Cat chases anywhere on screen down to min distance, and runs away if you get closer than min.",
            "comfort": "Cat stays relaxed between min and max distance, runs away if closer than min, and chases if farther than max.",
            "attention": "Cat chases within max distance, runs away if closer than min, and ignores cursor beyond max.",
            "leash": "Cat speeds up whenever the cursor gets farther than max distance, and runs away if closer than min.",
        }
        self._max_mode_hint.setText(hints.get(mode, ""))

    def _on_wander_ui_changed(self) -> None:
        en = self._wander_check.isChecked()
        self._wander_min_spin.setEnabled(en)
        self._wander_max_spin.setEnabled(en)
        self._wander_radius_spin.setEnabled(en)

    def _on_wander_min_changed(self, value: int) -> None:
        if self._wander_max_spin.value() < value:
            self._wander_max_spin.setValue(value)

    def _on_wander_max_changed(self, value: int) -> None:
        if self._wander_min_spin.value() > value:
            self._wander_min_spin.setValue(value)

    def _on_zoomies_ui_changed(self) -> None:
        en = self._zoomies_check.isChecked()
        self._zoomies_min_spin.setEnabled(en)
        self._zoomies_max_spin.setEnabled(en)
        self._zoomies_dur_spin.setEnabled(en)

    def _on_zoomies_min_changed(self, value: int) -> None:
        if self._zoomies_max_spin.value() < value:
            self._zoomies_max_spin.setValue(value)

    def _on_zoomies_max_changed(self, value: int) -> None:
        if self._zoomies_min_spin.value() > value:
            self._zoomies_min_spin.setValue(value)

    def _on_trigger_zoomies_now(self) -> None:
        self._controller.apply_config(self.collect_config())
        self._controller.trigger_zoomies()

    def _on_toys_ui_changed(self) -> None:
        en = self._toys_check.isChecked()
        self._toys_min_spin.setEnabled(en)
        self._toys_max_spin.setEnabled(en)
        self._toys_dur_spin.setEnabled(en)

    def _on_toys_min_changed(self, value: int) -> None:
        if self._toys_max_spin.value() < value:
            self._toys_max_spin.setValue(value)

    def _on_toys_max_changed(self, value: int) -> None:
        if self._toys_min_spin.value() > value:
            self._toys_min_spin.setValue(value)

    def _on_toss_toy_now(self) -> None:
        self._controller.spawn_toy("")
        QTimer.singleShot(80, self._refresh_mind_telemetry)

    def _on_mind_ui_changed(self) -> None:
        en = self._mind_enabled_check.isChecked()
        for btn in self._mind_preset_btns:
            btn.setEnabled(en)
        for key in ("play", "bold", "social", "energy"):
            self._mind_trait_sliders[key].setEnabled(en)
            self._mind_trait_spins[key].setEnabled(en)

    def _on_mind_trait_spin_changed(self, key: str, value: int) -> None:
        slider = self._mind_trait_sliders[key]
        if slider.value() != value:
            slider.blockSignals(True)
            slider.setValue(value)
            slider.blockSignals(False)

    def _apply_mind_preset(self, play: int, bold: int, social: int, energy: int = 55) -> None:
        self._mind_trait_spins["play"].setValue(play)
        self._mind_trait_spins["bold"].setValue(bold)
        self._mind_trait_spins["social"].setValue(social)
        self._mind_trait_spins["energy"].setValue(energy)

    def _on_mind_stimulus(self, stimulus: str) -> None:
        self._controller.send_mind_stimulus(stimulus)
        QTimer.singleShot(80, self._refresh_mind_telemetry)

    def _refresh_mind_telemetry(self) -> None:
        data = self._controller.query_mind_status()
        if not data:
            self._mind_mood_label.setText("Mood: unavailable")
            self._mind_thought_label.setText("Oneko is stopped or unreachable.")
            for bar in self._mind_drive_bars.values():
                bar.setValue(0)
            return
        mood_key = str(data.get("mood", "classic"))
        mood_label = MIND_MOOD_LABELS.get(mood_key, mood_key.capitalize())
        self._mind_mood_label.setText(f"Mood: {mood_label}")
        thought = str(data.get("thought", "")) or "—"
        self._mind_thought_label.setText(thought)
        for key, bar in self._mind_drive_bars.items():
            val = int(round(float(data.get(key, 0.0)) * 100.0))
            bar.setValue(max(0, min(100, val)))

    def load_from_config(self, cfg: Dict[str, Any]) -> None:
        idx = self._char_combo.findData(cfg["character"])
        self._char_combo.setCurrentIndex(max(0, idx))
        self._scale_spin.setValue(int(cfg["scale"]))
        self._scale_slider.setValue(min(8, max(1, int(cfg["scale"]))))
        self._fg_picker.set_color(str(cfg["fg"]))
        self._bg_picker.set_color(str(cfg["bg"]))
        self._transparent_check.setChecked(bool(cfg["transparent_shape"]))
        self._reverse_check.setChecked(bool(cfg["reverse_video"]))

        self._auto_speed_check.setChecked(bool(cfg["auto_speed"]))
        self._speed_spin.setValue(int(cfg["speed"]))
        self._speed_spin.setEnabled(not bool(cfg["auto_speed"]))
        self._interval_spin.setValue(int(cfg["interval_ms"]))
        self._idle_spin.setValue(int(cfg["idle"]))
        self._min_dist_spin.setValue(int(cfg["min_distance"]))
        midx = self._max_mode_combo.findData(cfg["max_distance_mode"])
        self._max_mode_combo.blockSignals(True)
        self._max_mode_combo.setCurrentIndex(max(0, midx))
        self._max_mode_combo.blockSignals(False)
        self._max_dist_spin.setValue(int(cfg["max_distance"]))
        self._on_max_mode_changed()
        self._persist_sleep_check.setChecked(bool(cfg["persistent_sleep"]))
        self._wander_check.setChecked(bool(cfg["wander_enabled"]))
        self._wander_min_spin.blockSignals(True)
        self._wander_max_spin.blockSignals(True)
        self._wander_min_spin.setValue(int(cfg["wander_min_sec"]))
        self._wander_max_spin.setValue(int(cfg["wander_max_sec"]))
        self._wander_min_spin.blockSignals(False)
        self._wander_max_spin.blockSignals(False)
        self._wander_radius_spin.setValue(int(cfg["wander_radius"]))
        self._on_wander_ui_changed()
        self._zoomies_check.setChecked(bool(cfg["zoomies_enabled"]))
        self._zoomies_min_spin.blockSignals(True)
        self._zoomies_max_spin.blockSignals(True)
        self._zoomies_min_spin.setValue(int(cfg["zoomies_min_min"]))
        self._zoomies_max_spin.setValue(int(cfg["zoomies_max_min"]))
        self._zoomies_min_spin.blockSignals(False)
        self._zoomies_max_spin.blockSignals(False)
        self._zoomies_dur_spin.setValue(int(cfg["zoomies_duration_sec"]))
        self._on_zoomies_ui_changed()
        self._mind_enabled_check.setChecked(bool(cfg["mind_enabled"]))
        self._mind_trait_spins["play"].setValue(int(cfg["mind_playfulness"]))
        self._mind_trait_sliders["play"].setValue(int(cfg["mind_playfulness"]))
        self._mind_trait_spins["bold"].setValue(int(cfg["mind_boldness"]))
        self._mind_trait_sliders["bold"].setValue(int(cfg["mind_boldness"]))
        self._mind_trait_spins["social"].setValue(int(cfg["mind_sociability"]))
        self._mind_trait_sliders["social"].setValue(int(cfg["mind_sociability"]))
        self._mind_trait_spins["energy"].setValue(int(cfg["mind_energy"]))
        self._mind_trait_sliders["energy"].setValue(int(cfg["mind_energy"]))
        self._on_mind_ui_changed()
        self._toys_check.setChecked(bool(cfg["toys_enabled"]))
        self._toys_min_spin.blockSignals(True)
        self._toys_max_spin.blockSignals(True)
        self._toys_min_spin.setValue(int(cfg["toys_min_min"]))
        self._toys_max_spin.setValue(int(cfg["toys_max_min"]))
        self._toys_min_spin.blockSignals(False)
        self._toys_max_spin.blockSignals(False)
        self._toys_dur_spin.setValue(int(cfg["toys_duration_sec"]))
        self._on_toys_ui_changed()
        self._offset_x_spin.setValue(int(cfg["offset_x"]))
        self._offset_y_spin.setValue(int(cfg["offset_y"]))

        fidx = self._follow_combo.findData(cfg["follow_mode"])
        self._follow_combo.setCurrentIndex(max(0, fidx))
        self._target_name_edit.setText(str(cfg["target_window_name"]))
        self._update_follow_fields()

        self._hide_fs_check.setChecked(bool(cfg["hide_on_fullscreen"]))
        if cfg["fullscreen_scope"] == "any_monitor":
            self._scope_any_radio.setChecked(True)
        else:
            self._scope_same_radio.setChecked(True)
        self._scope_same_radio.setEnabled(bool(cfg["hide_on_fullscreen"]))
        self._scope_any_radio.setEnabled(bool(cfg["hide_on_fullscreen"]))

        self._clickthrough_check.setChecked(bool(cfg["clickthrough"]))
        self._nocursor_check.setChecked(bool(cfg["nocursor"]))

        self._translucent_check.setChecked(bool(cfg["translucency_enabled"]))
        self._base_trans_spin.setValue(int(cfg["base_translucency"]))
        self._base_trans_slider.setValue(int(cfg["base_translucency"]))
        self._close_trans_check.setChecked(bool(cfg["close_translucency_enabled"]))
        self._max_trans_spin.setValue(int(cfg["max_translucency"]))
        self._max_trans_slider.setValue(int(cfg["max_translucency"]))
        self._close_range_spin.setValue(int(cfg["close_range"]))
        self._fade_start_check.setChecked(bool(cfg["fade_start_enabled"]))
        self._fade_start_spin.setValue(int(cfg["fade_start_range"]))
        self._on_translucency_ui_changed()
        self._sync_preview()

    def collect_config(self) -> Dict[str, Any]:
        return sanitize_config(
            {
                "character": self._char_combo.currentData(),
                "scale": self._scale_spin.value(),
                "fg": self._fg_picker.color(),
                "bg": self._bg_picker.color(),
                "transparent_shape": self._transparent_check.isChecked(),
                "reverse_video": self._reverse_check.isChecked(),
                "auto_speed": self._auto_speed_check.isChecked(),
                "speed": self._speed_spin.value(),
                "interval_ms": self._interval_spin.value(),
                "idle": self._idle_spin.value(),
                "min_distance": self._min_dist_spin.value(),
                "max_distance": self._max_dist_spin.value(),
                "max_distance_mode": self._max_mode_combo.currentData(),
                "persistent_sleep": self._persist_sleep_check.isChecked(),
                "wander_enabled": self._wander_check.isChecked(),
                "wander_min_sec": self._wander_min_spin.value(),
                "wander_max_sec": self._wander_max_spin.value(),
                "wander_radius": self._wander_radius_spin.value(),
                "zoomies_enabled": self._zoomies_check.isChecked(),
                "zoomies_min_min": self._zoomies_min_spin.value(),
                "zoomies_max_min": self._zoomies_max_spin.value(),
                "zoomies_duration_sec": self._zoomies_dur_spin.value(),
                "mind_enabled": self._mind_enabled_check.isChecked(),
                "mind_playfulness": self._mind_trait_spins["play"].value(),
                "mind_boldness": self._mind_trait_spins["bold"].value(),
                "mind_sociability": self._mind_trait_spins["social"].value(),
                "mind_energy": self._mind_trait_spins["energy"].value(),
                "toys_enabled": self._toys_check.isChecked(),
                "toys_min_min": self._toys_min_spin.value(),
                "toys_max_min": self._toys_max_spin.value(),
                "toys_duration_sec": self._toys_dur_spin.value(),
                "offset_x": self._offset_x_spin.value(),
                "offset_y": self._offset_y_spin.value(),
                "follow_mode": self._follow_combo.currentData(),
                "target_window_name": self._target_name_edit.text().strip(),
                "hide_on_fullscreen": self._hide_fs_check.isChecked(),
                "fullscreen_scope": (
                    "any_monitor" if self._scope_any_radio.isChecked() else "same_monitor"
                ),
                "clickthrough": self._clickthrough_check.isChecked(),
                "nocursor": self._nocursor_check.isChecked(),
                "translucency_enabled": self._translucent_check.isChecked(),
                "base_translucency": self._base_trans_spin.value(),
                "close_translucency_enabled": self._close_trans_check.isChecked(),
                "max_translucency": self._max_trans_spin.value(),
                "close_range": self._close_range_spin.value(),
                "fade_start_enabled": self._fade_start_check.isChecked(),
                "fade_start_range": self._fade_start_spin.value(),
            }
        )

    def _sync_preview(self) -> None:
        cfg = self.collect_config()
        meta = CHARACTER_BY_ID.get(cfg["character"], CHARACTERS[0])
        px = 32 * cfg["scale"]
        self._preview_title.setText(str(meta["label"]))
        self._preview_dims.setText(f"Sprite size: {px} × {px} px ({cfg['scale']}× nearest-neighbor)")
        self._preview_pose.setText(f"Pose: {self._preview.current_pose_label()}")
        self._preview.set_preview_config(cfg)
        self._curve_widget.set_config(cfg)

    def _refresh_status(self) -> None:
        if os.environ.get("WAYLAND_DISPLAY"):
            backend_note = "Wayland native • KWin bridge active" if self._controller.kwin_active else "Wayland native"
        else:
            backend_note = "X11 • KWin bridge active" if self._controller.kwin_active else "X11 EWMH fallback"
        self._status_label.setText(f"Status: {self._controller.status_summary()}  •  {backend_note}")

    def _on_reset_defaults(self) -> None:
        self.load_from_config(DEFAULT_CONFIG)

    def _on_apply(self) -> None:
        cfg = self.collect_config()
        if cfg["follow_mode"] == "window_name" and not cfg["target_window_name"]:
            QMessageBox.warning(
                self,
                "Target window required",
                "Enter an X11 window title or choose another follow mode.",
            )
            return
        self._controller.apply_config(cfg)

    def _on_ok(self) -> None:
        self._on_apply()
        self.close()


class CustomSnoozeDialog(QDialog):
    """Compact dialog for choosing a custom snooze duration."""

    def __init__(self, parent: Optional[QWidget] = None) -> None:
        super().__init__(parent)
        self.setWindowTitle("Custom snooze duration")
        self.setMinimumWidth(300)

        layout = QVBoxLayout(self)
        layout.setSpacing(10)

        form = QFormLayout()
        row = QWidget()
        row_layout = QHBoxLayout(row)
        row_layout.setContentsMargins(0, 0, 0, 0)

        self._hours_spin = QSpinBox()
        self._hours_spin.setRange(0, 168)
        self._hours_spin.setSuffix(" h")
        self._hours_spin.setValue(0)
        self._hours_spin.valueChanged.connect(self._update_hint)

        self._mins_spin = QSpinBox()
        self._mins_spin.setRange(0, 59)
        self._mins_spin.setSuffix(" min")
        self._mins_spin.setValue(15)
        self._mins_spin.valueChanged.connect(self._update_hint)

        row_layout.addWidget(self._hours_spin)
        row_layout.addWidget(self._mins_spin)
        form.addRow("Snooze for:", row)
        layout.addLayout(form)

        self._hint_label = QLabel()
        self._hint_label.setStyleSheet("color: palette(placeholderText);")
        layout.addWidget(self._hint_label)

        btn_row = QHBoxLayout()
        btn_row.addStretch(1)
        self._ok_btn = QPushButton("Snooze")
        self._ok_btn.setDefault(True)
        self._ok_btn.clicked.connect(self.accept)
        cancel_btn = QPushButton("Cancel")
        cancel_btn.clicked.connect(self.reject)
        btn_row.addWidget(self._ok_btn)
        btn_row.addWidget(cancel_btn)
        layout.addLayout(btn_row)

        self._update_hint()

    def total_minutes(self) -> int:
        return self._hours_spin.value() * 60 + self._mins_spin.value()

    def _update_hint(self) -> None:
        mins = self.total_minutes()
        self._ok_btn.setEnabled(mins > 0)
        if mins <= 0:
            self._hint_label.setText("Choose at least 1 minute.")
        else:
            self._hint_label.setText(format_snooze_until(time.time() + mins * 60))


class OnekoTrayApp(QObject):
    """Owns the system tray icon, context menu, and settings window."""

    def __init__(self, app: QApplication, controller: OnekoController) -> None:
        super().__init__(app)
        self._app = app
        self._controller = controller
        self._dialog: Optional[SettingsDialog] = None
        self._snooze_dialog: Optional[CustomSnoozeDialog] = None

        self._tray = QSystemTrayIcon(self)
        self._menu = QMenu()

        self._show_action = QAction("Enable cat", self._menu)
        self._show_action.setCheckable(True)
        self._show_action.triggered.connect(
            lambda checked: self._controller.set_manual_hidden(not checked)
        )
        self._menu.addAction(self._show_action)

        # Snooze submenu
        self._snooze_menu = self._menu.addMenu("Snooze")
        self._snooze_status_action = QAction("", self._snooze_menu)
        self._snooze_status_action.setEnabled(False)
        self._snooze_menu.addAction(self._snooze_status_action)

        self._cancel_snooze_action = QAction("Cancel snooze (wake now)", self._snooze_menu)
        self._cancel_snooze_action.triggered.connect(self._controller.cancel_snooze)
        self._snooze_menu.addAction(self._cancel_snooze_action)

        self._snooze_active_sep = self._snooze_menu.addSeparator()

        for label, minutes in SNOOZE_PRESETS:
            act = QAction(label, self._snooze_menu)
            act.triggered.connect(
                lambda _checked=False, m=minutes: self._controller.snooze_seconds(m * 60)
            )
            self._snooze_menu.addAction(act)

        self._snooze_menu.addSeparator()

        custom_snooze_action = QAction("Custom…", self._snooze_menu)
        custom_snooze_action.triggered.connect(self._open_custom_snooze)
        self._snooze_menu.addAction(custom_snooze_action)

        self._hide_fs_action = QAction("Hide on fullscreen", self._menu)
        self._hide_fs_action.setCheckable(True)
        self._hide_fs_action.triggered.connect(self._on_toggle_hide_fs)
        self._menu.addAction(self._hide_fs_action)

        self._persist_sleep_action = QAction("Persistent sleeping", self._menu)
        self._persist_sleep_action.setCheckable(True)
        self._persist_sleep_action.triggered.connect(
            lambda checked: self._quick_set("persistent_sleep", bool(checked))
        )
        self._menu.addAction(self._persist_sleep_action)

        self._translucent_action = QAction("Translucent", self._menu)
        self._translucent_action.setCheckable(True)
        self._translucent_action.triggered.connect(
            lambda checked: self._quick_set("translucency_enabled", bool(checked))
        )
        self._menu.addAction(self._translucent_action)

        self._mind_action = QAction("Affective mind", self._menu)
        self._mind_action.setCheckable(True)
        self._mind_action.triggered.connect(
            lambda checked: self._quick_set("mind_enabled", bool(checked))
        )
        self._menu.addAction(self._mind_action)

        interact_menu = self._menu.addMenu("Interact")
        for label, stim in (
            ("Pet", "pet"),
            ("Dangle toy", "play"),
            ("Startle", "startle"),
            ("Trigger zoomies!", "zoomies"),
        ):
            act = QAction(label, interact_menu)
            act.triggered.connect(
                lambda _c=False, s=stim: self._controller.send_mind_stimulus(s)
            )
            interact_menu.addAction(act)

        interact_menu.addSeparator()
        for label, ttype in (
            ("Toss bouncy ball", "ball"),
            ("Toss yarn ball", "yarn"),
            ("Toss toy mouse", "mouse"),
        ):
            act = QAction(label, interact_menu)
            act.triggered.connect(
                lambda _c=False, tt=ttype: self._controller.spawn_toy(tt)
            )
            interact_menu.addAction(act)
        clear_toy_act = QAction("Clear toy", interact_menu)
        clear_toy_act.triggered.connect(self._controller.clear_toy)
        interact_menu.addAction(clear_toy_act)

        self._menu.addSeparator()

        # Quick character submenu
        char_menu = self._menu.addMenu("Character")
        self._char_group = QActionGroup(char_menu)
        self._char_actions: Dict[str, QAction] = {}
        for meta in CHARACTERS:
            cid = str(meta["id"])
            act = QAction(str(meta["label"]), char_menu)
            act.setCheckable(True)
            act.triggered.connect(lambda _c=False, c=cid: self._quick_set("character", c))
            self._char_group.addAction(act)
            char_menu.addAction(act)
            self._char_actions[cid] = act

        # Quick scale submenu
        scale_menu = self._menu.addMenu("Scale")
        self._scale_group = QActionGroup(scale_menu)
        self._scale_actions: Dict[int, QAction] = {}
        for factor in range(1, 9):
            act = QAction(f"{factor}× ({32 * factor} px)", scale_menu)
            act.setCheckable(True)
            act.triggered.connect(lambda _c=False, s=factor: self._quick_set("scale", s))
            self._scale_group.addAction(act)
            scale_menu.addAction(act)
            self._scale_actions[factor] = act

        self._menu.addSeparator()

        settings_action = QAction("Settings…", self._menu)
        settings_action.triggered.connect(self.open_settings)
        self._menu.addAction(settings_action)

        quit_action = QAction("Quit", self._menu)
        quit_action.triggered.connect(self._app.quit)
        self._menu.addAction(quit_action)

        self._tray.setContextMenu(self._menu)
        self._tray.activated.connect(self._on_tray_activated)

        self._controller.state_changed.connect(self._refresh_tray)
        self._controller.request_open_settings.connect(self.open_settings)

        self._refresh_tray()
        self._tray.show()

    def _open_custom_snooze(self) -> None:
        dlg = CustomSnoozeDialog()
        if dlg.exec() == QDialog.DialogCode.Accepted:
            mins = dlg.total_minutes()
            if mins > 0:
                self._controller.snooze_seconds(mins * 60)

    def _quick_set(self, key: str, value: Any) -> None:
        updated = copy.deepcopy(self._controller.config)
        updated[key] = value
        self._controller.apply_config(updated)
        if self._dialog is not None and self._dialog.isVisible():
            self._dialog.load_from_config(self._controller.config)

    def _on_toggle_hide_fs(self, checked: bool) -> None:
        self._quick_set("hide_on_fullscreen", bool(checked))

    def _on_tray_activated(self, reason: QSystemTrayIcon.ActivationReason) -> None:
        if reason == QSystemTrayIcon.ActivationReason.Trigger:
            self._controller.toggle_manual_hidden()
        elif reason == QSystemTrayIcon.ActivationReason.MiddleClick:
            self.open_settings()

    def _refresh_tray(self) -> None:
        cfg = self._controller.config
        snoozed = self._controller.is_snoozed()
        frame = "sleep1" if self._controller.manual_hidden else "mati2"
        pix = render_sprite_pixmap(
            character_id=str(cfg["character"]),
            frame=frame,
            fg_color=str(cfg["fg"]),
            bg_color=str(cfg["bg"]),
            scale=2,
            transparent_shape=True,
            reverse_video=bool(cfg["reverse_video"]),
            dimmed=self._controller.manual_hidden,
        )
        icon = QIcon(pix)
        self._tray.setIcon(icon)
        self._app.setWindowIcon(icon)
        self._tray.setToolTip(f"Oneko — {self._controller.status_summary()}")

        self._show_action.blockSignals(True)
        self._show_action.setChecked(not self._controller.manual_hidden)
        self._show_action.blockSignals(False)

        self._snooze_status_action.setVisible(snoozed)
        self._cancel_snooze_action.setVisible(snoozed)
        self._snooze_active_sep.setVisible(snoozed)
        if snoozed:
            self._snooze_status_action.setText(format_snooze_until(self._controller.snooze_until()))

        self._hide_fs_action.blockSignals(True)
        self._hide_fs_action.setChecked(bool(cfg["hide_on_fullscreen"]))
        self._hide_fs_action.blockSignals(False)

        self._persist_sleep_action.blockSignals(True)
        self._persist_sleep_action.setChecked(bool(cfg["persistent_sleep"]))
        self._persist_sleep_action.blockSignals(False)

        self._translucent_action.blockSignals(True)
        self._translucent_action.setChecked(bool(cfg["translucency_enabled"]))
        self._translucent_action.blockSignals(False)

        self._mind_action.blockSignals(True)
        self._mind_action.setChecked(bool(cfg["mind_enabled"]))
        self._mind_action.blockSignals(False)

        act = self._char_actions.get(str(cfg["character"]))
        if act is not None:
            act.setChecked(True)
        sact = self._scale_actions.get(int(cfg["scale"]))
        if sact is not None:
            sact.setChecked(True)

    @pyqtSlot()
    def open_settings(self) -> None:
        if self._dialog is None:
            self._dialog = SettingsDialog(self._controller)
        else:
            self._dialog.load_from_config(self._controller.config)
        self._dialog.show()
        self._dialog.raise_()
        self._dialog.activateWindow()


def try_open_existing_settings() -> bool:
    bus = QDBusConnection.sessionBus()
    if not bus.isConnected():
        return False
    iface = QDBusInterface(DBUS_SERVICE, DBUS_PATH, DBUS_INTERFACE, bus)
    if not iface.isValid():
        return False
    reply = iface.call("OpenSettings")
    return reply.type() != QDBusMessage.MessageType.ErrorMessage


def main() -> int:
    parser = argparse.ArgumentParser(description="Oneko tray controller and configuration GUI")
    parser.add_argument(
        "--show-settings",
        action="store_true",
        help="Open the configuration window immediately on launch",
    )
    parser.add_argument(
        "--open-settings",
        action="store_true",
        help="Focus the settings window of an already-running Oneko daemon, or launch one",
    )
    args = parser.parse_args()

    app = QApplication(sys.argv)
    app.setApplicationName("Oneko")
    app.setDesktopFileName("oneko-settings")
    app.setQuitOnLastWindowClosed(False)

    if args.open_settings:
        if try_open_existing_settings():
            return 0
        args.show_settings = True

    bus = QDBusConnection.sessionBus()
    if bus.isConnected() and not bus.registerService(DBUS_SERVICE):
        # Another instance already owns the bus name.
        if args.show_settings:
            try_open_existing_settings()
            return 0
        print("oneko-tray: another instance is already running.", file=sys.stderr)
        return 0

    controller = OnekoController()
    dbus_obj = OnekoDBusObject(controller)
    if bus.isConnected():
        bus.registerObject(
            DBUS_PATH,
            DBUS_INTERFACE,
            dbus_obj,
            QDBusConnection.RegisterOption.ExportScriptableSlots
            | QDBusConnection.RegisterOption.ExportNonScriptableSlots,
        )

    tray_app = OnekoTrayApp(app, controller)
    app.aboutToQuit.connect(controller.stop)

    # Let Ctrl-C / SIGTERM cleanly quit the Qt event loop.
    def _handle_sig(_signum, _frame):
        app.quit()

    signal.signal(signal.SIGINT, _handle_sig)
    signal.signal(signal.SIGTERM, _handle_sig)
    sig_pump = QTimer()
    sig_pump.start(250)
    sig_pump.timeout.connect(lambda: None)

    controller.start()
    if args.show_settings:
        QTimer.singleShot(100, tray_app.open_settings)

    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
