import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.components

Column {
    id: root
    signal openPage(string key)
    spacing: 24
    function categoryIcon(names) {
        Config.iconRevision
        for (const n of names) {
            try {
                const p = Quickshell.iconPath(n, true)
                if (p) return p
            } catch (e) {}
        }
        return ""
    }
    readonly property var categories: [
        { title: "System", icons: ["preferences-system", "system-run", "configure", "preferences-other", "preferences-system-symbolic"], links: [
            { title: "Power and sleep", key: "POWER" },
            { title: "Lock screen", key: "LOCK" },
            { title: "Window behaviour", key: "WINDOWS" }] },
        { title: "Network", icons: ["network-workgroup", "preferences-system-network", "network-wired", "network-wireless", "network-wired-symbolic"], links: [
            { title: "Network connections", key: "NETWORK" },
            { title: "Bluetooth devices", key: "BLUETOOTH" }] },
        { title: "Devices and Sound", icons: ["audio-card", "preferences-desktop-sound", "audio-volume-high", "multimedia-volume-control", "audio-card-symbolic"], links: [
            { title: "Screens", key: "DISPLAYS" },
            { title: "Audio devices", key: "SOUND" },
            { title: "Keyboard and pointer", key: "INPUT" }] },
        { title: "Looks", icons: ["preferences-desktop-color", "preferences-desktop-theme", "preferences-desktop-wallpaper", "applications-graphics", "preferences-desktop-appearance-symbolic"], links: [
            { title: "Desktop theme", key: "PRESETS" },
            { title: "Wallpaper", key: "WALLPAPER" },
            { title: "Text and fonts", key: "TYPE" }] },
        { title: "Apps", icons: ["applications-system", "system-software-install", "applications-other", "package-x-generic", "applications-system-symbolic"], links: [
            { title: "Default apps", key: "DEFAULT APPS" },
            { title: "Desktop extensions", key: "PLUGINS" }] },
        { title: "Time and Language", icons: ["preferences-system-time", "clock", "appointment-new", "preferences-desktop-locale", "preferences-system-time-symbolic"], links: [
            { title: "Date and time", key: "TIME" },
            { title: "Regional formats", key: "LANGUAGE" }] }
    ]
    Text {
        width: parent.width
        text: "Change how this computer works"
        font.family: "Noto Sans"; font.pixelSize: 20
        color: Theme.aeroHead
        wrapMode: Text.WordWrap
    }
    GridLayout {
        width: parent.width
        columns: width >= 600 ? 2 : 1
        columnSpacing: 24; rowSpacing: 26
        Repeater {
            model: root.categories
            RowLayout {
                id: category
                required property var modelData
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.alignment: Qt.AlignTop
                spacing: 12
                AppIcon {
                    Layout.preferredWidth: 40; Layout.preferredHeight: 40
                    Layout.alignment: Qt.AlignTop
                    source: root.categoryIcon(category.modelData.icons)
                    fallbackText: category.modelData.title
                }
                Column {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 8
                    Text {
                        width: parent.width
                        textFormat: Text.PlainText
                        text: category.modelData.title
                        color: Theme.lightInk ? Theme.live : "#278126"
                        font.family: "Noto Sans"; font.pixelSize: 16
                        wrapMode: Text.WordWrap
                    }
                    Repeater {
                        model: category.modelData.links
                        AeroLink {
                            required property var modelData
                            width: parent.width
                            text: modelData.title
                            onClicked: root.openPage(modelData.key)
                        }
                    }
                }
            }
        }
    }
}
