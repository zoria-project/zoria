// Terminal.qml — log of every executed command + your own command line.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Rectangle {
    id: root
    color: Theme.bg
    border.width: 1
    border.color: Theme.lineDim
    property alias input: cmdInput

    function kindColor(k) {
        if (k === "act") return Theme.fg
        if (k === "cmd") return Theme.fgDim
        if (k === "err") return Theme.critical
        if (k === "ok") return Theme.fgFaint
        if (k === "info") return Theme.fgDim
        return Theme.lightInk ? "#b4b8bd" : Theme.fgDim
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 24
            color: Theme.bgRaised
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 4
                Txt { Layout.fillWidth: true; text: "TTY1 // executed commands"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                Btn { label: "CLEAR"; flat: true; fontSize: 10; onClicked: Admin.clearLog() }
            }
        }

        ListView {
            id: out
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 6
            clip: true
            model: Admin.lines
            boundsBehavior: Flickable.StopAtBounds
            property bool follow: true
            onCountChanged: if (follow) Qt.callLater(positionViewAtEnd)
            onMovementEnded: follow = atYEnd

            delegate: Text {
                required property string t
                required property string k
                required property string s
                width: ListView.view.width
                text: (k === "cmd" || k === "act" ? t + " " : "         ") + s
                color: root.kindColor(k)
                font.family: Theme.font
                font.pixelSize: 11
                font.bold: k === "act"
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 30
            color: Theme.bgAlt
            border.width: 1
            border.color: cmdInput.activeFocus ? Theme.line : Theme.lineDim

            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                spacing: 6
                Txt { text: Admin.user + "$"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; height: parent.height }
                TextInput {
                    id: cmdInput
                    width: parent.width - 80
                    height: parent.height
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    selectionColor: Theme.fg
                    selectedTextColor: Theme.bg
                    property var history: []
                    property int histPos: -1
                    Keys.onPressed: ev => {
                        if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                            if (text.trim() !== "") { history = [text].concat(history).slice(0, 50) }
                            histPos = -1
                            out.follow = true
                            Admin.runUserCommand(text)
                            text = ""
                            ev.accepted = true
                        } else if (ev.key === Qt.Key_Up && history.length > 0) {
                            histPos = Math.min(history.length - 1, histPos + 1); text = history[histPos]; ev.accepted = true
                        } else if (ev.key === Qt.Key_Down) {
                            histPos = Math.max(-1, histPos - 1); text = histPos >= 0 ? history[histPos] : ""; ev.accepted = true
                        }
                    }
                }
            }
        }
    }
}
