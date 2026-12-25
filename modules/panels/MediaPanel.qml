// MediaPanel.qml — media center: cover, track, seek bar, transport, players, volume,
// output device and a full-width visualizer.
//   Space play/pause   ←/→ seek 5 s   P/N previous/next   +/- volume
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Services.Mpris
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "media"
    defaultWidth: 760
    defaultHeight: 500
    minWidth: 560
    minHeight: 380

    readonly property var p: Media.active
    readonly property bool colorArt: Media.colorArt
    subtitle: p ? (p.identity || "player") + (Media.players.length > 1 ? "  ·  " + Media.players.length + " players" : "") : "no player"

    headerExtra: [
        Btn { label: root.colorArt ? "COLOR" : "MONO"; flat: true; fontSize: 10; onClicked: Media.colorArt = !Media.colorArt },
        Btn { label: "RAISE ↗"; flat: true; fontSize: 10; enabled: !!root.p && root.p.canRaise; onClicked: root.p.raise() }
    ]

    function seekTo(frac) { Media.seekTo(frac, p) }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            if (!root.p) return
            if (ev.key === Qt.Key_Space) Media.toggle(root.p)
            else if (ev.key === Qt.Key_Right) Media.seekBy(5, root.p)
            else if (ev.key === Qt.Key_Left) Media.seekBy(-5, root.p)
            else if (ev.key === Qt.Key_N) Media.next(root.p)
            else if (ev.key === Qt.Key_P) Media.previous(root.p)
            else if (ev.key === Qt.Key_Plus || ev.key === Qt.Key_Equal) Audio.step(0.05)
            else if (ev.key === Qt.Key_Minus) Audio.step(-0.05)
            else return
            ev.accepted = true
        }

        Txt {
            anchors.centerIn: parent
            visible: !root.p
            text: "-- nothing is playing --\nstart spotify, mpv, a browser tab…"
            horizontalAlignment: Text.AlignHCenter
            color: Theme.fgFaint
        }

        ColumnLayout {
            anchors.fill: parent
            visible: !!root.p
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18

                // ------------------------------------------------ cover
                Rectangle {
                    Layout.preferredWidth: Math.min(280, parent.height)
                    Layout.preferredHeight: Layout.preferredWidth
                    Layout.alignment: Qt.AlignTop
                    color: Theme.bgRaised
                    border.width: 1
                    border.color: Theme.lineDim

                    AppIcon {
                        id: coverPicture
                        artwork: true
                        anchors.fill: parent
                        anchors.margins: 1
                        mono: !root.colorArt
                        source: root.p === Media.active ? Media.art : (root.p ? (root.p.trackArtUrl || "") : "")
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: coverPicture.source === ""         // a cover the shell found itself (beside the file) counts too
                        text: Theme.gMusic
                        color: Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: 90
                    }
                    Brackets {}
                }

                // ------------------------------------------------ track + controls
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.fillHeight: true
                    spacing: 6

                    Txt {
                        text: Theme.tag(root.p ? (root.p.identity || "Player") : "")
                            + (root.p && !root.p.isPlaying ? "  PAUSED" : "")
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                    }
                    MarqueeTxt {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: implicitHeight
                        text: Media.title || "—"
                        family: Theme.fontDisplay
                        pixelSize: 30
                        running: Config.mediaScrollText
                    }
                    Txt {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: Media.artist
                        color: Theme.fg
                        font.pixelSize: 17
                        elide: Text.ElideRight
                    }
                    Txt {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        visible: text !== ""
                        text: root.p ? (root.p.trackAlbum || "") : ""
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }

                    Item { Layout.fillHeight: true }

                    // seek bar: click or drag
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Txt { text: root.p ? Media.fmtTime(Media.pos) : "0:00"; font.pixelSize: Theme.fontSmall; color: Theme.fgDim }
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: 18
                            readonly property real frac: Media.frac
                            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 4; color: Theme.bgRaised }
                            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width * parent.frac; height: 4; color: Theme.fg }
                            Rectangle {
                                x: parent.width * parent.frac - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: seekMouse.containsMouse || seekMouse.pressed ? 12 : 8
                                height: width
                                color: Theme.amber
                                visible: !!root.p && root.p.canSeek
                            }
                            MouseArea {
                                id: seekMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !!root.p && root.p.canSeek
                                cursorShape: Qt.PointingHandCursor
                                preventStealing: true
                                function at(x) { return width > 0 ? Math.max(0, Math.min(1, x / width)) : 0 }
                                onPressed: m => root.seekTo(at(m.x))
                                onPositionChanged: m => { if (pressed) root.seekTo(at(m.x)) }
                            }
                        }
                        Txt { text: root.p ? Media.fmtTime(Media.len) : "0:00"; font.pixelSize: Theme.fontSmall; color: Theme.fgDim }
                    }

                    // transport
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8
                        Btn {
                            label: "SHUF"
                            fontSize: 11
                            visible: !!root.p && root.p.shuffleSupported
                            active: !!root.p && root.p.shuffle
                            onClicked: root.p.shuffle = !root.p.shuffle
                        }
                        Btn { label: Theme.gPrev; fontSize: 22; enabled: !!root.p && (root.p.canGoPrevious || Media.changing); onClicked: Media.previous(root.p) }
                        Btn { label: root.p && root.p.isPlaying ? Theme.gPause : Theme.gPlay; fontSize: 30; active: !!root.p && root.p.isPlaying; onClicked: Media.toggle(root.p) }
                        Btn { label: Theme.gNext; fontSize: 22; enabled: !!root.p && (root.p.canGoNext || Media.changing); onClicked: Media.next(root.p) }
                        Btn {
                            visible: !!root.p && root.p.loopSupported
                            fontSize: 11
                            label: !root.p ? "LOOP" : root.p.loopState === MprisLoopState.Track ? "LOOP 1" : root.p.loopState === MprisLoopState.Playlist ? "LOOP ALL" : "LOOP"
                            active: !!root.p && root.p.loopState !== MprisLoopState.None
                            onClicked: root.p.loopState = root.p.loopState === MprisLoopState.None ? MprisLoopState.Playlist
                                : root.p.loopState === MprisLoopState.Playlist ? MprisLoopState.Track : MprisLoopState.None
                        }
                    }

                    // volume: system and (when the player has one) the player's own
                    AsciiSlider {
                        label: "VOL"
                        nerdIcon: "󰕾"
                        value: Audio.volume
                        muted: Audio.muted
                        cells: 30
                        onMoved: v => Audio.setVolume(v)
                        onLabelClicked: Audio.toggleMute()
                    }
                    AsciiSlider {
                        visible: !!root.p && root.p.volumeSupported
                        label: "APP"
                        nerdIcon: "󰎆"
                        value: root.p ? root.p.volume : 0
                        cells: 30
                        onMoved: v => { if (root.p) root.p.volume = v }
                    }
                }
            }

            // ------------------------------------------------ visualizer
            Item {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 0
                Layout.minimumHeight: 80
                Layout.preferredHeight: 80
                Layout.maximumHeight: 80
                visible: Config.visualizer
                clip: true
                SpectrumBars {
                    anchors.fill: parent
                    visible: Cava.active && Cava.values.length > 0
                    bars: Math.max(32, Math.floor(width / 9))
                    gain: 1.3
                }
            }

            // ------------------------------------------------ players + output
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Txt { text: Theme.say("PLAYER"); color: Theme.fgDim; font.pixelSize: 10; font.bold: true }
                Repeater {
                    model: Media.players
                    Btn {
                        required property var modelData
                        label: (modelData.identity || "player").toUpperCase() + (modelData.isPlaying ? " ▸" : "")
                        fontSize: 10
                        active: modelData === root.p
                        onClicked: Media.pin(modelData)
                    }
                }
                Item { Layout.fillWidth: true }
                Txt { text: Theme.say("OUTPUT"); color: Theme.fgDim; font.pixelSize: 10; font.bold: true }
                Repeater {
                    model: Audio.sinks
                    Btn {
                        required property var modelData
                        label: Audio.label(modelData).toUpperCase().slice(0, 18)
                        fontSize: 10
                        active: modelData === Audio.sink
                        onClicked: Audio.setDefaultSink(modelData)
                    }
                }
            }
        }
    }
}
