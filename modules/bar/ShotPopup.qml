// ShotPopup.qml — screenshots through spectacle.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

BarPopup {
    id: root
    name: "shot"
    title: "CAPTURE // ~/" + Config.screenshotDir
    popupWidth: 300

    property int delay: 0

    function shoot(mode) {
        Ui.popupClosed("shot")
        // small extra delay so the popup is gone before capture
        Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), mode, Config.screenshotDir, String(root.delay * 1000 + 250)])
    }

    ListRow { text: "REGION → FILE"; detail: "select an area, save png"; onClicked: root.shoot("region") }
    ListRow { text: "REGION → CLIPBOARD"; detail: "select an area, copy image"; onClicked: root.shoot("region-clip") }
    ListRow { text: "WINDOW → FILE"; detail: "active window"; onClicked: root.shoot("window") }
    ListRow { text: "SCREEN → FILE"; detail: "all monitors"; onClicked: root.shoot("full") }
    ListRow { text: "SCREEN → CLIPBOARD"; onClicked: root.shoot("full-clip") }
    ListRow { text: "TEXT → CLIPBOARD"; detail: "select an area, read its text"; onClicked: { Ui.popupClosed("shot"); Shortcuts.run("shot:ocr") } }

    Row {
        spacing: 6
        Txt { text: "DELAY"; color: Theme.fgDim; font.pixelSize: 10; height: 24 }
        Repeater {
            model: [0, 3, 5, 10]
            Btn {
                required property var modelData
                label: modelData + "s"
                active: root.delay === modelData
                onClicked: root.delay = modelData
            }
        }
    }
    Btn { label: "OPEN FOLDER ↗"; onClicked: { Quickshell.execDetached([Config.fileManager, Quickshell.env("HOME") + "/" + Config.screenshotDir]); Ui.popupClosed("shot") } }
}
