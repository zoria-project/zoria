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

    // ---- muted applications: their notices go to the centre quietly, never as a popup (a critical one still shows)
    function isMutedKey(key) { return (Config.notifMuted || []).indexOf(String(key || "").toLowerCase()) >= 0 }
    function isMuted(n) { return isMutedKey(groupKey(n)) }
    function setMuted(key, on) {
        key = String(key || "").toLowerCase().replace(/\.desktop$/, "").trim()
        if (key === "" || isMutedKey(key) === !!on) return
        const list = (Config.notifMuted || []).filter(k => k !== key)
        if (on) list.push(key)
        Settings.setConfig("notifMuted", list)
        if (on) popups = popups.filter(p => !p || isCritical(p) || groupKey(p) !== key)
    }

    function isLow(n) { return n && n.urgency === NotificationUrgency.Low }
    // ---- the pictures of a notice (ROADMAP 38). A picture that came with it as a file (notify-send -i /a/shot.png puts
    // the path where the icon goes; the server hands it on as image://icon//a/shot.png) is content: pictureOf().
    // Anything else it sent is the small picture beside the text: sideOf(), where an icon's name is looked up in the
    // icon theme and one that nothing has a picture for is nothing (never the toolkit's "missing" chequers).
    function pictureFile(v) {
        let s = String(v || "").split("?")[0]
        if (s.indexOf("image://icon//") === 0) s = s.slice(13)
        if (!/\.(png|jpe?g|webp|gif|bmp)$/i.test(s)) return ""
        return s.indexOf("file://") === 0 ? s : s.indexOf("/") === 0 ? "file://" + s : ""
    }
    function pictureOf(n) { return n ? (pictureFile(n.image) || pictureFile(n.appIcon)) : "" }
    function pathOf(n) { return decodeURIComponent(pictureOf(n).replace(/^file:\/\//, "")) }
    function sideOf(n) {
        if (!n || pictureOf(n) !== "") return ""
        const img = String(n.image || "")
        if (img.indexOf("image://icon/") !== 0) return img
        const name = decodeURIComponent(img.slice(13).split("?")[0])
        return name.indexOf("/") === 0 ? "file://" + name : Icons.resolve(name, "")
    }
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
            if (n.appName === "Screenshot" && pictureOf(n) !== "") ShotText.read(pathOf(n))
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
            if ((root.dnd || root.isMuted(n)) && !root.isCritical(n)) return
            root.popups = [n].concat(root.popups).slice(0, Config.notifMaxPopups)
        }
    }
}
