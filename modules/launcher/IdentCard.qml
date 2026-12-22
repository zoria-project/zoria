// IdentCard.qml — GHOST's launcher says who the selected result is (Config.launcherScan, PRESETS D54), in the lock screen's
// own words: the sign as sparse points between corner marks, one pass of the beam when the selection moves, then label and
// value. Everything on it is known, nothing is made up: Usage.qml counts the runs, Windows.qml the open windows. With
// reduced motion there is no beam. It is a part of the launcher's window, set off by one line; opened with you on it
// (Config.launcherScanShows), it shows your picture and what the system knows of you until you type or pick a row; the
// picture then gives way to the result's sign, or stays with "portrait".
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import "aq.js" as Aq

Item {
    id: root
    readonly property bool me: launcher.meFirst
    readonly property bool portrait: me || Config.launcherScanShows === "portrait"
    required property var launcher
    readonly property var result: launcher.results[launcher.current] || null
    readonly property var app: result && result.kind === "app" ? result.entry : null
    readonly property var openWindows: app ? launcher.appWindows(app) : []
    readonly property var used: result && result.uid ? Usage.hits[result.uid] || null : null
    readonly property var panel: result && result.act === "panel" ? Panels.list.find(p => p.key === result.panel) || null : null
    // the busiest thing there is fills the meter
    readonly property real mostUsed: {
        let most = 0
        for (const k in Usage.hits) most = Math.max(most, Usage.score(k))
        return most
    }
    // only the offer to search the web is left: what was typed is not here, or not yet
    readonly property bool notYet: !!result && launcher.results.length === 1 && !!result.words
    // the names that can share a number: the shell's own first, then the applications
    readonly property var numbers: Aq.index(["ZORIA", "GHOST", "LEMUR", "FUTURE", "MELTDOWN", "NUMOGRAM", "HYPERSTITION", "OUTSIDE", "TELOS", "CIPHER"]
        .concat(Panels.list.map(p => p.label), Settings.builtinPresets.map(p => p.name), launcher.apps.map(a => a.name).filter(n => n.length <= 16)))
    readonly property string aq: me ? "" : notYet ? Aq.line(result.q, numbers) : app || panel || (result && result.kind === "palette") ? Aq.line(subject, numbers) : ""
    readonly property string subject: me ? (Avatar.realName || Avatar.user) : !result ? "" : notYet ? "Not yet" : panel ? panel.label : result.kind === "web" || result.kind === "siphon" ? result.q
        : result.kind === "calc" ? result.value : result.kind === "window" ? (Windows.titles[result.id] || openClass(result.id)) : result.kind === "trawl" ? result.page.title : file ? file.name : result.kind === "more" ? "INDEX" : result.kind === "everywhere" ? "Home folder" : result.name
    readonly property string tag: me ? "IDENT" : !result || notYet ? "NO MATCH" : panel ? "PANEL"
        : app ? launcher.categoryFor(app)
        : result.kind === "trawl" ? result.page.kind.toUpperCase()
        : file ? (file.dir ? "FOLDER" : file.program ? "PROGRAM" : "FILE") : result.kind === "more" ? "FILES" : result.kind === "everywhere" ? "NOT HERE"
        : ({ window: "WINDOW", palette: "COMMAND", calc: "RESULT", web: "WEB", siphon: "SIPHON", path: "PATH", special: "STRATA" })[result.kind] || result.kind
    readonly property string glyph: panel ? Theme.g(panel.glyph) : file ? Theme.g(file.dir ? 0xF024B : file.picture ? 0xF02E9 : 0xF0219)
        : Theme.g(!result ? 0xF0A39 : ({ window: 0xF05AF, palette: 0xF018D, calc: 0xF00EC, web: 0xF059F, trawl: 0xF059F, siphon: 0xF01DA, path: 0xF024B, everywhere: 0xF02DC, special: 0xF0328 })[result.kind] || 0xF0614)
    readonly property var file: result && result.kind === "file" ? result.file : null
    readonly property var facts: {
        const r = result, out = []
        if (me) return Avatar.facts
        if (!r) return out
        if (app) out.push(["CLASS", app.genericName || app.comment || app.id])
        else if (panel) out.push(["CLASS", panel.hint], ["OPEN", Panels.isOpen(panel.key) ? "yes" : "no"])
        else if (r.kind === "palette") out.push(["CLASS", r.entry.desc])
        else if (r.kind === "window") out.push(["CLASS", openClass(r.id)], ["STATE", Windows.isMinimized(r.id) ? "minimised" : "open"])
        else if (r.kind === "trawl") {
            out.push(["SITE", r.page.host])
            out.push(["ENTER", r.page.kind === "tab" ? "goes to the tab" : "opens it"])
        }
        else if (file) {
            out.push(["FOLDER", file.place])
            if (!file.dir) out.push(["SIZE", QuickLook.sizeText(file.size)])
            out.push(["CHANGED", ago(file.when * 1000)], ["ENTER", file.program ? "shows it in its folder" : "opens it"])
        }
        else if (r.kind === "more") out.push(["ENTER", "shows them all"])
        else if (r.kind === "everywhere") out.push(["ENTER", "looks there"])
        else if (r.kind === "calc") out.push(["ENTER", "copies it"])
        else if (r.words) out.push(["ENTER", "searches for it"])
        else if (r.kind === "siphon") out.push(["ENTER", "downloads it"])
        else if (r.kind === "web" || r.kind === "path") out.push(["ENTER", "opens it"])
        if (r.uid) out.push(["LAST RUN", used ? ago(used.last) : "never"])
        if (app) out.push(["OPEN", openWindows.length === 0 ? "no" : openWindows.length + (openWindows.length === 1 ? " window" : " windows")])
        return out
    }

    function openClass(id) { const w = Windows.windows.find(x => x.id === id); return w ? w.cls : "" }
    function ago(ms) {
        const min = Math.floor((Date.now() - ms) / 60000)
        if (min < 1) return "just now"
        if (min < 60) return min + " min ago"
        const then = new Date(ms), midnight = new Date()
        midnight.setHours(0, 0, 0, 0)
        if (then >= midnight) return Math.floor(min / 60) + " h ago"
        const days = Math.ceil((midnight - then) / 86400000)
        return days === 1 ? "yesterday" : days < 7 ? days + " days ago" : Qt.formatDate(then, "d MMM yyyy")
    }

    Rectangle { width: 1; height: parent.height; color: Theme.lineDim }

    // one pass of the beam for each new subject, and when the launcher opens
    readonly property string who: me ? "me" : result ? result.kind + ":" + String(result.id || result.path || result.name) : ""
    property real beam: -1
    onWhoChanged: scan()
    onVisibleChanged: if (visible) scan()
    function scan() {
        pass.stop()
        beam = -1
        if (portrait) { face.scan(); return }
        if (visible && result && !Config.reducedMotion) pass.start()
    }
    SequentialAnimation {
        id: pass
        NumberAnimation { target: root; property: "beam"; from: 0; to: 24; duration: 260 }
        ScriptAction { script: root.beam = -1 }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.pad + 4
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            Txt {
                Layout.fillWidth: true
                text: Theme.tag(root.tag)
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
                font.bold: true
                elide: Text.ElideRight
            }
            Rectangle {
                visible: !root.me && root.openWindows.length > 0
                implicitWidth: openCount.implicitWidth + 10
                implicitHeight: openCount.implicitHeight + 4
                color: Theme.bgRaised
                border.width: 1
                border.color: Theme.lineDim
                Txt { id: openCount; anchors.centerIn: parent; text: root.openWindows.length; font.pixelSize: 10; font.bold: true }
            }
        }

        Item {                                          // the sign, between its corner marks
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(60, Math.min(196, root.height - 222))     // the same whatever is said below: it never jumps
            IdentScan {
                id: face
                anchors.centerIn: parent
                visible: root.portrait
                side: Math.min(parent.height, parent.width - 40)
            }
            Item {
                id: frame
                visible: !root.portrait
                anchors.centerIn: parent
                readonly property int side: Math.min(parent.height, parent.width - 40)
                width: side + 24; height: side
                Brackets { arm: 12; inset: 0 }
                Item {                                  // drawn off the screen: only its points are shown
                    id: sign
                    width: 96; height: 96
                    AppIcon {
                        anchors.fill: parent
                        visible: !!root.app
                        mono: true
                        ink: "white"
                        source: root.app ? root.launcher.iconPathFor(root.app.icon) : ""
                        fallbackText: root.app ? root.result.name : ""
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: !root.app
                        textFormat: Text.PlainText
                        text: root.glyph
                        color: "white"
                        font.family: Theme.font
                        font.pixelSize: 88
                    }
                }
                ShaderEffectSource { id: signTexture; sourceItem: sign; hideSource: true; visible: false }
                Image {                                 // a picture among the files is shown itself
                    id: shot
                    anchors.fill: parent
                    anchors.margins: 10
                    visible: status === Image.Ready
                    source: root.file && root.file.picture && root.file.size < 40000000 ? "file://" + encodeURI(root.file.path).replace(/[?#]/g, encodeURIComponent) : ""
                    sourceSize: Qt.size(392, 392)
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                }
                ShaderEffect {
                    id: points
                    visible: !shot.visible
                    anchors.centerIn: parent
                    // an odd number of pixels to a cell and to a point, so every point is as big as the next
                    readonly property int cell: { const c = Math.max(3, Math.floor(frame.side / 24)); return c % 2 ? c : c - 1 }
                    width: cell * 24; height: width
                    property var source: signTexture
                    property color ink: root.result ? Theme.fg : Theme.fgFaint
                    property color faint: Theme.fgFaint
                    property real cells: 24
                    property real beam: root.beam
                    property real dotSize: (Math.floor(cell * 0.45) | 1) / cell
                    fragmentShader: "ident-points.frag.qsb"
                }
                Item {                                  // the beam and its trace
                    visible: root.beam >= 0
                    x: 4; width: parent.width - 8
                    y: points.y + root.beam / 24 * points.height
                    Rectangle { width: parent.width; height: 2; color: Theme.fg }
                    Rectangle { y: -5; width: parent.width; height: 1; color: Theme.fgFaint }
                }
            }
        }

        Txt {
            Layout.fillWidth: true
            Layout.topMargin: 2
            text: root.me || root.result ? root.subject : "Not yet"
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontLarge
            font.bold: true
            elide: Text.ElideRight
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 5
            Repeater {
                model: root.facts.length * 2
                Txt {
                    required property int index
                    readonly property var fact: root.facts[Math.floor(index / 2)] || ["", ""]
                    Layout.fillWidth: index % 2 === 1
                    Layout.minimumWidth: index % 2 ? 0 : 66
                    text: fact[index % 2]
                    textFormat: Text.PlainText
                    color: index % 2 ? Theme.fg : Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
            }
        }
        RowLayout {                                     // how much it is used, against what is used most
            Layout.fillWidth: true
            visible: !root.me && !!(root.result && root.result.uid)
            spacing: 10
            Txt { text: "USE"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; Layout.minimumWidth: 66 }
            AsciiBar {
                value: root.used && root.mostUsed > 0 ? Usage.score(root.result.uid) / root.mostUsed : 0
                cells: 12
                nerdIcon: Theme.g(0xF04C5)
                color: Theme.fg                         // a full meter is no alarm here
            }
            Txt { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; text: (root.used ? root.used.n : 0) + "×"; font.pixelSize: Theme.fontSmall }
        }
        Rectangle { visible: root.aq !== ""; Layout.fillWidth: true; implicitHeight: 1; color: Theme.lineDim }
        RowLayout {                                     // the name's number, and what else has it (aq.js)
            Layout.fillWidth: true
            visible: root.aq !== ""
            spacing: 10
            Txt { text: "AQ"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; Layout.minimumWidth: 66 }
            Txt { Layout.fillWidth: true; text: root.aq; textFormat: Text.PlainText; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
        }
        Item { Layout.fillHeight: true }
    }
}
