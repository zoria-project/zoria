// Notifs.qml — notification server, popups and history.
// While Plasma still owns org.freedesktop.Notifications, quickshell registers
// itself automatically once that service goes away.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Services.Notifications
import qs.config

Singleton {
    id: root

    property bool dnd: false
    property var popups: []
    readonly property var history: server.trackedNotifications.values || []
    readonly property var visiblePopups: popups.filter(n => n && history.indexOf(n) >= 0)
    // Keep only primitive values in the ListView model. Passing synthetic JS
    // maps containing Notification QObjects through QML's model layer can make
    // Qt convert them to nested QVariantMaps while the objects are changing.
    readonly property var groupKeys: {
        const out = []
        const seen = ({})
        const newest = history.slice().reverse()
        for (const n of newest) {
            const key = groupKey(n)
            if (seen[key]) continue
            seen[key] = true
            out.push(key)
        }
        return out
    }

    function groupKey(n) {
        if (!n) return "system"
        return (n.desktopEntry || n.appName || "system").toLowerCase().replace(/\.desktop$/, "")
    }
    function groupItems(key) {
        return history.slice().reverse().filter(n => groupKey(n) === key)
    }
    function groupName(key) {
        const items = groupItems(key)
        return items.length > 0 ? (items[0].appName || "System") : "System"
    }
    function groupIcon(key) {
        const items = groupItems(key)
        return items.length > 0 ? (items[0].appIcon || "") : ""
    }

    function isLow(n) { return n && n.urgency === NotificationUrgency.Low }
    function isCritical(n) { return n && n.urgency === NotificationUrgency.Critical }
    function hidePopup(n) { popups = popups.filter(p => p !== n) }
    function dismiss(n) {
        hidePopup(n)
        if (!n) return
        try { n.dismiss() } catch (e) {}
        try { n.tracked = false } catch (e) {}
    }
    function dismissGroup(key) {
        const items = groupItems(key)
        for (const n of items) dismiss(n)
    }
    function clearAll() {
        const all = history.slice()
        popups = []
        for (let i = 0; i < all.length; i++) all[i].dismiss()
    }

    NotificationServer {
        id: server
        actionsSupported: true
        bodySupported: true
        bodyMarkupSupported: false
        imageSupported: true
        persistenceSupported: true
        keepOnReload: true

        onNotification: n => {
            n.tracked = true
            // keep the history bounded: every tracked notification holds its image and actions
            const all = server.trackedNotifications.values || []
            if (all.length > Config.notifHistoryMax) {
                let remove = all.length - Config.notifHistoryMax
                // Prefer discarding ordinary entries, but keep a hard memory bound even
                // when a noisy service sends nothing but critical notifications.
                const ordinary = all.filter(x => x !== n && !root.isCritical(x))
                const critical = all.filter(x => x !== n && root.isCritical(x))
                for (const old of ordinary.concat(critical)) {
                    if (remove-- <= 0) break
                    old.dismiss()
                }
            }
            const shot = n.appName === "Screenshot"                 // the shutter sounds even in Do Not Disturb: you took it
            if (shot) Sounds.notification(n.appName, n.summary)
            if (root.dnd && !root.isCritical(n)) return
            if (!shot) Sounds.notification(n.appName, n.summary)
            root.popups = [n].concat(root.popups).slice(0, Config.notifMaxPopups)
        }
    }
}
