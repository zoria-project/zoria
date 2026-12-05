// LockScreen.qml — the session lock the shell holds itself (services/ShellLock.qml, PRESETS D44): one surface on every
// screen, GHOST's identity scan on each (components/GhostScan.qml); keys typed on any of them go to the one entry.
// ext-session-lock: until the compositor confirms (ShellLock.secure) nothing is considered locked, and a lock it never
// confirms is let go so hyprlock can take it (scripts/labwc-lock.sh waits for one or the other).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

Scope {
    WlSessionLock {
        id: lock
        locked: ShellLock.locked
        onSecureStateChanged: ShellLock.secure = secure
        onLockStateChanged: if (!locked) ShellLock.secure = false

        WlSessionLockSurface {
            color: Theme.bg
            GhostScan {
                anchors.fill: parent
                focus: true
            }
        }
    }
}
