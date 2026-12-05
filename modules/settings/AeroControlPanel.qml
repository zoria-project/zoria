import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.components

Column {
    id: root
    signal openPage(string key)
    spacing: 24
    readonly property var categories: [
        { title: "System and Security", icon: "preferences-system", links: [
            { title: "Change power and sleep settings", key: "POWER" },
            { title: "Configure the lock screen", key: "LOCK" },
            { title: "Change window behaviour", key: "WINDOWS" }] },
        { title: "Network and Internet", icon: "network-workgroup", links: [
            { title: "View network connections", key: "NETWORK" },
            { title: "Connect a Bluetooth device", key: "BLUETOOTH" }] },
        { title: "Hardware and Sound", icon: "audio-card", links: [
            { title: "Adjust screen resolution", key: "DISPLAYS" },
            { title: "Manage audio devices", key: "SOUND" },
            { title: "Change keyboard and pointer settings", key: "INPUT" }] },
        { title: "Appearance and Personalization", icon: "preferences-desktop-color", links: [
            { title: "Change the desktop theme", key: "PRESETS" },
            { title: "Change the desktop background", key: "WALLPAPER" },
            { title: "Adjust text and fonts", key: "TYPE" }] },
        { title: "Programs", icon: "applications-system", links: [
            { title: "Set your default programs", key: "DEFAULT APPS" },
            { title: "Manage desktop extensions", key: "PLUGINS" }] },
        { title: "Clock and Region", icon: "preferences-system-time", links: [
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
                    source: { Config.iconRevision; return Quickshell.iconPath(category.modelData.icon) }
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
