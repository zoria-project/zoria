import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar

import qs.modules.settings

BarPopup {
    name: "bt"
    title: "BLUETOOTH // " + (!Bt.available ? "no adapter" : Bt.enabled ? Bt.connected.length + " connected" : "off")
    popupWidth: 400
    BluetoothSettings { width: parent.width }
    Btn { label: "Settings"; onClicked: { Settings.openDomain("BLUETOOTH"); Ui.popupClosed("bt") } }
}
