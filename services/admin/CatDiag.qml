// CatDiag.qml — "cyberbrain diagnostics": cpu cores, thermals, fans, gpu, power cell, memory,
// drawn by modules/admin/DiagView.qml from services/Diag.qml (revish-helper diag, every 2 s).
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "diag", label: "DIAGNOSTICS",
        view: "diag",
        query: () => "true",
        parse: () => [],
        globalActions: [
            { label: "SENSORS", cmd: () => "sensors 2>/dev/null || echo 'lm_sensors not installed'" },
            { label: "GPU", cmd: () => "nvidia-smi 2>/dev/null || (for c in /sys/class/drm/card[0-9]; do echo \"$c: $(grep -E 'DRIVER|PCI_ID' $c/device/uevent 2>/dev/null | tr '\\n' ' ')\"; done)" },
            { label: "BATTERY", cmd: () => "upower -i $(upower -e | grep -i bat | head -n 1) 2>/dev/null || echo 'no battery'" },
            { label: "CPU FREQ", cmd: () => "grep -H . /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq 2>/dev/null | sed 's|/sys/devices/system/cpu/||; s|/cpufreq/scaling_cur_freq:| |'" },
            { label: "THROTTLE LOG", cmd: () => "journalctl -k -b --no-pager 2>/dev/null | grep -iE 'thermal|throttl|temperature above' | tail -n 30 || true" },
            { label: "TEXT SHEET", cmd: () => admin.helper("diag") + " --text" }
        ]
    })
}
