import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar

import qs.modules.settings

BarPopup {
    name: "audio"
    title: "AUDIO // " + Audio.label(Audio.sink)
    popupWidth: 440
    SoundSettings { width: parent.width }
    Btn { label: "Settings"; onClicked: { Settings.openDomain("SOUND"); Ui.popupClosed("audio") } }
}
