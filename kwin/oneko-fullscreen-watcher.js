// KWin 6 script: watches fullscreen windows across both native Wayland and XWayland
// clients and reports the set of output names currently displaying a fullscreen window
// to the Oneko manager daemon over session D-Bus.

var DBUS_SERVICE = "io.github.mgomezch.Oneko";
var DBUS_PATH = "/Oneko";
var DBUS_INTERFACE = "io.github.mgomezch.Oneko";
var DBUS_METHOD = "SetFullscreenOutputs";

var lastPayload = null;
var trackedWindows = [];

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
    if (!force && payload === lastPayload) {
        return;
    }
    lastPayload = payload;
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_INTERFACE, DBUS_METHOD, payload);
}

function connectIfPresent(sig, fn) {
    if (sig && typeof sig.connect === "function") {
        sig.connect(fn);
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

    var onChange = function() {
        reportFullscreenState(false);
    };
    connectIfPresent(w.fullScreenChanged, onChange);
    connectIfPresent(w.minimizedChanged, onChange);
    connectIfPresent(w.outputChanged, onChange);
    connectIfPresent(w.desktopsChanged, onChange);
    connectIfPresent(w.activitiesChanged, onChange);
    connectIfPresent(w.closed, function() {
        var idx = trackedWindows.indexOf(w);
        if (idx !== -1) {
            trackedWindows.splice(idx, 1);
        }
        reportFullscreenState(false);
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
});
connectIfPresent(workspace.currentDesktopChanged, function() {
    reportFullscreenState(false);
});
connectIfPresent(workspace.currentActivityChanged, function() {
    reportFullscreenState(false);
});
connectIfPresent(workspace.windowActivated, function() {
    reportFullscreenState(false);
});

reportFullscreenState(true);
