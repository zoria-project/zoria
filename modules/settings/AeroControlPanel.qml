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
        { title: "System and Security", icons: ["preferences-system", "system-run", "configure", "preferences-other", "preferences-system-symbolic"], links: [
            { title: "Change power and sleep settings", key: "POWER" },
            { title: "Configure the lock screen", key: "LOCK" },
            { title: "Change window behaviour", key: "WINDOWS" }] },
        { title: "Network and Internet", icons: ["network-workgroup", "preferences-system-network", "network-wired", "network-wireless", "network-wired-symbolic"], links: [
            { title: "View network connections", key: "NETWORK" },
            { title: "Connect a Bluetooth device", key: "BLUETOOTH" }] },
        { title: "Hardware and Sound", icons: ["audio-card", "preferences-desktop-sound", "audio-volume-high", "multimedia-volume-control", "audio-card-symbolic"], links: [
            { title: "Adjust screen resolution", key: "DISPLAYS" },
            { title: "Manage audio devices", key: "SOUND" },
            { title: "Change keyboard and pointer settings", key: "INPUT" }] },
        { title: "Appearance and Personalization", icons: ["preferences-desktop-color", "preferences-desktop-theme", "preferences-desktop-wallpaper", "applications-graphics", "preferences-desktop-appearance-symbolic"], links: [
            { title: "Change the desktop theme", key: "PRESETS" },
            { title: "Change the desktop background", key: "WALLPAPER" },
            { title: "Adjust text and fonts", key: "TYPE" }] },
        { title: "Programs", icons: ["applications-system", "system-software-install", "applications-other", "package-x-generic", "applications-system-symbolic"], links: [
            { title: "Set your default programs", key: "DEFAULT APPS" },
            { title: "Manage desktop extensions", key: "PLUGINS" }] },
        { title: "Clock and Region", icons: ["preferences-system-time", "clock", "appointment-new", "preferences-desktop-locale", "preferences-system-time-symbolic"], links: [
            { title: "Set the date and time", key: "TIME" },
            { title: "Change regional formats", key: "LANGUAGE" }] }
    ]
    Text {
        width: parent.width
        text: "Adjust your computer's settings"
        font.family: "Noto Sans"; font.pixelSize: 20
        color: "#003399"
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
                        text: category.modelData.title
                        color: "#278126"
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
