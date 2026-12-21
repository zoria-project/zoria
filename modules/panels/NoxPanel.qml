// NoxPanel.qml — NOX, the local agent (PRESETS D40; services/Nox.qml): the conversation on the left; on the right its work
// three ways, after the user's call: the TASKS as a network (components/NoxNetwork.qml), the FILES as a tree
// (NoxFiles.qml), and the FLOW of tokens through the model (NoxFlow.qml). What it wants to run waits in the bar along the
// bottom for a click: DENY, ONCE, or ALWAYS HERE. Things sent to it (a file from a right click, the selection, the
// clipboard) wait as chips over the field until the next message carries them.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "nox"
    defaultWidth: 1080
    defaultHeight: 720
    minWidth: 680
    minHeight: 440

    function short(n) { return n >= 1000 ? (n / 1000).toFixed(1) + "k" : String(n) }
    subtitle: !Nox.engineThere ? "the engine is not built yet (scripts/build-apps.sh)"
        : Nox.blocked ? "not a local model: nothing is sent (" + Nox.destination + ")"
        : Nox.connected ? [Nox.destination === "local" ? "→ local" : "→ " + Nox.destination + " (leaves this computer)", Nox.model || "model", Nox.nCtx > 0 ? short(Nox.contextTokens) + " / " + short(Nox.nCtx) : "",
                           Nox.workspace.replace(Quickshell.env("HOME") || "\u0000", "~")].filter(s => s !== "").join("  ·  ")
        : "asleep — it wakes on your first message (" + Config.noxServer + ")"

    headerExtra: [
        Btn { visible: Nox.busy; label: "STOP"; flat: true; fontSize: 10; onClicked: Nox.stop() },
        Btn { label: "JOURNAL"; flat: true; fontSize: 10; onClicked: Nox.openJournal() },     // what you let it do (a markdown file)
        Btn { label: "NEW"; flat: true; fontSize: 10; onClicked: Nox.reset() }
    ]

    property bool modelsOpen: false

    // PRESETS D45: the three confirmations, the user's own words; each its own screen with its own button
    readonly property var overrideScreens: [
        { title: "There is no cloud.", button: "I understand. Continue",
          lines: ["Are you sure you want to do this?",
                  "Cloud models do not exist in an imaginary cloud. They run on computers owned and controlled by private companies.",
                  "By enabling external inference, you are choosing to send information from your computer to someone else's infrastructure."] },
        { title: "Your data leaves your machine.", button: "I accept that my data leaves this computer",
          lines: ["Depending on which integrations you enable, NOX may transmit files, system logs, personal journal entries, prompts and other contextual information to an external provider.",
                  "Their privacy policies, retention rules and terms of service apply. ZORIA cannot guarantee what happens to your data once it leaves your computer."] },
        { title: "Your machine. Your decision.", button: "Override NOX's privacy policy",
          lines: ["ZORIA believes that intelligence running on your computer should serve you, not its provider.",
                  "External inference is supported because your freedom to choose matters more than our preference for local computing.",
                  "You are deliberately overriding NOX's default privacy policy.",
                  "L opsec."] }
    ]
    Rectangle {
        id: overrideScreen
        readonly property var page: Nox.overrideStep >= 1 && Nox.overrideStep <= 3 ? root.overrideScreens[Nox.overrideStep - 1] : null
        visible: page !== null
        anchors.fill: parent
        z: 50
        color: Theme.bg
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: w => w.accepted = true }     // nothing under it is reached
        Column {
            anchors.centerIn: parent
            width: Math.min(parent.width - 80, 620)
            spacing: 14
            Txt { text: Nox.overrideStep + " / 3"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
            Txt { width: parent.width; wrapMode: Text.Wrap; text: overrideScreen.page ? overrideScreen.page.title : ""; font.pixelSize: Theme.fontLarge + 6; font.bold: true }
            Repeater {
                model: overrideScreen.page ? overrideScreen.page.lines : []
                Txt { required property string modelData; width: parent.width; wrapMode: Text.Wrap; text: modelData }
            }
            Item { width: 1; height: 6 }
            Row {
                spacing: 10
                Btn { label: "STAY LOCAL"; active: true; onClicked: Nox.cancelOverride() }
                Btn { label: overrideScreen.page ? overrideScreen.page.button : ""; onClicked: Nox.confirmOverride(Nox.overrideStep) }
            }
            Txt { width: parent.width; wrapMode: Text.Wrap; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                  text: "Address: " + Config.noxServer + ". Cancelling here leaves everything local." }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        // ---------------------------------------------------------------- what it is for, where, what it may do, its model
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [["general", "CHAT"], ["desktop", "DESKTOP"], ["code", "CODE"]]
                Btn {
                    required property var modelData
                    label: modelData[1]; fontSize: 10
                    active: Config.noxMode === modelData[0]
                    enabled: !Nox.busy
                    onClicked: Nox.setMode(modelData[0])
                }
            }
            Rectangle { width: 1; height: 22; color: Theme.lineDim }
            Btn {
                fontSize: 10; flat: true
                label: "IN " + ((Nox.workspace || Config.noxWorkspace || "the folder of what you send").replace(Quickshell.env("HOME") || "\u0000", "~"))
                enabled: !Nox.busy
                onClicked: Nox.pickWorkspace()
            }
            Rectangle { width: 1; height: 22; color: Theme.lineDim }
            Repeater {
                model: [["noxWrite", "FILES"], ["noxExec", "COMMANDS"], ["noxOutside", "OUTSIDE"]]
                Btn {
                    required property var modelData
                    readonly property string level: Config[modelData[0]]
                    fontSize: 10
                    label: modelData[1] + ": " + level
                    active: level === "allow"
                    opacity: level === "never" ? 0.55 : 1
                    onClicked: Nox.cycle(modelData[0])
                }
            }
            Repeater {
                model: Nox.grants
                Btn {
                    required property var modelData
                    fontSize: 10; flat: true
                    label: (modelData.write ? "✎ " : "") + String(modelData.path).replace(Quickshell.env("HOME") || "\u0000", "~") + "  ✕"
                    onClicked: Nox.revoke(modelData.path)
                }
            }
            Rectangle { width: 1; height: 22; color: Theme.lineDim }
            // local models only (PRESETS D45): the way out is on purpose, the way back is one click
            Btn { visible: Nox.blocked && !Nox.external; fontSize: 10; label: "NOT LOCAL: ALLOW EXTERNAL INFERENCE…"; onClicked: Nox.beginOverride() }
            Btn { visible: Nox.external; fontSize: 10; active: true; label: "EXTERNAL ALLOWED · BACK TO LOCAL"; onClicked: Nox.backToLocal() }
            Btn { visible: Nox.external && Nox.destination !== "local"; fontSize: 10; flat: true; label: "PROVIDER KEY…"; onClicked: Nox.providerKey() }
            Btn {
                fontSize: 10
                label: Nox.starting !== "" ? "STARTING " + Nox.starting + "…" : "MODEL" + (root.modelsOpen ? " ▴" : " ▾")
                active: root.modelsOpen
                onClicked: { root.modelsOpen = !root.modelsOpen; if (root.modelsOpen) Nox.findModels() }
            }
        }
        // the models: the servers that answer, then the files it could start
        Rectangle {
            visible: root.modelsOpen
            Layout.fillWidth: true
            implicitHeight: Math.min(220, modelList.implicitHeight + 16)
            color: Theme.bgAlt
            border.width: 1; border.color: Theme.lineDim
            radius: Math.min(Theme.radius, 8)
            clip: true
            Flickable {
                anchors.fill: parent; anchors.margins: 8
                contentHeight: modelList.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: modelList
                    width: parent.width
                    spacing: 4
                    Txt {
                        width: parent.width; wrapMode: Text.Wrap
                        color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                        text: Nox.looking && Nox.servers.length === 0 && Nox.modelFiles.length === 0 ? "looking…"
                            : Nox.servers.length === 0 && Nox.modelFiles.length === 0 ? "No llama-server answers and no GGUF file was found (Settings → NOX: more folders with models)."
                            : Nox.servers.length > 0 ? "Answering now:" : "No server answers. Start one of these with llama-server" + (Nox.llamaServer === "" ? " (not installed)" : "") + ":"
                    }
                    Repeater {
                        model: Nox.servers
                        RowLayout {
                            id: srv
                            required property var modelData
                            readonly property bool current: String(Config.noxServer).replace(/\/$/, "") === modelData.url
                            width: modelList.width
                            Txt { Layout.fillWidth: true; elide: Text.ElideRight; text: srv.modelData.model + "  ·  " + srv.modelData.url + (srv.modelData.n_ctx ? "  ·  " + root.short(srv.modelData.n_ctx) + " context" : "") }
                            Btn { fontSize: 10; label: srv.current ? "IN USE" : "USE"; active: srv.current; enabled: !srv.current && !Nox.busy; onClicked: Nox.useServer(srv.modelData.url) }
                            Btn { visible: srv.current && Nox.serving; fontSize: 10; flat: true; label: "STOP"; onClicked: Nox.stopModel() }
                        }
                    }
                    RowLayout {                  // Ollama installed and not answering: NOX can start it (and stops it when done)
                        visible: Nox.ollamaProgram !== "" && !Nox.servers.some(s => s.url === Nox.ollamaUrl)
                        width: modelList.width
                        Txt { Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.fgDim; text: "Ollama  ·  " + Nox.ollamaUrl + "  ·  not running" }
                        Btn { fontSize: 10; label: "START"; enabled: Nox.starting === "" && !Nox.serving && !Nox.busy; onClicked: Nox.startOllama() }
                    }
                    Txt { visible: Nox.servers.length > 0 && Nox.modelFiles.length > 0; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; text: "On this computer:" }
                    Repeater {
                        model: Nox.modelFiles
                        RowLayout {
                            id: mf
                            required property var modelData
                            width: modelList.width
                            Txt { Layout.fillWidth: true; elide: Text.ElideMiddle; text: mf.modelData.name + "  ·  " + (mf.modelData.size / 1073741824).toFixed(1) + " GB" }
                            Btn {
                                fontSize: 10; label: "START"
                                enabled: Nox.llamaServer !== "" && Nox.starting === "" && !Nox.serving && !Nox.servers.some(s => s.url === String(Config.noxServer).replace(/\/$/, ""))
                                onClicked: Nox.startModel(mf.modelData.path)
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // ------------------------------------------------------------ the conversation
            ColumnLayout {
                Layout.preferredWidth: Math.max(260, root.width * 0.3)
                Layout.maximumWidth: 420
                Layout.fillHeight: true
                spacing: 6

                ListView {
                    id: talk
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 8
                    model: Nox.messages
                    onCountChanged: positionViewAtEnd()
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Rectangle {
                        id: msg
                        required property var modelData
                        readonly property string role: modelData.role
                        width: talk.width
                        implicitHeight: body.implicitHeight + (role === "user" ? 14 : 2)
                        color: role === "user" ? Theme.bgRaised : "transparent"
                        radius: Math.min(Theme.radius, 8)
                        Column {
                            id: body
                            x: msg.role === "user" ? 8 : 0
                            y: msg.role === "user" ? 7 : 1
                            width: parent.width - (msg.role === "user" ? 16 : 0)
                            spacing: 2
                            Text {
                                width: parent.width
                                // its reasoning is kept short: the last lines of it
                                text: msg.role === "reasoning" ? msg.modelData.text.split("\n").filter(l => l.trim() !== "").slice(-3).join("\n") : msg.modelData.text
                                wrapMode: Text.Wrap
                                textFormat: Text.PlainText
                                color: msg.role === "error" ? Theme.critical : msg.role === "info" ? Theme.fgDim
                                     : msg.role === "reasoning" ? Theme.fgFaint : Theme.fg
                                font.family: Theme.font
                                font.italic: msg.role === "reasoning"
                                font.pixelSize: msg.role === "info" || msg.role === "reasoning" ? Theme.fontSmall : Theme.fontNormal
                            }
                            Text {
                                visible: (msg.modelData.attached || []).length > 0
                                width: parent.width
                                text: "with " + (msg.modelData.attached || []).join(", ")
                                color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Column {                                         // before the first message: the cat, and what it does
                        visible: talk.count === 0
                        anchors.centerIn: parent
                        width: parent.width - 20
                        spacing: 14
                        NoxCat { zoom: 4; anchors.horizontalCenter: parent.horizontalCenter }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: "Ask NOX for something. It works in a folder of its own (or the folder of what you send it) and asks before it changes anything."
                            color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        }
                    }
                }

                // its question, when it asks one
                Rectangle {
                    visible: Nox.asks.length > 0
                    Layout.fillWidth: true
                    implicitHeight: askCol.implicitHeight + 12
                    color: "transparent"
                    border.width: 1; border.color: Theme.amber
                    radius: Math.min(Theme.radius, 8)
                    Column {
                        id: askCol
                        x: 6; y: 6; width: parent.width - 12
                        spacing: 4
                        Text {
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                            width: parent.width; wrapMode: Text.Wrap
                            text: Nox.asks.length ? Nox.asks[0].question : ""
                            color: Theme.amber; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                        }
                        Flow {
                            width: parent.width; spacing: 4
                            Repeater {
                                model: Nox.asks.length ? Nox.asks[0].options : []
                                Btn { required property var modelData; label: String(modelData); fontSize: 10; onClicked: Nox.answer(Nox.asks[0].id, String(modelData)) }
                            }
                        }
                    }
                }

                // what the next message carries
                Flow {
                    visible: Nox.attachments.length > 0
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: Nox.attachments
                        Rectangle {
                            required property var modelData
                            implicitWidth: chip.implicitWidth + 22; implicitHeight: chip.implicitHeight + 6
                            color: "transparent"; border.width: 1; border.color: Theme.accent
                            radius: Math.min(Theme.radius, 4)
                            Text {
                                id: chip
                                x: 6; anchors.verticalCenter: parent.verticalCenter
                                text: (parent.modelData.path ? "" : "“") + parent.modelData.name + (parent.modelData.path ? "" : "”")
                                color: Theme.accent; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                            }
                            Text {
                                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter
                                text: "×"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: Nox.detach(parent.parent.modelData.name) }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignBottom
                        implicitHeight: Math.min(140, Math.max(36, field.implicitHeight + 14))
                        color: Theme.bgAlt
                        border.width: 1; border.color: field.activeFocus ? Theme.accent : Theme.line
                        radius: Math.min(Theme.radius, 8)
                        Flickable {
                            anchors.fill: parent; anchors.margins: 7
                            contentHeight: field.implicitHeight
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            TextEdit {
                                id: field
                                width: parent.width
                                wrapMode: TextEdit.Wrap
                                color: Theme.fg
                                selectionColor: Theme.accent
                                selectedTextColor: Theme.onAccent
                                font.family: Theme.font
                                font.pixelSize: Theme.fontNormal
                                focus: true
                                Keys.onPressed: ev => {
                                    if ((ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) && !(ev.modifiers & Qt.ShiftModifier)) {
                                        root.submit(); ev.accepted = true
                                    }
                                }
                                Text {
                                    visible: field.text === ""
                                    text: Nox.asks.length ? "Your answer…" : "Write to NOX…  (Shift+Enter: a new line)"
                                    color: Theme.fgFaint; font: field.font
                                }
                            }
                        }
                    }
                    NoxCat { zoom: 2; visible: talk.count > 0; Layout.alignment: Qt.AlignBottom }   // beside the field once you talk
                }
            }

            Rectangle { Layout.fillHeight: true; width: 1; color: Theme.lineDim }

            // ------------------------------------------------------------ its work, three ways
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6
                Txt { text: Theme.say("TASKS"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                NoxNetwork { Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: 3 }
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.lineDim }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 2
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                        spacing: 4
                        Txt { text: Theme.say("FILES"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                        NoxFiles { Layout.fillWidth: true; Layout.fillHeight: true }
                    }
                    Rectangle { Layout.fillHeight: true; width: 1; color: Theme.lineDim }
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                        spacing: 4
                        Txt { text: Theme.say("FLOW"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                        NoxFlow { Layout.fillWidth: true; Layout.fillHeight: true }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- what it wants to run
        Rectangle {
            readonly property var pending: Nox.approvals.length ? Nox.approvals[0] : null
            visible: pending !== null
            Layout.fillWidth: true
            implicitHeight: 40
            color: Theme.bgRaised
            border.width: 1; border.color: Theme.amber
            radius: Math.min(Theme.radius, 8)
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6
                spacing: 8
                Text {
                    text: "NOX wants to"
                    color: Theme.amber; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                }
                Text {
                    Layout.fillWidth: true
                    text: Nox.describe(parent.parent.pending)
                    color: Theme.fg; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                    elide: Text.ElideMiddle
                }
                Text {
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    visible: Nox.approvals.length > 1
                    text: "+" + (Nox.approvals.length - 1)
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
                Btn { label: "DENY"; danger: true; fontSize: 10; onClicked: Nox.approve(parent.parent.pending.id, "deny", field.text.trim()) }
                Btn { label: "ONCE"; fontSize: 10; onClicked: Nox.approve(parent.parent.pending.id, "once", "") }
                Btn { label: "ALWAYS HERE"; fontSize: 10; onClicked: Nox.approve(parent.parent.pending.id, "always", "") }
            }
        }
    }

    // Enter: an answer to its question, or the next message
    function submit() {
        const t = field.text.trim()
        if (Nox.asks.length > 0) {
            if (t === "") return
            Nox.answer(Nox.asks[0].id, t)
        } else {
            if (t === "" && Nox.attachments.length === 0) return
            Nox.send(t)
        }
        field.text = ""
    }
}
