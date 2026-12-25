// MediaCard.qml — player card: grayscale cover, title, progress, controls.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Box {
    id: root
    property bool fullTitle: false
    brackets: !Theme.tonal
    color: Theme.tonal ? Theme.alpha(Theme.fg, 0.045) : Theme.bg
    border.color: Theme.tonal ? "transparent" : Theme.line
    shadowEnabled: !Theme.tonal
    implicitHeight: layout.implicitHeight + 2 * Theme.pad
    visible: Media.hasTrack

    RowLayout {
        id: layout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.pad
        spacing: Theme.pad

        Rectangle {
            Layout.preferredWidth: 84
            Layout.preferredHeight: 84
            color: Theme.bgRaised
            radius: Theme.tonal ? 12 : Theme.hl
            border.width: Theme.tonal ? 0 : 1
            border.color: Theme.lineDim

            AppIcon {
                artwork: true
                anchors.fill: parent
                anchors.margins: 1
                mono: !Config.mediaColorArt
                source: Media.art
            }
            Text {
                anchors.centerIn: parent
                visible: !Media.active || !Media.active.trackArtUrl
                text: Theme.gMusic
                color: Theme.fgFaint
                font.family: Theme.font
                font.pixelSize: 34
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 4

            Txt {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: Theme.tag(Media.active ? (Media.active.identity || "Player") : "")
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
            Txt {
                visible: root.fullTitle
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: implicitHeight
                text: Media.title || "—"
                font.bold: true
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
            MarqueeTxt {
                visible: !root.fullTitle
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: implicitHeight
                text: Media.title || "—"
                bold: true
                running: Config.mediaScrollText
            }
            MarqueeTxt {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: implicitHeight
                text: Media.artist
                color: Theme.fgDim
                pixelSize: Theme.fontSmall
                running: Config.mediaScrollText
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Txt {
                    text: Media.hasPlayer ? Media.fmtTime(Media.pos) : "0:00"
                    font.pixelSize: 10
                    color: Theme.fgDim
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: Theme.tonal ? 4 : 3
                    radius: Theme.tonal ? 2 : 0
                    color: Theme.tonal ? Theme.alpha(Theme.fg, 0.12) : Theme.lineDim
                    Rectangle {
                        height: parent.height
                        radius: parent.radius
                        color: Theme.tonal ? Theme.accent : Theme.fg
                        width: parent.width * Media.frac
                    }
                }
                Txt {
                    text: Media.hasPlayer ? Media.fmtTime(Media.len) : "0:00"
                    font.pixelSize: 10
                    color: Theme.fgDim
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredWidth: 0
                Layout.minimumHeight: 46
                Layout.preferredHeight: 46
                Layout.maximumHeight: 46
                visible: Config.visualizer
                clip: true
                SpectrumBars {
                    anchors.fill: parent
                    visible: Cava.active && Cava.values.length > 0
                    bars: 40
                    gain: 1.3
                }
            }

            Row {
                spacing: 6
                Btn {
                    label: Theme.gPrev
                    fontSize: 16
                    enabled: !!Media.active && (Media.active.canGoPrevious || Media.changing)
                    onClicked: Media.previous()
                }
                Btn {
                    label: Media.playing ? Theme.gPause : Theme.gPlay
                    fontSize: 16
                    active: Media.playing
                    onClicked: Media.toggle()
                }
                Btn {
                    label: Theme.gNext
                    fontSize: 16
                    enabled: !!Media.active && (Media.active.canGoNext || Media.changing)
                    onClicked: Media.next()
                }
            }
        }
    }
}
