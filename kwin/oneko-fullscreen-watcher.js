// KWin 6 bridge script for Oneko:
// 1. Watches fullscreen windows across both native Wayland and XWayland clients
//    and reports active fullscreen output names over session D-Bus.
// 2. Streams throttled global cursor coordinates (workspace.cursorPos) so Oneko
//    tracks the mouse across all native Wayland windows, panels, and desktops.
// 3. Reports the active window frameGeometry so -tofocus works on Wayland too.

var DBUS_SERVICE = "io.github.mgomezch.Oneko";
var DBUS_PATH = "/Oneko";
var DBUS_INTERFACE = "io.github.mgomezch.Oneko";

var lastFsPayload = null;
var lastCursorX = -999999;
var lastCursorY = -999999;
var lastCursorSendMs = 0;
var CURSOR_MIN_INTERVAL_MS = 33;

var lastFocusPayload = "";
var lastFocusSendMs = 0;
var FOCUS_MIN_INTERVAL_MS = 50;

var trackedWindows = [];
var activeWinConn = null;

function connectIfPresent(sig, fn) {
    if (sig && typeof sig.connect === "function") {
        sig.connect(fn);
    }
}

function isWindowOnCurrentDesktop(w) {
    if (!w) {
        return false;
    }
    if (w.onAllDesktops) {
        return true;
    }
    if (!w.desktops || w.desktops.length === 0) {
        return true;
    }
    var current = workspace.currentDesktop;
    if (!current) {
        return true;
    }
    for (var i = 0; i < w.desktops.length; i++) {
        if (w.desktops[i] === current) {
            return true;
        }
    }
    return false;
}

function isWindowOnCurrentActivity(w) {
    if (!w || !w.activities || w.activities.length === 0) {
        return true;
    }
    var current = workspace.currentActivity;
    if (!current) {
        return true;
    }
    for (var i = 0; i < w.activities.length; i++) {
        if (w.activities[i] === current) {
            return true;
        }
    }
    return false;
}

function computeFullscreenOutputs() {
    var wins = workspace.windowList();
    var seen = {};
    var outputs = [];

    for (var i = 0; i < wins.length; i++) {
        var w = wins[i];
        if (!w || w.deleted || w.minimized || !w.fullScreen) {
            continue;
        }
        if (!isWindowOnCurrentDesktop(w) || !isWindowOnCurrentActivity(w)) {
            continue;
        }
        var outName = (w.output && w.output.name) ? String(w.output.name) : "*";
        if (!seen[outName]) {
            seen[outName] = true;
            outputs.push(outName);
        }
    }

    outputs.sort();
    return outputs.join(",");
}

function reportFullscreenState(force) {
    var payload = computeFullscreenOutputs();
    if (!force && payload === lastFsPayload) {
        return;
    }
    lastFsPayload = payload;
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_INTERFACE, "SetFullscreenOutputs", payload);
}

// Leading + trailing throttle for global cursor position
var cursorTimer = new QTimer();
cursorTimer.singleShot = true;
cursorTimer.interval = CURSOR_MIN_INTERVAL_MS;
cursorTimer.timeout.connect(function() {
    flushCursorPos(false);
});

function flushCursorPos(force) {
    var pos = workspace.cursorPos;
    if (!pos) {
        return;
    }
    var x = Math.round(pos.x);
    var y = Math.round(pos.y);
    if (!force && x === lastCursorX && y === lastCursorY) {
        return;
    }
    lastCursorX = x;
    lastCursorY = y;
    lastCursorSendMs = Date.now();
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_INTERFACE, "SetCursorPos", x, y);
}

function onCursorPosChanged() {
    var now = Date.now();
    if (now - lastCursorSendMs >= CURSOR_MIN_INTERVAL_MS) {
        if (cursorTimer.running) {
            cursorTimer.stop();
        }
        flushCursorPos(false);
    } else if (!cursorTimer.running) {
        cursorTimer.interval = Math.max(5, CURSOR_MIN_INTERVAL_MS - (now - lastCursorSendMs));
        cursorTimer.start();
    }
}

// Active window geometry reporting for -tofocus on Wayland
var focusTimer = new QTimer();
focusTimer.singleShot = true;
focusTimer.interval = FOCUS_MIN_INTERVAL_MS;
focusTimer.timeout.connect(function() {
    flushActiveWindow(false);
});

function flushActiveWindow(force) {
    var w = workspace.activeWindow;
    var x = 0, y = 0, width = 0, height = 0;
    if (w && !w.deleted && !w.minimized && w.frameGeometry) {
        x = Math.round(w.frameGeometry.x);
        y = Math.round(w.frameGeometry.y);
        width = Math.round(w.frameGeometry.width);
        height = Math.round(w.frameGeometry.height);
    }
    var payload = x + "," + y + "," + width + "," + height;
    if (!force && payload === lastFocusPayload) {
        return;
    }
    lastFocusPayload = payload;
    lastFocusSendMs = Date.now();
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_INTERFACE, "SetActiveWindow", x, y, width, height);
}

function scheduleActiveWindowReport() {
    var now = Date.now();
    if (now - lastFocusSendMs >= FOCUS_MIN_INTERVAL_MS) {
        if (focusTimer.running) {
            focusTimer.stop();
        }
        flushActiveWindow(false);
    } else if (!focusTimer.running) {
        focusTimer.start();
    }
}

function trackWindow(w) {
    if (!w) {
        return;
    }
    for (var i = 0; i < trackedWindows.length; i++) {
        if (trackedWindows[i] === w) {
            return;
        }
    }
    trackedWindows.push(w);

    var onFsChange = function() {
        reportFullscreenState(false);
    };
    connectIfPresent(w.fullScreenChanged, onFsChange);
    connectIfPresent(w.minimizedChanged, onFsChange);
    connectIfPresent(w.outputChanged, onFsChange);
    connectIfPresent(w.desktopsChanged, onFsChange);
    connectIfPresent(w.activitiesChanged, onFsChange);
    connectIfPresent(w.frameGeometryChanged, function() {
        if (workspace.activeWindow === w) {
            scheduleActiveWindowReport();
        }
    });
    connectIfPresent(w.closed, function() {
        var idx = trackedWindows.indexOf(w);
        if (idx !== -1) {
            trackedWindows.splice(idx, 1);
        }
        reportFullscreenState(false);
        scheduleActiveWindowReport();
    });
}

var existing = workspace.windowList();
for (var i = 0; i < existing.length; i++) {
    trackWindow(existing[i]);
}

connectIfPresent(workspace.windowAdded, function(w) {
    trackWindow(w);
    reportFullscreenState(false);
});
connectIfPresent(workspace.windowRemoved, function() {
    reportFullscreenState(false);
    scheduleActiveWindowReport();
});
connectIfPresent(workspace.currentDesktopChanged, function() {
    reportFullscreenState(false);
    scheduleActiveWindowReport();
});
connectIfPresent(workspace.currentActivityChanged, function() {
    reportFullscreenState(false);
    scheduleActiveWindowReport();
});
connectIfPresent(workspace.windowActivated, function() {
    reportFullscreenState(false);
    flushActiveWindow(false);
});
connectIfPresent(workspace.cursorPosChanged, onCursorPosChanged);

reportFullscreenState(true);
flushCursorPos(true);
flushActiveWindow(true);
