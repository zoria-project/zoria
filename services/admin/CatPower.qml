// CatPower.qml — sleep lock, power profile, battery, inhibitors, session.
import QtQuick
import qs.services

QtObject {
    id: cat
    required property var admin
    // re-read the table once the inhibitor has registered (or gone)
    property Timer refresh: Timer { interval: 700; onTriggered: cat.admin.reload(true) }
    readonly property var def: ({
        key: "power", label: "POWER",
        columns: [{ t: "KEY", w: 20 }, { t: "VALUE", w: 0 }],
        nameCol: 0,
        info: () => admin.sleepLock.active ? "sleep lock ON" : "",
        query: () => "echo \"SLEEP LOCK|" + (admin.sleepLock.active ? "on — suspend, idle dimming and auto-lock are blocked" : "off") + "\"; "
            + "echo \"PROFILE|$(powerprofilesctl get 2>/dev/null || echo 'power-profiles-daemon missing')\"; "
            + "for d in $(upower -e 2>/dev/null | grep -i bat); do upower -i \"$d\" | "
            + "awk -F': +' '/state|percentage|energy-rate|time to|capacity|model/{gsub(/^ +/, \"\", $1); print toupper($1) \"|\" $2}'; done; "
            + "systemd-inhibit --list --no-legend --no-pager 2>/dev/null | awk '{ w=$1; what=$6; mode=$NF; $1=$2=$3=$4=$5=$6=\"\"; $NF=\"\"; gsub(/^ +| +$/, \"\"); print \"INHIBIT \" w \"|\" what \" (\" mode \") \" $0 }'",
        parse: out => admin.kvRows(out),
        rowActions: [],
        globalActions: [
            { label: "SLEEP LOCK", active: () => admin.sleepLock.active, js: () => { admin.sleepLock.toggle(); cat.refresh.restart() } },
            { label: "POWER SAVER", cmd: () => "powerprofilesctl set power-saver && powerprofilesctl get" },
            { label: "BALANCED", cmd: () => "powerprofilesctl set balanced && powerprofilesctl get" },
            { label: "PERFORMANCE", cmd: () => "powerprofilesctl set performance && powerprofilesctl get" },
            { label: "SUSPEND", confirm: true, cmd: () => "systemctl suspend" },
            { label: "HIBERNATE", hibernate: true, confirm: true, js: () => Compositor.hibernate() },
            { label: "LOCK", js: () => Compositor.lock() },
            // the session's own way out (services/Compositor.qml): Hyprland, Wayfire and labwc are not KDE
            { label: "LOG OUT", confirm: true, danger: true, js: () => Compositor.logout() },
            { label: "REBOOT", confirm: true, danger: true, cmd: () => "systemctl reboot" },
            { label: "SHUT DOWN", confirm: true, danger: true, cmd: () => "systemctl poweroff" }
        ].filter(a => !a.hibernate || Compositor.canHibernate)
    })
}
