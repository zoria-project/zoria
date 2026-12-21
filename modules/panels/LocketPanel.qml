// LocketPanel.qml — LOCKET, the passwords and the keys (PRESETS D43; services/Locket.qml, scripts/locket.sh). The user's
// picks: the Secret Service (KWallet, gnome-keyring, KeePassXC serving it); read, copy, add, change and generate.
// PASSWORDS: the entries on the left, the one chosen on the right. A password is never shown: COPY puts it on the
// clipboard, marked sensitive (no clipboard history keeps it) and taken off again after a while; the ring counts down.
// SHARDS: the keys of ssh-agent, ~/.ssh and gpg, each a crystal drawn from its fingerprint, with how long it is valid.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "locket"
    defaultWidth: 860
    defaultHeight: 600
    minWidth: 620
    minHeight: 420

    readonly property int tab: Locket.page === "shards" ? 1 : 0     // the tab and the entry shown live in Locket: they outlast
    readonly property string sel: Locket.chosen                     // the panel, and the IPC (tests) can set them
    property bool adding: false
    property bool setting: false              // typing a new password for the entry shown
    readonly property var shown: Locket.items.find(i => i.path === root.sel) || null

    subtitle: tab === 1 ? "public data only: fingerprints and validity"
            : !Locket.service ? "no Secret Service answered (KWallet, gnome-keyring or KeePassXC)"
            : Locket.items.length + " entries · " + Locket.collections.filter(c => c.locked).length + " locked"
    headerExtra: [
        Btn { label: "PASSWORDS"; flat: true; fontSize: 10; active: root.tab === 0; onClicked: Locket.page = "passwords" },
        Btn { label: "SHARDS"; flat: true; fontSize: 10; active: root.tab === 1; onClicked: { Locket.page = "shards"; Locket.refreshKey() } },
        Btn { label: "LOCK"; flat: true; fontSize: 10; visible: root.tab === 0 && Locket.service; onClicked: Locket.lockAll() }
    ]
    onVisibleChanged: if (visible) { Locket.refresh(); if (tab === 1) Locket.refreshShards() }

    function when(ms) { return ms > 0 ? Qt.formatDate(new Date(ms), "d MMM yyyy") : "" }
    function sectionOf(i) { return i.group === "zoria-locket" ? "LOCKET" : i.group || Locket.collectionLabel(i.collection) || "keyring" }
    // the list: a heading for each group, then its entries
    readonly property var rows: {
        const found = Locket.find(search.text).slice().sort((a, b) => sectionOf(a).localeCompare(sectionOf(b)) || a.label.localeCompare(b.label))
        const out = []
        let last = null
        for (const i of found) {
            const s = sectionOf(i)
            if (s !== last) { out.push({ heading: s }); last = s }
            out.push({ entry: i })
        }
        return out
    }
    function choose(i) { Locket.chosen = i.path; adding = false; setting = false; newPw.text = "" }

    // ================================================================== PASSWORDS
    RowLayout {
        anchors.fill: parent
        spacing: 10
        visible: root.tab === 0

        ColumnLayout {
            Layout.preferredWidth: 270
            Layout.fillHeight: true
            spacing: 6
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 28
                color: Theme.bgAlt
                border.width: 1; border.color: search.activeFocus ? Theme.accent : Theme.line
                radius: Math.min(Theme.radius, 6)
                TextInput {
                    id: search
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    clip: true
                    Text { visible: parent.text === ""; text: "search names, logins, sites"; color: Theme.fgFaint; font: parent.font; anchors.verticalCenter: parent.verticalCenter }
                    Keys.onReturnPressed: { const e = root.rows.find(r => r.entry); if (e) { root.choose(e.entry); Locket.copy(e.entry) } }
                }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.rows
                boundsBehavior: Flickable.StopAtBounds
                delegate: Item {
                    id: row
                    required property var modelData
                    readonly property var entry: modelData.entry || null
                    width: ListView.view.width
                    height: entry ? 26 : 24
                    Text {
                        visible: !row.entry
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 3
                        text: Theme.say(String(row.modelData.heading || "").toUpperCase())
                        color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1; font.bold: true
                    }
                    Rectangle {
                        visible: !!row.entry
                        anchors.fill: parent
                        color: row.entry && row.entry.path === root.sel ? Theme.bgAlt : (hover.containsMouse ? Theme.alpha(Theme.fg, 0.05) : "transparent")
                        border.width: row.entry && row.entry.path === root.sel ? 1 : 0; border.color: Theme.line
                        radius: Math.min(Theme.radius, 6)
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            spacing: 6
                            Text { text: Theme.g(row.entry && row.entry.locked ? 0xF033E : 0xF0306); color: row.entry && row.entry.path === root.sel ? Theme.accent : Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                            Text { Layout.fillWidth: true; text: row.entry ? row.entry.label : ""; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                            Text { text: row.entry ? row.entry.user : ""; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1; elide: Text.ElideRight; Layout.maximumWidth: 90 }
                        }
                        MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; onClicked: root.choose(row.entry); onDoubleClicked: Locket.copy(row.entry) }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: root.rows.length === 0
                    text: Locket.loading ? "reading the keyring…" : !Locket.service ? "no keyring answered" : search.text !== "" ? "nothing like that" : "the keyring is empty"
                    color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
            }
            Btn { Layout.fillWidth: true; label: "ADD AN ENTRY"; fontSize: 10; enabled: Locket.service; onClicked: { root.adding = true; Locket.chosen = ""; if (root.fields.name) root.fields.name.forceActiveFocus() } }
        }

        Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: Theme.lineDim }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // ------------------------------------------------ the entry shown
            ColumnLayout {
                visible: !root.adding && root.shown !== null
                Layout.fillWidth: true
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    text: root.shown ? root.shown.label : ""
                    color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontLarge + 4
                    elide: Text.ElideRight
                }
                Text {
                    text: root.shown ? ["keyring " + Locket.collectionLabel(root.shown.collection), root.shown.modified ? "changed " + root.when(root.shown.modified) : "",
                                        root.shown.locked ? "locked: the first copy asks the keyring for its password" : ""].filter(s => s).join("  ·  ") : ""
                    color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: 10; rowSpacing: 8
                    Text { text: Theme.say("LOGIN"); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                    Text { Layout.fillWidth: true; text: root.shown && root.shown.user ? root.shown.user : "—"; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal; elide: Text.ElideRight }
                    Btn { label: "COPY"; flat: true; fontSize: 10; enabled: !!(root.shown && root.shown.user); onClicked: Locket.copyUser(root.shown) }

                    Text { text: Theme.say("PASSWORD"); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                    Text { Layout.fillWidth: true; text: "•  •  •  •  •  •  •  •"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    Btn { label: "COPY"; active: true; fontSize: 10; onClicked: Locket.copy(root.shown) }

                    Text { text: Theme.say("SITE"); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                    Text { Layout.fillWidth: true; text: root.shown && root.shown.site ? root.shown.site : "—"; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal; elide: Text.ElideMiddle }
                    Btn {
                        label: "OPEN"; flat: true; fontSize: 10
                        enabled: !!(root.shown && /^https?:\/\//.test(root.shown.site))
                        onClicked: Quickshell.execDetached(["xdg-open", root.shown.site])
                    }
                }
                RowLayout {
                    spacing: 6
                    Btn {
                        label: "NEW PASSWORD"; flat: true; fontSize: 10; confirm: true; confirmLabel: "REPLACE IT?"
                        onClicked: Locket.generate(root.shown.label, root.shown.collection, root.shown.attrs)
                    }
                    Btn { label: root.setting ? "CANCEL" : "TYPE ONE"; flat: true; fontSize: 10; onClicked: { root.setting = !root.setting; newPw.text = ""; if (root.setting) newPw.forceActiveFocus() } }
                }
                RowLayout {
                    visible: root.setting
                    Layout.fillWidth: true
                    spacing: 6
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        color: Theme.bgAlt
                        border.width: 1; border.color: newPw.activeFocus ? Theme.accent : Theme.line
                        radius: Math.min(Theme.radius, 6)
                        TextInput {
                            id: newPw
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            verticalAlignment: TextInput.AlignVCenter
                            echoMode: TextInput.Password
                            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                            clip: true
                            Text { visible: parent.text === ""; text: "the new password"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                            Keys.onReturnPressed: saveTyped.activate()          // asks REPLACE IT? first, as the click does
                        }
                    }
                    Btn {
                        id: saveTyped
                        label: "SAVE"; fontSize: 10; confirm: true; confirmLabel: "REPLACE IT?"
                        onClicked: { if (Locket.store(root.shown.label, root.shown.collection, root.shown.attrs, newPw.text)) { newPw.text = ""; root.setting = false } }
                    }
                }
            }

            // ------------------------------------------------ a new entry
            ColumnLayout {
                visible: root.adding
                Layout.fillWidth: true
                spacing: 8
                Text { text: "A new entry"; color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontLarge + 4 }
                Repeater {
                    model: [{ id: "name", label: "NAME", hint: "what it is for" }, { id: "user", label: "LOGIN", hint: "optional" }, { id: "site", label: "SITE", hint: "https://… (optional)" }]
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10
                        Text { Layout.preferredWidth: 80; text: Theme.say(modelData.label); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 28
                            color: Theme.bgAlt
                            border.width: 1; border.color: field.activeFocus ? Theme.accent : Theme.line
                            radius: Math.min(Theme.radius, 6)
                            TextInput {
                                id: field
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                                clip: true
                                Component.onCompleted: root.fields = Object.assign({}, root.fields, { [modelData.id]: field })   // a new object, so newName and the rest follow
                                Text { visible: parent.text === ""; text: modelData.hint; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text { Layout.preferredWidth: 80; text: Theme.say("PASSWORD"); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        color: Theme.bgAlt
                        border.width: 1; border.color: addPw.activeFocus ? Theme.accent : Theme.line
                        radius: Math.min(Theme.radius, 6)
                        TextInput {
                            id: addPw
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            verticalAlignment: TextInput.AlignVCenter
                            echoMode: TextInput.Password
                            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                            clip: true
                            Text { visible: parent.text === ""; text: "type one, or let GENERATE make it"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                        }
                    }
                }
                RowLayout {
                    spacing: 6
                    Btn {
                        label: "SAVE"; fontSize: 10
                        enabled: root.newName !== "" && addPw.text !== ""
                        onClicked: {
                            if (Locket.store(root.newName, "", Locket.entryAttrs(root.newName, root.newUser, root.newSite), addPw.text)) { addPw.text = ""; root.finishAdding() }
                        }
                    }
                    Btn {
                        label: "GENERATE"; fontSize: 10; active: true
                        enabled: root.newName !== ""
                        onClicked: { addPw.text = ""; Locket.generate(root.newName, "", Locket.entryAttrs(root.newName, root.newUser, root.newSite)); root.finishAdding() }
                    }
                    Btn { label: "CANCEL"; flat: true; fontSize: 10; onClicked: { addPw.text = ""; root.adding = false } }
                }
                Text {
                    text: "GENERATE makes " + Config.locketLength + " characters (" + (Config.locketSymbols ? "letters, digits, symbols" : "letters and digits") + ") from the kernel's randomness, saves them and copies them"
                    color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    Layout.fillWidth: true; wrapMode: Text.Wrap
                }
            }

            Text {
                visible: !root.adding && root.shown === null
                Layout.fillWidth: true
                text: Locket.service ? "Choose an entry. Enter in the search copies the first password; a double click copies one." : "LOCKET reads the Secret Service: KWallet, gnome-keyring, or KeePassXC with its Secret Service integration on."
                color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
            }

            Item { Layout.fillHeight: true }

            // ------------------------------------------------ what is on the clipboard
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                visible: Locket.holding || Locket.asking
                color: "transparent"
                border.width: 1; border.color: Theme.line
                radius: Math.min(Theme.radius, 6)
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6
                    spacing: 10
                    Canvas {
                        id: ring
                        implicitWidth: 22; implicitHeight: 22
                        property real part: 1
                        onPartChanged: requestPaint()
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.reset()
                            ctx.lineWidth = 2
                            ctx.strokeStyle = Theme.line
                            ctx.beginPath(); ctx.arc(11, 11, 9, 0, 2 * Math.PI); ctx.stroke()
                            ctx.strokeStyle = Theme.accent
                            ctx.beginPath(); ctx.arc(11, 11, 9, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * part); ctx.stroke()
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: Locket.asking ? "asking the keyring…" : Locket.heldLabel + " · on the clipboard, not in its history"
                        color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: Locket.holding
                        text: "gone in " + root.secsLeft + " s"
                        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    }
                    Btn { visible: Locket.holding; label: "CLEAR NOW"; flat: true; fontSize: 10; onClicked: Locket.clearNow() }
                }
            }
            Text {
                visible: Locket.status !== ""
                text: Locket.status
                color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
            }
        }
    }

    property var fields: ({})
    readonly property string newName: fields.name ? fields.name.text.trim() : ""
    readonly property string newUser: fields.user ? fields.user.text.trim() : ""
    readonly property string newSite: fields.site ? fields.site.text.trim() : ""
    function finishAdding() {
        for (const k of Object.keys(fields)) fields[k].text = ""
        adding = false
    }
    property int secsLeft: 0
    Timer {
        running: Locket.holding && root.visible
        interval: 250; repeat: true; triggeredOnStart: true
        onTriggered: {
            const left = Math.max(0, Locket.heldUntil - Date.now())
            root.secsLeft = Math.ceil(left / 1000)
            ring.part = Locket.clearSecs > 0 ? left / (Locket.clearSecs * 1000) : 0
        }
    }

    // ================================================================== SHARDS
    Flickable {
        anchors.fill: parent
        visible: root.tab === 1
        contentHeight: shards.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        // one scale for every key's validity: from the oldest key to a year from now (or the furthest expiry)
        readonly property double t0: Math.min(Date.now() - 365 * 86400000, ...Locket.gpg.map(k => k.created * 1000))
        readonly property double t1: Math.max(Date.now() + 365 * 86400000, ...Locket.gpg.reduce((all, k) => all.concat([k], k.subs), []).map(k => k.expires * 1000))
        function at(ms, w) { return (ms - t0) / Math.max(1, t1 - t0) * w }
        id: shardView

        Column {
            id: shards
            width: parent.width

            // ---- the last signature check: who signed, drawn as that key's shard (the same key is the same crystal
            // wherever it shows, so a signer you know is recognised at a glance; ROADMAP 21)
            Column {
                width: parent.width
                visible: Locket.checked.length > 0
                spacing: 6
                RowLayout {
                    width: parent.width
                    Text { Layout.fillWidth: true; text: "SIGNATURE CHECKED"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true }
                    Btn { label: "CLEAR"; flat: true; fontSize: 10; onClicked: Locket.checked = [] }
                }
                Repeater {
                    model: Locket.checked
                    Rectangle {
                        id: chk
                        required property var modelData
                        readonly property bool good: modelData.state === "good"
                        readonly property bool known: Locket.gpg.some(k => k.fp === modelData.fp)
                        width: parent.width
                        implicitHeight: chkRow.implicitHeight + 16
                        color: "transparent"
                        border.width: 1; border.color: good ? Theme.lineDim : Theme.critical
                        radius: Math.min(Theme.radius, 6)
                        RowLayout {
                            id: chkRow
                            x: 10; y: 8
                            width: parent.width - 20
                            spacing: 12
                            LocketShard {
                                visible: chk.modelData.fp !== ""
                                fp: chk.modelData.fp
                                ink: chk.good ? Theme.accent : Theme.critical
                                Layout.preferredWidth: 48; Layout.preferredHeight: 56
                            }
                            Column {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    width: parent.width; elide: Text.ElideMiddle
                                    text: String(chk.modelData.file).split("/").pop() + "  ·  " + ({ good: "the signature matches", bad: "THE SIGNATURE DOES NOT MATCH", expired: "signed, but expired",
                                        revoked: "SIGNED WITH A REVOKED KEY", unknown: "signed with a key that is not here", none: "not signed" })[chk.modelData.state]
                                    color: chk.good ? Theme.fg : Theme.critical; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true
                                }
                                Text {
                                    visible: text !== ""
                                    width: parent.width; elide: Text.ElideRight
                                    text: chk.modelData.signer + (chk.modelData.trust ? "  ·  trust: " + chk.modelData.trust : "")
                                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                }
                                Text {
                                    visible: chk.modelData.fp !== ""
                                    width: parent.width; elide: Text.ElideRight
                                    text: String(chk.modelData.fp).replace(/(.{4})/g, "$1 ").trim() + (chk.known ? "" : "  ·  not among your keys")
                                    color: Theme.fgFaint; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                                }
                                Text {
                                    visible: !chk.good                      // a match needs no second sentence
                                    width: parent.width; wrapMode: Text.Wrap
                                    text: chk.modelData.note
                                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                }
                            }
                        }
                    }
                }
            }

            // ---- LOCKET's own key, and who else a file is locked for (ROADMAP 21; scripts/locket-files.sh)
            Rectangle {
                width: parent.width
                implicitHeight: keyBox.implicitHeight + 20
                color: "transparent"
                border.width: 1; border.color: Locket.lockFor.length > 0 ? Theme.accent : Theme.lineDim
                radius: Math.min(Theme.radius, 6)
                Column {
                    id: keyBox
                    x: 10; y: 10
                    width: parent.width - 20
                    spacing: 6
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        width: parent.width; wrapMode: Text.Wrap
                        color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        text: Locket.lockFor.length > 0
                            ? "Lock " + Locket.lockFor.map(p => String(p).split("/").pop()).join(", ") + " for: yourself, always"
                              + (Locket.recipients.length === 0 ? ". No one else's key is here yet: import one." : ", and whoever you pick:")
                            : Locket.ownKey ? "LOCKET's key locks and signs your files (a right click on a file): " + Locket.ownKey.fp.replace(/(.{4})/g, "$1 ").trim()
                            : "LOCKET has no key of its own yet. Files are locked and signed with it; gpg makes it and asks for its passphrase."
                    }
                    Flow {
                        width: parent.width
                        spacing: 6
                        visible: Locket.lockFor.length > 0
                        Repeater {
                            model: Locket.recipients
                            Btn {
                                required property var modelData
                                fontSize: 10
                                label: modelData.uid
                                active: !!Locket.picked[modelData.fp]
                                onClicked: Locket.toggleChosen(modelData.fp)
                            }
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: 6
                        Btn { visible: !Locket.ownKey; label: "MAKE LOCKET'S KEY"; active: true; fontSize: 10; onClicked: Locket.makeKey() }
                        Btn { visible: Locket.lockFor.length > 0; enabled: !!Locket.ownKey; label: "LOCK"; active: true; fontSize: 10; onClicked: Locket.lockForChosen() }
                        Btn { visible: Locket.lockFor.length > 0; label: "CANCEL"; flat: true; fontSize: 10; onClicked: Locket.lockFor = [] }
                        Btn { label: "IMPORT A KEY FROM THE CLIPBOARD"; flat: true; fontSize: 10; onClicked: Locket.importClipboard() }
                    }
                    Text {
                        visible: Locket.fileNote !== ""
                        width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight
                        color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        text: Locket.fileNote
                    }
                }
            }
            spacing: 10

            Repeater {
                model: Locket.expiring
                Text {
                    required property var modelData
                    text: modelData.who + ": the " + modelData.part + (modelData.days < 0 ? " expired " + (-modelData.days) + " days ago" : modelData.days === 0 ? " expires today" : " expires in " + modelData.days + " days")
                    color: modelData.days < 0 ? Theme.fgDim : Theme.critical
                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
            }

            Text { text: "SSH"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                visible: Locket.agentState === 2 || (Locket.ssh.length === 0 && !Locket.shardsLoading)
                text: Locket.agentState === 2 ? "no ssh-agent answered" + (Locket.ssh.length ? "; the keys below are files" : "") : "no SSH keys: none in ~/.ssh, none in the agent"
                color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
            }
            Flow {
                width: parent.width
                spacing: 10
                Repeater {
                    model: Locket.ssh
                    Rectangle {
                        required property var modelData
                        width: 300; height: 76
                        color: "transparent"
                        border.width: 1; border.color: Theme.line
                        radius: Math.min(Theme.radius, 6)
                        RowLayout {
                            anchors.fill: parent; anchors.margins: 10
                            spacing: 10
                            LocketShard { fp: modelData.fp; ink: modelData.inAgent ? Theme.accent : Theme.fgDim; Layout.preferredWidth: 40; Layout.preferredHeight: 52 }
                            Column {
                                Layout.fillWidth: true
                                spacing: 1
                                Text { width: parent.width; text: modelData.name; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                                Text { width: parent.width; text: modelData.type.toLowerCase() + " " + modelData.bits + (modelData.comment && modelData.comment !== modelData.name ? " · " + modelData.comment : ""); color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1; elide: Text.ElideRight }
                                Text { width: parent.width; text: modelData.fp; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2; elide: Text.ElideMiddle }
                                Text {
                                    text: Theme.say(modelData.inAgent ? "IN THE AGENT" : modelData.file === "public" ? "PUBLIC KEY ONLY" : "NOT LOADED")
                                    color: modelData.inAgent ? Theme.accent : Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2
                                }
                            }
                        }
                    }
                }
            }

            Text { text: "GPG"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true }
            Text {
                visible: Locket.gpg.length === 0 && !Locket.shardsLoading
                text: "no GPG keys"
                color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
            }
            Repeater {
                model: Locket.gpg
                Column {
                    id: gk
                    required property var modelData
                    width: shards.width
                    spacing: 4
                    RowLayout {
                        width: parent.width
                        spacing: 10
                        LocketShard { fp: gk.modelData.fp; ink: gk.modelData.secret === "+" ? Theme.accent : Theme.fgDim; Layout.preferredWidth: 32; Layout.preferredHeight: 42 }
                        Column {
                            Layout.fillWidth: true
                            Text { width: parent.width; text: gk.modelData.uid || gk.modelData.keyid; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                            Text { width: parent.width; text: gk.modelData.fp.replace(/(.{4})(?=.)/g, "$1 "); color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2; elide: Text.ElideRight }
                            Text {
                                text: [gk.modelData.algo, gk.modelData.secret === "+" ? "secret key here" : gk.modelData.secret === ">" ? "secret key on a card" : "public key only",
                                       gk.modelData.validity === "r" ? "revoked" : ""].filter(s => s).join(" · ")
                                color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                            }
                        }
                    }
                    Repeater {
                        model: [gk.modelData].concat(gk.modelData.subs)
                        RowLayout {
                            id: part
                            required property var modelData
                            required property int index
                            width: parent.width
                            spacing: 10
                            Text {
                                Layout.preferredWidth: 150
                                text: (part.index === 0 ? "primary · " : "└ ") + (Locket.capsName(part.modelData.caps) || "—")
                                color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1; elide: Text.ElideRight
                            }
                            Item {
                                id: track
                                Layout.fillWidth: true
                                implicitHeight: 12
                                readonly property double ends: part.modelData.expires ? part.modelData.expires * 1000 : shardView.t1
                                readonly property bool gone: part.modelData.expires > 0 && part.modelData.expires * 1000 < Date.now()
                                readonly property bool soon: !gone && part.modelData.expires > 0 && (part.modelData.expires * 1000 - Date.now()) < Config.locketWarnDays * 86400000
                                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 8; color: Theme.bgAlt; radius: 2 }
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: shardView.at(part.modelData.created * 1000, track.width)
                                    width: Math.max(2, shardView.at(track.ends, track.width) - x)
                                    height: 8; radius: 2
                                    color: track.gone ? Theme.fgFaint : track.soon ? Theme.critical : part.modelData.expires ? Theme.line : Theme.alpha(Theme.line, 0.6)
                                }
                                Rectangle { x: shardView.at(Date.now(), track.width); width: 1; height: parent.height; color: Theme.fg }
                            }
                            Text {
                                Layout.preferredWidth: 110
                                text: part.modelData.expires ? (track.gone ? "expired " : "until ") + root.when(part.modelData.expires * 1000) : "no expiry"
                                color: track.soon ? Theme.critical : Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                            }
                        }
                    }
                }
            }
        }
    }
}
