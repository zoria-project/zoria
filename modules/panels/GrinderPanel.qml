// GrinderPanel.qml — GRINDER: write a loop, or a whole song. Sections (the groundwork and its variations), the song's
// order, a step grid with a small mixer, the script and the transport in one window.
// The script is the one truth (the language lives in tools/helper/grinder.cpp): the grid, the mixer, the song strip and the
// buttons all write lines into it, and everything drawn is what the engine makes of it (services/Grinder.qml:
// revish-helper grinder grid), so euclid() and rand() patterns, fills and inherited patterns show exactly as they sound.
//   ^S save   ^Return save and play   grid: click a hit · Shift+click an accent · right-click a fill for this bar
//   song strip: click a part to edit its section · right-click to take it out
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar   // ListRow

FloatingPanel {
    id: root
    key: "beat"
    defaultWidth: 1040
    defaultHeight: 640
    minWidth: 780
    minHeight: 460

    property string draft: Grinder.text
    readonly property bool dirty: draft !== Grinder.text
    Binding { target: Grinder; property: "dirty"; value: root.dirty }

    subtitle: (Grinder.file === "" ? "no script yet" : Grinder.short(Grinder.file))
        + (Grinder.isSong ? "  ·  song " + Grinder.clock(Grinder.song ? Grinder.song.songSeconds : 0) + " · " + Grinder.order.length + " parts"
                          : "  ·  " + Grinder.bpm + " bpm · " + Grinder.bars + " bars")
        + (root.dirty ? "  ·  unsaved" : "")

    headerExtra: [
        Btn { label: Grinder.running ? "■ STOP" : "▶ PLAY"; fontSize: 10; active: Grinder.running
              onClicked: { if (root.dirty) Grinder.save(root.draft); Grinder.toggle() } },
        Btn { label: "SAVE"; fontSize: 10; enabled: root.dirty; onClicked: Grinder.save(root.draft) },
        Btn { label: "WAV"; fontSize: 10; enabled: Grinder.file !== ""; onClicked: { if (root.dirty) Grinder.save(root.draft); Grinder.render() } },
        Btn { label: "STEMS"; fontSize: 10; enabled: Grinder.file !== ""; onClicked: { if (root.dirty) Grinder.save(root.draft); Grinder.stems() } }
    ]

    // assigning draft breaks its binding on purpose; this keeps file switches working
    Connections {
        target: Grinder
        function onTextChanged() { root.draft = Grinder.text }
        function onFileChanged() { root.si = 0; root.bar = 0 }
    }

    // ---- what is shown: a section (0 = the groundwork) and one of its bars
    property int si: 0
    readonly property var sec: Grinder.sectionAt(si)
    readonly property int secSteps: sec ? sec.steps : 16
    readonly property int secBars: sec ? sec.bars : 4
    readonly property var secRows: sec ? sec.rows : []
    readonly property string secName: sec ? (sec.name || "main") : "main"
    property int bar: 0
    property bool follow: true                // while playing, show the section and bar that sound
    readonly property int shownBar: Math.max(0, Math.min(bar, secBars - 1))
    function show(i) { si = Math.max(0, Math.min(i, Grinder.sections.length - 1)); bar = 0; follow = false }

    // ---- the playhead
    property real now: Date.now()
    Timer { running: root.visible && Grinder.running; interval: 33; repeat: true; onTriggered: root.now = Date.now() }
    readonly property var tick: Grinder.running ? Grinder.playing(now) : null
    readonly property int playSection: tick ? Grinder.sectionIndex(tick.name) : -1
    readonly property int playIndex: tick && Grinder.mode === "song" ? tick.index : -1
    readonly property int playBar: tick ? tick.bar : -1
    readonly property int playStep: tick ? Math.max(0, Math.min(secSteps - 1, Math.floor((now - tick.at) / (tick.ms / secSteps)))) : -1
    readonly property real playFraction: tick ? Math.max(0, Math.min(1, (tick.bar + (now - tick.at) / tick.ms) / tick.bars)) : 0
    onTickChanged: if (follow && tick) { si = playSection; bar = tick.bar }

    // ---- edits
    function edit(fn) {
        draft = fn(draft)
        Grinder.save(draft)          // saving is what makes the playing loop take it in (at the next bar)
    }
    // grid, mixer and song edits work from the saved script's line numbers: unsaved typing is saved first, and they
    // wait for the engine's view of it
    function gridEdit(fn) {
        if (dirty) Grinder.save(draft)
        Grinder.whenFresh(() => root.edit(fn))
    }
    function insert(line) {
        const cursor = editor.cursorPosition
        const before = draft.slice(0, cursor)
        const after = draft.slice(cursor)
        const nl = before.endsWith("\n") || before === "" ? "" : "\n"
        draft = before + nl + line + "\n" + after
        editor.cursorPosition = cursor + nl.length + line.length + 1
        editor.forceActiveFocus()
    }
    function goToLine(n) {
        const lines = draft.split("\n")
        let pos = 0
        for (let i = 0; i < Math.min(n - 1, lines.length); i++) pos += lines[i].length + 1
        editor.cursorPosition = pos
        editor.forceActiveFocus()
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, (n - 3) * root.lineH))
    }
    function setHere(key, value) { gridEdit(t => Grinder.setBlockValue(t, root.si, key, value)) }
    property var taps: []
    function tap() {
        const t = Date.now()
        taps = (taps.length && t - taps[taps.length - 1] > 2000 ? [] : taps).concat([t]).slice(-6)
        if (taps.length < 3) return
        setHere("bpm", Math.max(20, Math.min(1200, Math.round(60000 * (taps.length - 1) / (taps[taps.length - 1] - taps[0])))))
    }
    readonly property real lineH: editor.lineCount > 0 ? editor.contentHeight / editor.lineCount : 16
    readonly property var errorLines: Grinder.errors.map(e => e.line)
    property bool showLog: false
    property int pick: -1                     // the part of the song strip last clicked

    component Label: Txt { color: Theme.fgFaint; font.pixelSize: 10; font.bold: true }
    // a value of this section: bright when the section sets it, dim when it inherits the groundwork's
    component Own: Txt {
        property string key: ""
        color: root.si === 0 || (root.sec && root.sec.own.indexOf(key) >= 0) ? Theme.fg : Theme.fgFaint
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // ------------------------------------------------------------- scripts + building blocks
        ColumnLayout {
            Layout.preferredWidth: 184
            Layout.maximumWidth: 184
            Layout.fillHeight: true
            spacing: 4

            Label { text: "SCRIPTS" }
            Box {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(130, 4 + Math.max(1, Grinder.files.length) * 22)
                color: Theme.bgAlt
                border.color: Theme.lineDim
                Flickable {
                    anchors.fill: parent
                    anchors.margins: 1
                    contentHeight: scripts.implicitHeight
                    clip: true
                    Column {
                        id: scripts
                        width: parent.width
                        Repeater {
                            model: Grinder.files
                            ListRow {
                                required property var modelData
                                width: scripts.width
                                text: String(modelData).split("/").pop()
                                current: Grinder.file === modelData
                                onClicked: Grinder.open(modelData)
                            }
                        }
                    }
                }
                Txt {
                    anchors.centerIn: parent
                    visible: Grinder.files.length === 0
                    text: "none yet: name one below"
                    color: Theme.fgFaint
                    font.pixelSize: 10
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 22
                    color: Theme.bgAlt
                    border.width: 1
                    border.color: nameField.activeFocus ? Theme.line : Theme.lineDim
                    TextInput {
                        id: nameField
                        anchors.fill: parent
                        anchors.margins: 4
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.fg
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        selectByMouse: true
                        clip: true
                        onAccepted: { Grinder.create(text); text = "" }
                        Txt {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: nameField.text === "" && !nameField.activeFocus
                            text: "new-song"
                            color: Theme.fgFaint
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                }
                Btn { label: "NEW"; fontSize: 10; onClicked: { Grinder.create(nameField.text); nameField.text = "" } }
            }

            Label { text: "ADD AT THE CURSOR"; Layout.topMargin: 4 }
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: blocks.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                GridLayout {
                    id: blocks
                    width: parent.width
                    columns: 2
                    columnSpacing: 3
                    rowSpacing: 3
                    Repeater {
                        model: [
                            { label: "KICK", line: "inst kick  kick  tune=52 bend=8 decay=0.16 drive=12 click=0.35" },
                            { label: "SNARE", line: "inst snare snare decay=0.12 tone=0.5 drive=3" },
                            { label: "HAT", line: "inst hat   hat   decay=0.035 tone=0.9" },
                            { label: "CLAP", line: "inst clap  clap  decay=0.2" },
                            { label: "BASS", line: "inst bass  bass  wave=saw note=E1 decay=0.18 cutoff=700 drive=6" },
                            { label: "STAB", line: "inst zap   tone  wave=square note=E4 decay=0.08 cutoff=5000 drive=2" },
                            { label: "PAD", line: "inst pad   pad   wave=saw note=E3+G3+B3 attack=0.3 release=1.2 cutoff=1800 gain=0.5" },
                            { label: "NOISE", line: "inst noise noise decay=0.3 cutoff=6000" },
                            { label: "SAMPLE", line: "inst amen  sample path=~/Music/samples/break.wav gain=1 pitch=1" },
                            { label: "PATTERN", line: "pat kick  x...x...x...x..." },
                            { label: "BAR FILL", line: "pat kick 4 xxxxxxxxxxxxxxxx" },
                            { label: "EUCLID", line: "pat hat   euclid(11,16) gain=0.45" },
                            { label: "RANDOM", line: "pat noise rand(0.3) gain=0.4" },
                            { label: "NOTES", line: "pat bass  x..x..x...x..... notes=E1,E1,G1,A1" },
                            { label: "CHORDS", line: "pat pad   x............... len=16 notes=E3+G3+B3,C3+E3+G3,D3+F#3+A3,B2+D3+F#3" },
                            { label: "CHOP", line: "chop amen 32 mode=rand rev=0.2 stut=0.25 pitch=0.2" },
                            { label: "FX", line: "fx kick   drive=4" },
                            { label: "MASTER", line: "fx master drive=1.6 limit=1 gain=0.92" },
                            { label: "FILTER RISE", line: "fx master lowpass=400>9000" },
                            { label: "FADE OUT", line: "fx master gain=0.92>0" },
                            { label: "MUTE", line: "mute kick" },
                            { label: "SWING", line: "swing 0.15" },
                            { label: "SECTION", line: "section drop" },
                            { label: "SONG", line: "song intro drop x2 break drop outro" }
                        ]
                        Btn {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            label: "+ " + modelData.label
                            fontSize: 10
                            onClicked: root.insert(modelData.line)
                        }
                    }
                }
            }
        }

        // ------------------------------------------------------------- song, sections, grid, samples, script
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 4

            // the song: its parts in order, as long as they play; the one sounding fills as it goes
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Btn {
                    label: "SONG"; fontSize: 10
                    active: Grinder.mode === "song"
                    onClicked: Grinder.setMode("song")
                }
                Btn {
                    label: "LOOP " + root.secName.toUpperCase(); fontSize: 10
                    active: Grinder.mode === "section"
                    onClicked: Grinder.setMode("section", root.secName)
                }
                Item {
                    id: strip
                    Layout.fillWidth: true
                    Layout.preferredHeight: 24
                    readonly property int totalBars: Grinder.order.reduce((n, o) => n + o.bars, 0)
                    Txt {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !Grinder.isSong
                        text: "one loop · + SECTION below (or in the script) to write a song"
                        color: Theme.fgFaint
                        font.pixelSize: 10
                    }
                    Flickable {
                        id: stripFlick
                        anchors.fill: parent
                        visible: Grinder.isSong
                        contentWidth: parts.implicitWidth
                        flickableDirection: Flickable.HorizontalFlick
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true
                        // a bar is this wide: the whole song across the strip, but never narrower than 7 px a bar
                        readonly property real perBar: Math.max(7, (width - 2 * Grinder.order.length) / Math.max(1, strip.totalBars))
                        WheelHandler { onWheel: ev => stripFlick.contentX = Math.max(0, Math.min(stripFlick.contentWidth - stripFlick.width, stripFlick.contentX - ev.angleDelta.y)) }
                    Row {
                        id: parts
                        height: parent.height
                        spacing: 2
                        Repeater {
                            model: Grinder.order
                            Rectangle {
                                id: part
                                required property var modelData
                                required property int index
                                readonly property bool sounding: root.playIndex === index
                                onSoundingChanged: if (sounding && (x < stripFlick.contentX || x + width > stripFlick.contentX + stripFlick.width))
                                                       stripFlick.contentX = Math.max(0, Math.min(stripFlick.contentWidth - stripFlick.width, x - 8))
                                width: Math.max(18, stripFlick.perBar * modelData.bars)
                                height: strip.height
                                color: modelData.index === root.si ? Qt.tint(Theme.bgRaised, Qt.alpha(Theme.accent, 0.25)) : Theme.bgRaised
                                border.width: root.pick === index ? 2 : 1
                                border.color: root.pick === index ? Theme.line : Theme.lineDim
                                radius: Theme.radius > 0 ? 3 : 0
                                clip: true
                                Rectangle {
                                    visible: part.sounding
                                    width: parent.width * root.playFraction
                                    height: parent.height
                                    color: Theme.fg
                                    opacity: 0.25
                                }
                                Txt {
                                    anchors.centerIn: parent
                                    width: parent.width - 4
                                    horizontalAlignment: Text.AlignHCenter
                                    text: part.modelData.name
                                    color: part.sounding ? Theme.fg : Theme.fgDim
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: ev => {
                                        if (ev.button === Qt.RightButton) { const k = part.index; root.pick = -1; root.gridEdit(t => Grinder.songRemove(t, k)) }
                                        else { root.pick = part.index; root.show(part.modelData.index) }
                                    }
                                }
                            }
                        }
                    }
                    }
                }
                Btn { label: "◂"; fontSize: 10; visible: Grinder.isSong; enabled: root.pick > 0
                      onClicked: { const k = root.pick; root.pick = k - 1; root.gridEdit(t => Grinder.songMove(t, k, -1)) } }
                Btn { label: "▸"; fontSize: 10; visible: Grinder.isSong; enabled: root.pick >= 0 && root.pick < Grinder.order.length - 1
                      onClicked: { const k = root.pick; root.pick = k + 1; root.gridEdit(t => Grinder.songMove(t, k, 1)) } }
                Btn { label: "+ " + root.secName.toUpperCase(); fontSize: 10; visible: Grinder.isSong
                      onClicked: { const n = root.secName; root.gridEdit(t => Grinder.songAppend(t, n)) } }
            }

            // the sections; the groundwork is what every section starts from
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Label { text: "SECTION" }
                Flickable {
                    id: tabs
                    Layout.fillWidth: true
                    Layout.preferredWidth: tabRow.implicitWidth
                    Layout.maximumWidth: tabRow.implicitWidth
                    Layout.preferredHeight: tabRow.implicitHeight
                    contentWidth: tabRow.implicitWidth
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    WheelHandler { onWheel: ev => tabs.contentX = Math.max(0, Math.min(tabs.contentWidth - tabs.width, tabs.contentX - ev.angleDelta.y)) }
                    Row {
                        id: tabRow
                        spacing: 4
                        Repeater {
                            model: Grinder.sections
                            Btn {
                                required property var modelData
                                required property int index
                                label: (root.playSection === index ? "▸" : "") + (modelData.name || "main").toUpperCase()
                                fontSize: 10
                                active: root.si === index
                                onClicked: root.show(index)
                                onActiveChanged: if (active && (x < tabs.contentX || x + width > tabs.contentX + tabs.width))
                                                     tabs.contentX = Math.max(0, Math.min(tabs.contentWidth - tabs.width, x - 8))
                            }
                        }
                    }
                }
                Btn {
                    label: "+ SECTION"; fontSize: 10
                    enabled: Grinder.file !== ""
                    onClicked: { const n = Grinder.newSectionName(); root.gridEdit(t => Grinder.addSection(t, n)); Grinder.whenFresh(() => root.show(Grinder.sectionIndex(n))) }
                }
                Btn { label: "FOLLOW"; fontSize: 10; active: root.follow; onClicked: root.follow = !root.follow }
                Txt {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    horizontalAlignment: Text.AlignRight
                    text: root.si > 0 ? "italic rows come from main · changing one copies it into " + root.secName
                                      : "main is what every section starts from"
                    color: Theme.fgFaint
                    font.pixelSize: 10
                    elide: Text.ElideLeft
                }
            }

            // tempo and shape of the shown section
            RowLayout {
                Layout.fillWidth: true
                spacing: 5
                Label { text: "BPM" }
                Btn { label: "−10"; fontSize: 10; onClicked: root.setHere("bpm", Math.max(20, (root.sec ? root.sec.bpm : 180) - 10)) }
                Own { key: "bpm"; text: root.sec ? root.sec.bpm : ""; font.family: Theme.fontDisplay; font.pixelSize: 18; Layout.minimumWidth: 34; horizontalAlignment: Text.AlignHCenter }
                Btn { label: "+10"; fontSize: 10; onClicked: root.setHere("bpm", Math.min(1200, (root.sec ? root.sec.bpm : 180) + 10)) }
                Btn { label: "×2"; fontSize: 10; onClicked: root.setHere("bpm", Math.min(1200, (root.sec ? root.sec.bpm : 180) * 2)) }
                Btn { label: "÷2"; fontSize: 10; onClicked: root.setHere("bpm", Math.max(20, Math.round((root.sec ? root.sec.bpm : 180) / 2))) }
                Btn { label: "TAP"; fontSize: 10; active: root.taps.length > 0 && root.now - root.taps[root.taps.length - 1] < 2000; onClicked: root.tap() }
                Item { Layout.preferredWidth: 6 }
                Own { key: "steps"; text: "STEPS"; font.pixelSize: 10; font.bold: true }
                Repeater {
                    model: [8, 16, 32]
                    Btn {
                        required property var modelData
                        label: String(modelData)
                        fontSize: 10
                        active: root.secSteps === modelData
                        onClicked: root.setHere("steps", modelData)
                    }
                }
                Item { Layout.preferredWidth: 6 }
                Own { key: "bars"; text: "BARS"; font.pixelSize: 10; font.bold: true }
                Repeater {
                    model: [1, 2, 4, 8]
                    Btn {
                        required property var modelData
                        label: String(modelData)
                        fontSize: 10
                        active: root.secBars === modelData
                        onClicked: root.setHere("bars", modelData)
                    }
                }
                Item { Layout.fillWidth: true }
                Label { text: "BAR" }
                Repeater {
                    model: root.secBars
                    Btn {
                        required property int index
                        readonly property bool filled: root.secRows.some(r => r.bars[index] && r.bars[index].own)
                        label: (root.playSection === root.si && root.playBar === index ? "▸" : "") + (index + 1) + (filled ? "•" : "")
                        fontSize: 10
                        active: root.shownBar === index
                        onClicked: { root.bar = index; root.follow = false }
                    }
                }
            }

            // the grid: one row per instrument with its mixer (mute, solo, level), the shown bar's steps
            Box {
                id: gridBox
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(root.height * 0.38, 10 + gridCol.implicitHeight)
                Layout.minimumHeight: root.secRows.length > 0 ? 56 : 30
                color: Theme.bgAlt
                border.color: Theme.lineDim
                readonly property int labelW: 74
                readonly property int mixW: 2 * 22 + 58 + 12
                readonly property int cell: Math.max(10, Math.min(24, Math.floor((width - 16 - labelW - mixW - Math.floor(root.secSteps / 4) * 4) / root.secSteps) - 2))

                Txt {
                    anchors.centerIn: parent
                    visible: root.secRows.length === 0
                    text: Grinder.file === "" ? "make a script on the left" : Grinder.song ? "no patterns yet: + PATTERN" : "reading…"
                    color: Theme.fgFaint
                    font.pixelSize: 10
                }
                Flickable {
                    anchors.fill: parent
                    anchors.margins: 5
                    contentHeight: gridCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    Column {
                        id: gridCol
                        width: parent.width
                        spacing: 3
                        Repeater {
                            model: root.secRows
                            Row {
                                id: gridRow
                                required property var modelData
                                readonly property var cellData: modelData.bars[root.shownBar] || { pattern: "", own: false, local: false, computed: false, line: 0 }
                                spacing: 2
                                height: gridBox.cell + 2
                                Txt {
                                    width: gridBox.labelW
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: gridRow.modelData.name + (gridRow.cellData.own ? " ·" + (root.shownBar + 1) : "") + (gridRow.modelData.broken ? " !" : "")
                                    color: gridRow.modelData.broken ? Theme.critical : !gridRow.modelData.audible ? Theme.fgFaint
                                         : root.si > 0 && !gridRow.cellData.local ? Theme.fgDim : Theme.fg
                                    font.pixelSize: Theme.fontSmall
                                    font.italic: root.si > 0 && !gridRow.cellData.local
                                    elide: Text.ElideRight
                                }
                                Btn {
                                    width: 20; anchors.verticalCenter: parent.verticalCenter
                                    label: gridRow.modelData.unmutedHere ? "U" : "M"; fontSize: 9; labelPadding: 2
                                    active: gridRow.modelData.muted || gridRow.modelData.unmutedHere
                                    onClicked: { const n = gridRow.modelData.name, s = root.si; root.gridEdit(t => Grinder.toggleMute(t, s, n)) }
                                }
                                Btn {
                                    width: 20; anchors.verticalCenter: parent.verticalCenter
                                    label: "S"; fontSize: 9; labelPadding: 2
                                    active: gridRow.modelData.solo
                                    onClicked: { const n = gridRow.modelData.name, s = root.si; root.gridEdit(t => Grinder.toggleListed(t, s, "solo", n)) }
                                }
                                // the level for the whole song: drag, released = written as fx NAME gain=
                                Item {
                                    id: level
                                    width: 58
                                    height: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    property real value: gridRow.modelData.gain
                                    readonly property real shown: drag.pressed ? drag.live : value
                                    Rectangle { anchors.fill: parent; color: Theme.bgRaised; border.width: 1; border.color: Theme.lineDim }
                                    Rectangle {
                                        x: 1; y: 1; height: parent.height - 2
                                        width: Math.max(0, (parent.width - 2) * Math.min(1, level.shown / 1.5))
                                        color: gridRow.modelData.audible ? Theme.fgDim : Theme.fgFaint
                                    }
                                    Rectangle { x: (parent.width - 2) / 1.5 + 1; width: 1; height: parent.height; color: Theme.line; opacity: 0.6 }   // unity
                                    MouseArea {
                                        id: drag
                                        anchors.fill: parent
                                        anchors.margins: -3
                                        hoverEnabled: true
                                        property real live: level.value
                                        function at(x) { return Math.round(Math.max(0, Math.min(1.5, (x - 3) / level.width * 1.5)) * 20) / 20 }
                                        cursorShape: Qt.SizeHorCursor
                                        onPressed: ev => live = at(ev.x)
                                        onPositionChanged: ev => { if (pressed) live = at(ev.x) }
                                        onReleased: { const g = live, n = gridRow.modelData.name; root.gridEdit(t => Grinder.setGain(t, n, g)) }
                                        onDoubleClicked: { const n = gridRow.modelData.name; root.gridEdit(t => Grinder.setGain(t, n, 1)) }
                                    }
                                    Txt {
                                        anchors.centerIn: parent
                                        visible: drag.containsMouse || drag.pressed
                                        text: level.shown.toFixed(2)
                                        font.pixelSize: 9
                                        color: Theme.fg
                                    }
                                }
                                Item { width: 8; height: 1 }
                                Repeater {
                                    model: root.secSteps
                                    Item {
                                        id: stepCell
                                        required property int index
                                        readonly property string ch: gridRow.cellData.pattern.charAt(index)
                                        readonly property bool on: ch === "x" || ch === "X"
                                        readonly property bool here: root.playSection === root.si && root.playBar === root.shownBar && root.playStep === index
                                        width: gridBox.cell + (index % 4 === 3 ? 4 : 0)
                                        height: gridBox.cell
                                        anchors.verticalCenter: parent.verticalCenter
                                        Rectangle {
                                            width: gridBox.cell
                                            height: gridBox.cell
                                            radius: Theme.radius > 0 ? 2 : 0
                                            color: stepCell.on ? (stepCell.ch === "X" ? Theme.amber : gridRow.cellData.computed || (root.si > 0 && !gridRow.cellData.local) ? Theme.fgDim : Theme.fg)
                                                               : index % 4 === 0 ? Theme.bgRaised : Qt.tint(Theme.bgRaised, Qt.alpha(Theme.bgAlt, 0.5))
                                            opacity: gridRow.modelData.audible ? 1 : 0.45
                                            border.width: stepCell.here ? 2 : cellMouse.containsMouse ? 1 : 0
                                            border.color: stepCell.here ? (Theme.accent === Theme.fg ? Theme.amber : Theme.accent) : Theme.line
                                        }
                                        MouseArea {
                                            id: cellMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: ev => {
                                                const name = gridRow.modelData.name, s = root.si, b = root.shownBar, k = stepCell.index
                                                if (ev.button === Qt.RightButton) root.gridEdit(t => Grinder.toggleFill(t, s, name, b))
                                                else root.gridEdit(t => Grinder.toggleCell(t, s, name, b, k, (ev.modifiers & Qt.ShiftModifier) !== 0))
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // samples: the waveform, with the slices a chop cuts it into
            Repeater {
                model: Grinder.song ? Object.keys(Grinder.song.samples) : []
                Box {
                    id: sampleBox
                    required property var modelData
                    readonly property var info: Grinder.song.samples[modelData]
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    color: Theme.bgAlt
                    border.color: Theme.lineDim
                    Txt {
                        id: sampleName
                        x: 6
                        width: gridBox.labelW
                        anchors.verticalCenter: parent.verticalCenter
                        text: sampleBox.modelData + "\n" + sampleBox.info.seconds.toFixed(2) + " s" + (sampleBox.info.slices ? " · " + sampleBox.info.slices + " " + sampleBox.info.mode : "")
                        color: Theme.fgDim
                        font.pixelSize: 10
                    }
                    Item {
                        id: wave
                        anchors { left: sampleName.right; right: parent.right; top: parent.top; bottom: parent.bottom; margins: 5 }
                        Row {
                            anchors.fill: parent
                            Repeater {
                                model: sampleBox.info.peaks
                                Item {
                                    required property var modelData
                                    width: wave.width / sampleBox.info.peaks.length
                                    height: wave.height
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: Math.max(1, parent.width - 0.5)
                                        height: Math.max(1, parent.height * Math.min(1, parent.modelData))
                                        color: Theme.fgDim
                                    }
                                }
                            }
                        }
                        Repeater {
                            model: Math.max(0, sampleBox.info.slices - 1)
                            Rectangle { required property int index; x: wave.width * (index + 1) / sampleBox.info.slices; width: 1; height: wave.height; color: Theme.amber; opacity: 0.7 }
                        }
                    }
                }
            }

            // the script itself, with line numbers (red where the engine found an error)
            Box {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 80
                color: Theme.bgAlt
                border.color: editor.activeFocus ? Theme.line : Theme.lineDim

                Flickable {
                    id: flick
                    anchors.fill: parent
                    anchors.margins: 6
                    contentWidth: gutter.width + 6 + editor.paintedWidth
                    contentHeight: editor.paintedHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Column {
                        id: gutter
                        width: 26
                        Repeater {
                            model: editor.lineCount
                            Txt {
                                required property int index
                                width: gutter.width
                                height: root.lineH
                                text: index + 1
                                horizontalAlignment: Text.AlignRight
                                verticalAlignment: Text.AlignVCenter
                                color: root.errorLines.indexOf(index + 1) >= 0 ? Theme.critical : Theme.fgFaint
                                font.pixelSize: 10
                            }
                        }
                    }
                    TextEdit {
                        id: editor
                        x: gutter.width + 6
                        width: Math.max(flick.width - x, implicitWidth)
                        text: root.draft
                        onTextChanged: if (text !== root.draft) root.draft = text
                        color: Theme.fg
                        selectionColor: Theme.fg
                        selectedTextColor: Theme.bg
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        selectByMouse: true
                        wrapMode: TextEdit.NoWrap
                        tabStopDistance: 32
                        onCursorRectangleChanged: {
                            const r = cursorRectangle
                            if (r.y < flick.contentY) flick.contentY = r.y
                            else if (r.y + r.height > flick.contentY + flick.height) flick.contentY = r.y + r.height - flick.height
                        }
                        Keys.onPressed: ev => {
                            if ((ev.modifiers & Qt.ControlModifier) && ev.key === Qt.Key_S) {
                                Grinder.save(root.draft)
                                ev.accepted = true
                            } else if ((ev.modifiers & Qt.ControlModifier) && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter)) {
                                Grinder.save(root.draft)
                                if (!Grinder.running) Grinder.play()
                                ev.accepted = true
                            }
                        }
                    }
                }
            }

            // one line of what the player says; errors first, click one to go to its line; click the rest for the log
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 20
                color: "transparent"
                readonly property var firstError: Grinder.errors.length ? Grinder.errors[0] : null
                Txt {
                    anchors.fill: parent
                    anchors.leftMargin: 4
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    font.pixelSize: 10
                    color: parent.firstError ? Theme.critical : Theme.fgFaint
                    text: parent.firstError ? "line " + parent.firstError.line + ": " + parent.firstError.text
                                              + (Grinder.errors.length > 1 ? "   (+" + (Grinder.errors.length - 1) + " more)" : "")
                        : [Grinder.status, Grinder.log.length ? Grinder.log[Grinder.log.length - 1] + "   ·  click for the log"
                                                             : "^Return plays · ^S saves · a save takes over at the next bar"].filter(t => t).join("   ·   ")
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: parent.firstError ? root.goToLine(parent.firstError.line) : (root.showLog = !root.showLog)
                }
            }
            Box {
                Layout.fillWidth: true
                Layout.preferredHeight: 90
                visible: root.showLog
                color: Theme.bg
                border.color: Theme.lineDim
                Flickable {
                    anchors.fill: parent
                    anchors.margins: 4
                    contentHeight: logCol.implicitHeight
                    clip: true
                    onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                    Column {
                        id: logCol
                        width: parent.width
                        Repeater {
                            model: Grinder.log
                            Txt {
                                required property var modelData
                                width: logCol.width
                                text: modelData
                                color: Theme.fgDim
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
        }
    }

    onVisibleChanged: if (visible) Grinder.refresh()
}
