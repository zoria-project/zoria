// NotificationGroup.qml — collapsible history group for one application.
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Quickshell
import qs.config
import qs.services
import qs.components

Box {
    id: root
    required property string groupKey
    property bool expanded: false
    readonly property var items: {
        Notifs.history
        return Notifs.groupItems(groupKey)
    }
    readonly property string appName: items.length > 0 ? (items[0].appName || "System") : "System"
    readonly property string appIcon: items.length > 0 ? (items[0].appIcon || "") : ""
    readonly property var latest: items.length > 0 ? items[0] : null
    readonly property bool critical: latest && Notifs.isCritical(latest)

    color: Theme.tonal ? Theme.alpha(Theme.fg, 0.05) : Theme.bgAlt
    border.color: critical ? Theme.critical : Theme.tonal ? "transparent" : Theme.lineDim
    implicitHeight: content.implicitHeight + 2 * Theme.pad

    function openLatest() {
        if (!latest) return
        const actions = latest.actions ? Array.from(latest.actions) : []
        const action = actions.find(a => a.identifier === "default") || null
        Windows.focusAppSoon([latest.desktopEntry, latest.appName])
        if (action) action.invoke()
        Notifs.hidePopup(latest)
    }

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.pad
        spacing: 6

        RowLayout {
            id: groupHeader
            Layout.fillWidth: true
            spacing: 7

            AppIcon {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                source: {
                    Config.iconRevision
                    // a theme icon by its name; a picture's path (a screenshot's) is no icon: the application's initials stand in
                    const icon = String(root.appIcon || "")
                    return icon === "" || icon.indexOf("/") === 0 || icon.indexOf("file://") === 0 ? "" : Icons.resolve(icon, "")
                }
                fallbackText: root.appName
                mono: !Config.notificationColorImages
            }
            Txt {
                Layout.fillWidth: true
                text: Theme.tag(root.appName)
                color: root.critical ? Theme.critical : Theme.fgDim
                font.pixelSize: Theme.fontSmall
                font.bold: true
                elide: Text.ElideRight
            }
            Rectangle {
                visible: root.items.length > 1
                implicitWidth: countText.implicitWidth + 10
                implicitHeight: countText.implicitHeight + 4
                color: Theme.tonal ? Theme.accentSoft : Theme.bgRaised
                radius: Theme.tonal ? height / 2 : Math.min(Theme.hl, height / 2)
                border.width: Theme.tonal ? 0 : 1
                border.color: Theme.lineDim
                Txt { id: countText; anchors.centerIn: parent; text: root.items.length; font.pixelSize: 10; font.bold: true; color: Theme.tonal ? Theme.accent : Theme.fg }
            }
            Txt {
                // mute: this application's notices stop popping up (they still come here)
                readonly property bool muted: { Config.notifMuted; return Notifs.isMutedKey(root.groupKey) }
                text: muted ? Theme.g(0xF009B) : Theme.gBell      // the struck-out bell
                color: muted ? Theme.critical : groupMute.containsMouse ? Theme.fg : Theme.fgDim
                opacity: muted || groupMute.containsMouse ? 1 : 0.6
                font.pixelSize: 13
                MouseArea {
                    id: groupMute
                    anchors.fill: parent
                    anchors.margins: -5
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Notifs.setMuted(root.groupKey, !parent.muted)
                }
                Controls.ToolTip.visible: groupMute.containsMouse
                Controls.ToolTip.text: (muted ? "Muted: no popups from " + root.appName + ". Click to unmute." : "Mute " + root.appName + " (no popups)").replace(/</g, "‹")    // it guesses at markup, and has no format to set
            }
            Txt { text: root.expanded ? "▴" : "▾"; color: Theme.fgDim; font.bold: true }
            Txt {
                text: Theme.gClose
                color: groupClose.containsMouse ? Theme.fg : Theme.fgDim
                font.pixelSize: 14
                MouseArea {
                    id: groupClose
                    anchors.fill: parent
                    anchors.margins: -5
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Notifs.dismissGroup(root.groupKey)
                }
            }
            TapHandler { acceptedButtons: Qt.LeftButton; onTapped: root.expanded = !root.expanded }
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: Notifs.dismissGroup(root.groupKey) }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !root.expanded && !!root.latest
            spacing: Theme.pad

            Rectangle {
                // the latest notice's picture, small: a screenshot's own file (in colour), or what the notice sent
                readonly property string shot: Notifs.pictureOf(root.latest)
                readonly property string side: { Config.iconRevision; return Notifs.sideOf(root.latest) }
                visible: shot !== "" || side !== ""
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                color: Theme.bgRaised
                AppIcon {
                    anchors.fill: parent
                    artwork: true
                    source: parent.shot !== "" ? parent.shot : parent.side
                    mono: parent.shot === "" && !Config.notificationColorImages
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2
                Txt { Layout.fillWidth: true; text: root.latest ? root.latest.summary : ""; font.bold: true; elide: Text.ElideRight }
                Txt {
                    Layout.fillWidth: true
                    text: root.latest ? root.latest.body : ""
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    maximumLineCount: 2
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                }
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: {
                    if (root.items.length > 1) root.expanded = true
                    else root.openLatest()
                }
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: Notifs.dismissGroup(root.groupKey)
            }
        }

        Column {
            Layout.fillWidth: true
            visible: root.expanded
            spacing: 6
            Repeater {
                model: ScriptModel { values: root.items }      // a new notice leaves the other cards as they are
                NotificationCard {
                    required property var modelData
                    width: parent.width
                    notif: modelData
                }
            }
        }
    }
}
