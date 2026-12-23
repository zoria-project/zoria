// CatalogueBrowser.qml — Settings → Icons and → Colours: the community catalogue, looked through and installed from
// here (ROADMAP 78; scripts/catalogue.sh does the fetching, the checking and the unpacking). Nothing is asked of the
// network until this is opened. A card is a picture, the name, who made it, its score and size; INSTALL downloads its
// first file, checks it and puts the theme (or the scheme) where the rest live, and says what came of it; PAGE opens
// its page in the browser (other files, the licence, what people say). What is installed shows in the list above at
// once.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 8
    property string kind: "icons"                  // "icons" | "colours"
    property string sort: "high"
    property int page: 0
    property string words: ""
    property var items: []
    property int total: 0
    property string status: ""
    property string busyId: ""                     // the item being installed
    property var done: ({})                        // id -> what was installed, this sitting
    signal installed()

    function look(more) {
        if (lister.running) return
        if (!more) { page = 0; items = [] }
        status = "asking the catalogue…"
        lister.more = !!more
        lister.said = ""
        lister.command = ["sh", Quickshell.shellPath("scripts/catalogue.sh"), "list", kind, sort, String(page), words]
        lister.running = true
    }
    function install(item) {
        if (installer.running || !item.link) return
        busyId = String(item.id)
        status = "downloading " + item.name + "…"
        installer.out = ""; installer.said = ""
        installer.command = ["sh", Quickshell.shellPath("scripts/catalogue.sh"), "install", kind, item.link, item.file]
        installer.running = true
    }
    Component.onCompleted: look(false)

    Process {
        id: lister
        property bool more: false
        property string said: ""
        stdout: StdioCollector {
            onStreamFinished: {
                let d = null
                try { d = JSON.parse(text) } catch (e) {}
                if (!d || !Array.isArray(d.data)) { root.status = lister.said || "the catalogue did not answer"; return }
                const got = d.data.map(x => ({ id: x.id, name: String(x.name || ""), by: String(x.personid || ""), score: Number(x.score || 0) / 10,
                                               picture: String(x.smallpreviewpic1 || x.previewpic1 || ""), link: String(x.downloadlink1 || ""),
                                               file: String(x.downloadname1 || "download"), kb: Number(x.downloadsize1 || 0), url: String(x.detailpage || ""),
                                               summary: String(x.summary || "").replace(/<[^>]*>/g, " ").trim() }))
                root.items = lister.more ? root.items.concat(got) : got
                root.total = Number(d.totalitems || root.items.length)
                root.status = root.items.length === 0 ? "nothing found" : ""
            }
        }
        stderr: StdioCollector { onStreamFinished: lister.said = text.trim().split("\n").pop() }
    }
    Process {
        id: installer
        property string out: ""
        property string said: ""
        stdout: StdioCollector { onStreamFinished: installer.out = text }
        stderr: StdioCollector { onStreamFinished: installer.said = text.trim().split("\n").pop() }
        onExited: code => Qt.callLater(() => installer.ended(code))          // after its words were read
        function ended(code) {
            const names = installer.out.split("\n").filter(l => l.indexOf("installed\t") === 0).map(l => l.slice(10))
            if (code === 0 && names.length) {
                const m = Object.assign({}, root.done); m[root.busyId] = names.join(", "); root.done = m
                root.status = "installed: " + names.join(", ")
                root.installed()
            } else root.status = "not installed: " + (installer.said || "it failed")
            root.busyId = ""
        }
    }
    function size(kb) { return kb >= 1024 ? (kb / 1024).toFixed(kb >= 10240 ? 0 : 1) + " MB" : kb > 0 ? kb + " kB" : "" }

    RowLayout {
        width: root.width
        spacing: 6
        Txt { text: root.kind === "icons" ? "From the catalogue: icon themes" : "From the catalogue: colour schemes"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
        Txt { Layout.fillWidth: true; text: root.status !== "" ? root.status : root.total > 0 ? root.items.length + " of " + root.total : ""; color: root.status.indexOf("not installed") === 0 ? Theme.critical : Theme.fgFaint; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
        Rectangle {
            Layout.preferredWidth: 180; Layout.preferredHeight: 26
            radius: Math.min(Theme.radius, 4)
            color: Theme.bg
            border.width: 1; border.color: finder.activeFocus ? Theme.accent : Theme.lineDim
            TextInput {
                id: finder
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                clip: true
                Accessible.name: "Search the catalogue"
                onAccepted: { root.words = text.trim(); root.look(false) }
                Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: finder.text === ""; text: "search, then Enter"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            }
        }
        Repeater {
            model: [{ key: "high", label: "Best" }, { key: "down", label: "Most used" }, { key: "new", label: "Newest" }]
            Btn { required property var modelData; label: modelData.label; flat: true; fontSize: Theme.fontSmall - 1; active: root.sort === modelData.key; onClicked: { root.sort = modelData.key; root.look(false) } }
        }
    }
    Flow {
        width: root.width
        spacing: 8
        Repeater {
            model: root.items
            Rectangle {
                id: card
                required property var modelData
                readonly property bool busy: root.busyId === String(modelData.id)
                readonly property string got: root.done[String(modelData.id)] || ""
                width: Math.floor((root.width - 16) / 3)
                height: 196
                radius: Math.min(Theme.radius, 8)
                color: Theme.bgAlt
                border.width: 1; border.color: got !== "" ? Theme.accent : Theme.lineDim
                clip: true
                Image {
                    id: pic
                    x: 1; y: 1; width: parent.width - 2; height: 104
                    source: card.modelData.picture
                    asynchronous: true
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 400
                    Rectangle { anchors.fill: parent; visible: pic.status !== Image.Ready; color: Theme.bg
                        Txt { anchors.centerIn: parent; text: pic.status === Image.Error ? "no picture" : "…"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall } }
                }
                Column {
                    x: 10; y: 112; width: parent.width - 20; spacing: 2
                    Txt { width: parent.width; text: card.modelData.name; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall; font.bold: true }
                    Txt { width: parent.width; elide: Text.ElideRight; color: Theme.fgDim; font.pixelSize: Theme.fontSmall - 1
                          text: "by " + card.modelData.by + "  ·  " + card.modelData.score.toFixed(1) + " / 10" + (root.size(card.modelData.kb) !== "" ? "  ·  " + root.size(card.modelData.kb) : "") }
                }
                Row {
                    x: 10; anchors.bottom: parent.bottom; anchors.bottomMargin: 8; spacing: 6
                    Btn {
                        label: card.busy ? "Installing…" : card.got !== "" ? "Installed" : "Install"
                        fontSize: Theme.fontSmall - 1
                        active: card.got !== ""
                        enabled: !installer.running && card.modelData.link !== ""
                        onClicked: root.install(card.modelData)
                    }
                    Btn { label: "Page"; flat: true; fontSize: Theme.fontSmall - 1; visible: card.modelData.url !== ""; onClicked: Qt.openUrlExternally(card.modelData.url) }
                }
            }
        }
    }
    Row {
        spacing: 8
        Btn { visible: root.items.length > 0 && root.items.length < root.total; label: lister.running ? "…" : "More"; enabled: !lister.running; onClicked: { root.page += 1; root.look(true) } }
        Txt { anchors.verticalCenter: parent.verticalCenter; text: "Themes come from their authors: what is downloaded is checked and unpacked, never run."; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 1 }
    }
}
