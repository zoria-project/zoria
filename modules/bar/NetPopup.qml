import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar

import qs.modules.settings

BarPopup {
    name: "net"
    title: "NETWORK // " + (Net.type === "ethernet" ? "ETH" : Net.type === "wifi" ? "WI-FI" : "OFFLINE")
    popupWidth: 400
    NetworkSettings { width: parent.width }
    Btn { label: "Settings"; onClicked: { Settings.openDomain("NETWORK"); Ui.popupClosed("net") } }
}
