// Notifs.qml — notification server, popups and history.
// While Plasma still owns org.freedesktop.Notifications, quickshell registers
// itself automatically once that service goes away.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.Notifications
import Quickshell.Wayland
import qs.config

Singleton {
    id: root

    property bool dnd: false
    property var popups: []
    readonly property var history: server.trackedNotifications.values || []
    readonly property var visiblePopups: popups.filter(n => n && (n.isReceipt || history.indexOf(n) >= 0))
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

    signal arrived(var n)          // each one, also a muted one (the desktop rabbit counts them)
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
        return s.indexOf("file://") === 0 ? s : s.indexOf("/") === 0 ? "file://" + s.split("/").map(encodeURIComponent).join("/") : ""
    }
    function pictureOf(n) { return n ? (pictureFile(n.image) || pictureFile(n.appIcon)) : "" }
    function pathOf(n) { return decoded(pictureOf(n).replace(/^file:\/\//, "")) }
    function decoded(s) { try { return decodeURIComponent(s) } catch (e) { return s } }      // a bare % in a name is no code
    function sideOf(n) {
        if (!n || pictureOf(n) !== "") return ""
        const img = String(n.image || "")
        if (img.indexOf("image://icon/") !== 0) return img
        const name = decoded(img.slice(13).split("?")[0])
        return name.indexOf("/") === 0 ? "file://" + name : Icons.resolve(name, "")
    }
    function isCritical(n) { return n && n.urgency === NotificationUrgency.Critical }
    function hidePopup(n) { popups = popups.filter(p => p !== n) }
    function dismiss(n) {
        hidePopup(n)
        if (!n) return
        try { n.dismiss() } catch (e) {}       // this ends it: touching it afterwards is an error in the log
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

    // ---- replies (ROADMAP 213). An application that takes an answer with the notice (Telegram, KDE Connect) gets it from
    // here. A Discord client takes none on Linux: its conversation is opened with the text put in, and sent there.
    property var replying: null                       // the notice being answered
    property var drafts: ({})                         // its text by the notice's id (plain bookkeeping, not bound to)
    property var replyFrom: null                      // who it is from, for when the application takes the notice back
    readonly property var chatApps: ["vesktop", "discord", "discordcanary", "discordptb", "equibop", "legcord"]

    // What is left of a reply: it stands where its notice stood. Not a named inline component: a running shell that takes
    // this file up anew does not find such a type ("Receipt is not a type") and stays as it was.
    Component {
        id: receiptMaker
        QtObject {
            readonly property bool isReceipt: true
            property string appName
            property string who
            property string text
            property string mode                      // sent | opening | opened | copied | lost
        }
    }

    function opensChat(n) {                        // its conversation opens with the notice's own action
        return !!n && !n.isReceipt && !n.hasInlineReply && chatApps.indexOf(groupKey(n).split(".").pop()) >= 0
            && Array.from(n.actions || []).some(a => a.identifier === "default")
    }
    function canReply(n) { return !!n && !n.isReceipt && (n.hasInlineReply || opensChat(n)) }
    function draftOf(n) { return n ? drafts[n.id] || "" : "" }
    function setDraft(n, text) { if (n) drafts[n.id] = text }
    function startReply(n) {
        if (!canReply(n)) return
        replyFrom = { id: n.id, appName: n.appName || "", who: n.summary || "" }
        replying = n
    }
    function endReply() { replying = null }
    function leaveReceipt(n, from, text, mode) {
        const receipt = receiptMaker.createObject(root, { appName: from.appName, who: from.who, text: text, mode: mode })
        const at = popups.indexOf(n)
        const next = popups.filter(p => p !== n)
        next.splice(Math.max(0, at), 0, receipt)
        popups = next
        return receipt
    }
    function dropReceipt(receipt) {
        popups = popups.filter(p => p !== receipt)
        if (paste.receipt === receipt) paste.receipt = null
        receipt.destroy(1000)                         // its card goes first
    }
    function sendReply(n) {
        const text = draftOf(n).replace(/\s+$/, "")
        if (!canReply(n) || text.trim() === "") return false
        const from = replyFrom
        delete drafts[n.id]
        replying = null
        if (n.hasInlineReply) {
            leaveReceipt(n, from, text, "sent")
            n.sendInlineReply(text)
            return true
        }
        const names = [n.desktopEntry, n.appName].filter(v => !!v).map(v => String(v).toLowerCase())
        Clipboard.setText(text)
        paste.names = names
        paste.receipt = leaveReceipt(n, from, text, "opening")
        paste.steady = 0
        paste.left = 40
        const open = Array.from(n.actions).find(a => a.identifier === "default")
        Windows.focusAppSoon(names)
        open.invoke()
        paste.restart()
        return true
    }
    // the text goes in only once that application's own window has been in front for a moment (it changes to the
    // conversation meanwhile); no Enter is ever pressed. When it does not come to the front, the text is in the clipboard
    Timer {
        id: paste
        property var names: []
        property var receipt: null
        property int steady: 0
        property int left: 0
        interval: 100
        repeat: true
        onTriggered: {
            const w = Compositor.nativeSession ? ToplevelManager.activeToplevel : null
            const here = !!w && names.some(n => String(w.appId || "").toLowerCase().includes(n))
            steady = here ? steady + 1 : 0
            left--
            if (steady >= 6) { stop(); paster.running = true }
            else if (left <= 0) { stop(); if (receipt) receipt.mode = "copied" }
        }
    }
    Process {
        id: paster
        command: [Quickshell.shellPath("bin/zoria-helper"), "paste"]
        onExited: code => { if (paste.receipt) paste.receipt.mode = code === 0 ? "opened" : "copied" }
    }
    Connections {
        target: root.replying && !root.replying.isReceipt ? root.replying : null
        // the application took the notice back (read elsewhere) while it was being answered: the text is not lost
        function onClosed(reason) {
            const n = root.replying, from = root.replyFrom
            const text = from ? String(root.drafts[from.id] || "") : ""
            root.replying = null
            if (from) delete root.drafts[from.id]
            if (text.trim() !== "" && reason !== NotificationCloseReason.Dismissed) root.leaveReceipt(n, from, text, "lost")
        }
    }
    // where a new notice goes: first, and past the one being answered, so that one stays where it is
    function arrive(n) {
        const now = visiblePopups.filter(p => p !== n)
        const busy = now.indexOf(replying)
        // the stack grows from the bar: at the bottom the first is farthest from it, at the top the last
        if (busy >= 0 && Config.barPosition === "bottom") return now.length < Config.notifMaxPopups ? [n].concat(now) : now
        now.splice(busy + 1, 0, n)
        // the oldest make room, but not the one being answered nor a text that was not sent
        return now.filter((p, i) => i < Config.notifMaxPopups || p === replying || p.isReceipt && p.mode === "lost")
    }

    NotificationServer {
        id: server
        inlineReplySupported: true
        actionsSupported: true
        bodySupported: true
        bodyMarkupSupported: false
        imageSupported: true
        persistenceSupported: true
        keepOnReload: true

        onNotification: n => {
            n.tracked = true
            root.arrived(n)
            if (n.appName === "Screenshot" && pictureOf(n) !== "") ShotText.read(pathOf(n))
            // keep the history bounded: every tracked notification holds its image and actions
            const all = server.trackedNotifications.values || []
            if (all.length > Config.notifHistoryMax) {
                let remove = all.length - Config.notifHistoryMax
                // Prefer discarding ordinary entries, but keep a hard memory bound even
                // when a noisy service sends nothing but critical notifications.
                const ordinary = all.filter(x => x !== n && x !== root.replying && !root.isCritical(x))
                const critical = all.filter(x => x !== n && x !== root.replying && root.isCritical(x))
                for (const old of ordinary.concat(critical)) {
                    if (remove-- <= 0) break
                    old.dismiss()
                }
            }
            if ((root.dnd || root.isMuted(n)) && !root.isCritical(n)) return
            root.popups = root.arrive(n)
        }
    }
}
