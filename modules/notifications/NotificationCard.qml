// NotificationCard.qml — one notification (popup or history entry).
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Box {
    id: root
    required property var notif
    property bool popup: false
    readonly property bool critical: Notifs.isCritical(notif)
    readonly property bool writing: !!notif && Notifs.replying === notif
    readonly property bool answers: Notifs.canReply(notif)
    // the links and paths in its text, and the text itself, have the menu every such thing has (services/Things.qml)
    readonly property string said: notif ? String(notif.body || notif.summary || "").trim() : ""
    readonly property var pieces: Things.pieces(notif ? notif.body : "")
    readonly property bool linked: pieces.some(p => p[1] !== "")
    function escaped(t) { return t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;").replace(/\n/g, "<br>") }
    function thingMenu(text, item, x, y) {
        const at = Things.onScreen(item, x, y)
        Things.open(text, at.x, at.y, at.screen, { from: notif ? notif.summary : "" })
    }
    readonly property int timeout: notif && notif.expireTimeout > 0 ? notif.expireTimeout * 1000 : Config.notifTimeout

    // Balloon: a rounded white-to-pale-blue box with a tail toward the tray (popups only).
    readonly property bool balloon: popup && Config.notificationStyle === "balloon"
    bare: balloon
    shadowEnabled: !balloon
    brackets: popup && Config.notificationStyle === "hud"
    color: balloon ? "transparent" : (popup ? Theme.glassOverlay : Theme.tonal ? Theme.alpha(Theme.fg, 0.05) : Theme.bgAlt)
    border.color: balloon ? "transparent" : critical ? Theme.critical
                           : Theme.tonal ? Theme.alpha(Theme.fg, popup ? 0.08 : 0.0)
                           : (popup ? Theme.line : Theme.lineDim)
    implicitHeight: layout.implicitHeight + 2 * Theme.pad

    // A picture that came with the notice (a screenshot, a photo): its file, when it is one (ROADMAP 38). notify-send -i
    // FILE puts the path where the application's icon goes; an image hint may name a file too. Shown wide, in its own
    // proportions and always in colour, under the text: it is content, not an icon.
    readonly property string picture: Notifs.pictureOf(notif)
    readonly property string picturePath: Notifs.decoded(picture.replace(/^file:\/\//, ""))
    readonly property bool pictureShown: picture !== "" && thumb.status === Image.Ready
    // the small picture beside the text (an avatar, a cover): what the notice sent, or its icon found in the icon theme;
    // an icon name nothing has a picture for shows nothing (never the toolkit's "missing" chequers)
    readonly property string sidePicture: { Config.iconRevision; return Notifs.sideOf(notif) }

    Loader { active: Config.arcana && root.popup && !root.balloon; anchors.fill: parent; z: 8; sourceComponent: ArcanaFrame { inset: 4; notch: 7; enabled: false } }

    // a notice arriving on screen slides in from the right and fades up (the history list does not move)
    property real enterProgress: 1
    transform: Translate { x: Config.reducedMotion ? 0 : (1 - root.enterProgress) * 48 }
    opacity: enterProgress
    Component.onCompleted: if (popup && Config.motionStyle !== "none" && Config.motionDuration > 0) enterAnim.start()
    NumberAnimation {
        id: enterAnim
        target: root; property: "enterProgress"; from: 0; to: 1
        duration: Config.reducedMotion ? 100 : Math.max(180, Config.motionDuration)
        easing.type: Config.motionStyle === "mechanical" ? Easing.Linear : Easing.OutCubic
    }

    // Arrival glitch (NEON NOIR, knob): for 120 ms two offset copies of the outline, one red and one cyan, then they are gone.
    // A popup only; never under reduced motion; a critical notice keeps its own red.
    Item {
        id: glitch
        visible: root.popup && Config.glitch && !Config.reducedMotion
        anchors.fill: parent; z: 20
        opacity: 0
        Rectangle { x: -3; width: parent.width; height: parent.height; radius: root.radius; color: "transparent"; border.width: 1; border.color: "#ff3860" }
        Rectangle { x: 3; width: parent.width; height: parent.height; radius: root.radius; color: "transparent"; border.width: 1; border.color: "#00f0ff" }
        SequentialAnimation on opacity {
            running: glitch.visible
            NumberAnimation { to: 0.9; duration: 20 }
            NumberAnimation { to: 0; duration: 100 }
        }
    }

    Rectangle {                                    // balloon body
        visible: root.balloon
        z: -1
        anchors.fill: parent
        radius: 6
        border.width: 1; border.color: root.critical ? Theme.critical : (Theme.lightInk ? Theme.line : "#8fa6c4")
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.lightInk ? Theme.aeroPaper : "#ffffff" }
            GradientStop { position: 1; color: Theme.aeroPaperLow }
        }
    }
    Rectangle {                                    // tail, pointing down at the tray
        visible: root.balloon && Config.barPosition === "bottom"
        z: -1
        width: 10; height: 10; rotation: 45
        x: parent.width - 36
        y: parent.height - 5
        color: Theme.aeroPaperLow
        border.width: 1; border.color: (Theme.lightInk ? Theme.line : "#8fa6c4")
    }
    Rectangle {                                    // hide the tail's inner half
        visible: root.balloon && Config.barPosition === "bottom"
        z: -1
        x: parent.width - 39; y: parent.height - 6; width: 16; height: 5
        color: Theme.aeroPaperLow
    }

    ColumnLayout {
        id: layout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.pad
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            AppIcon {
                visible: source !== "" || tile
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                source: {
                    Config.iconRevision
                    const icon = root.notif ? String(root.notif.appIcon || "") : ""
                    if (icon === "" || Notifs.pictureFile(icon) !== "") return ""            // a picture is shown below, not squeezed in here
                    return icon.indexOf("/") === 0 ? "file://" + icon : icon.indexOf("file://") === 0 ? icon : Icons.resolve(icon, "")
                }
                fallbackText: root.notif && root.notif.appName ? root.notif.appName : ""
                mono: !Config.notificationColorImages
            }
            Txt {
                Layout.fillWidth: true
                text: Config.notificationStyle === "balloon"
                    ? (root.notif && root.notif.appName ? root.notif.appName : "Notification")
                    : Config.notificationStyle === "dialog"
                    ? (root.notif && root.notif.appName ? root.notif.appName : "System Message")
                    : Config.notificationStyle === "motif"
                    ? Theme.head("MESSAGE // " + (Theme.plain ? (root.notif && root.notif.appName ? root.notif.appName : "System") : root.notif && root.notif.appName ? root.notif.appName.toUpperCase() : "SYSTEM"))
                    : Theme.tag(root.notif && root.notif.appName ? root.notif.appName : "System")
                color: root.critical ? Theme.critical : Theme.fgDim
                font.pixelSize: Theme.fontSmall
                font.bold: true
                elide: Text.ElideRight
            }
            Txt {                                     // the whole text: a task, a note, a reminder of it… (services/Things.qml)
                visible: !root.writing && root.said !== ""
                text: "⋯"
                color: moreMouse.containsMouse ? Theme.fg : Theme.fgDim
                font.pixelSize: 14
                Layout.rightMargin: 6
                Accessible.role: Accessible.Button
                Accessible.name: "What can be done with this text"
                MouseArea {
                    id: moreMouse
                    anchors.fill: parent
                    anchors.margins: -5
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.thingMenu(root.said, moreMouse, 0, height)
                }
            }
            Txt {
                text: Theme.gClose
                color: closeMouse.containsMouse ? Theme.fg : Theme.fgDim
                font.pixelSize: 14
                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Notifs.dismiss(root.notif)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.pad

            Loader {                       // no picture came with it: a small card stands in (VESPER)
                active: Config.arcana && root.popup && root.sidePicture === ""
                visible: active
                Layout.alignment: Qt.AlignTop
                sourceComponent: Rectangle {
                    implicitWidth: 38; implicitHeight: 55
                    radius: 3
                    color: Theme.surface
                    border.width: 1; border.color: Theme.alpha(Theme.amber, 0.3)
                    ArcanaPlate { anchors.fill: parent; anchors.margins: 2; card: root.critical ? "wheel" : "hermit" }
                }
            }
            Rectangle {
                visible: root.sidePicture !== ""
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                Layout.alignment: Qt.AlignTop
                color: Theme.bgRaised
                AppIcon {
                    anchors.fill: parent
                    artwork: true
                    source: root.sidePicture
                    mono: !Config.notificationColorImages
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Txt {
                    Layout.fillWidth: true
                    text: root.notif ? root.notif.summary : ""
                    font.bold: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                Flickable {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(bodyText.implicitHeight, Config.notificationScrollable ? 120 : (root.popup ? 64 : 112))
                    visible: bodyText.text !== ""
                    contentWidth: width
                    contentHeight: bodyText.implicitHeight
                    clip: true
                    interactive: Config.notificationScrollable && contentHeight > height
                    boundsBehavior: Flickable.StopAtBounds
                    Text {
                        id: bodyText
                        width: parent.width
                        // plain text as it came; with a link or a path in it, those are underlined and nothing else is markup
                        text: root.linked ? root.pieces.map((p, i) => p[1] ? "<a href=\"" + i + "\">" + root.escaped(p[0]) + "</a>" : root.escaped(p[0])).join("")
                                          : root.notif ? root.notif.body : ""
                        linkColor: Theme.fg
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.Wrap
                        elide: Config.notificationScrollable ? Text.ElideNone : Text.ElideRight
                        maximumLineCount: Config.notificationScrollable ? 1000 : (root.popup ? 4 : 8)
                        textFormat: root.linked ? Text.StyledText : Text.PlainText
                        MouseArea {                       // over a link only: a click elsewhere is the card's
                            readonly property string link: root.linked && containsMouse ? bodyText.linkAt(mouseX, mouseY) : ""
                            anchors.fill: parent
                            enabled: root.linked
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: link !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onPressed: ev => { ev.accepted = bodyText.linkAt(ev.x, ev.y) !== "" }
                            onClicked: ev => {
                                const at = bodyText.linkAt(ev.x, ev.y)
                                if (at !== "") root.thingMenu(root.pieces[Number(at)][1], bodyText, ev.x, ev.y)
                            }
                        }
                    }
                }
            }
        }

        Rectangle {                                   // the picture itself; a click opens it
            Layout.fillWidth: true
            Layout.preferredHeight: thumb.implicitWidth > 0
                ? Math.min(root.popup ? 150 : 200, Math.round(width * thumb.implicitHeight / thumb.implicitWidth)) : 0
            visible: root.pictureShown
            color: Theme.bgRaised
            radius: Math.min(Theme.radius, 6)
            clip: true
            Image {
                id: thumb
                anchors.fill: parent
                source: root.picture
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                sourceSize.width: 720
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: Quickshell.execDetached(["xdg-open", root.picturePath])
            }
        }
        Flow {                                        // what one does with a picture: while its file is still there
            Layout.fillWidth: true
            visible: root.pictureShown
            spacing: 6
            Btn { label: "OPEN"; flat: true; fontSize: 10; onClicked: Quickshell.execDetached(["xdg-open", root.picturePath]) }
            Btn { label: "SHOW IN FOLDER"; flat: true; fontSize: 10; onClicked: Icons.openFolder(root.picturePath, true) }
            Btn { label: "COPY"; flat: true; fontSize: 10; onClicked: Quickshell.execDetached(["sh", "-c", 'wl-copy --type "$(file -b --mime-type "$1")" < "$1"', "sh", root.picturePath]) }
            Btn {                                     // the text in a screenshot, read when it was made
                id: textBtn
                property bool done: false
                visible: ShotText.textOf(root.picturePath) !== ""
                label: done ? "TEXT COPIED" : "COPY TEXT"; flat: true; fontSize: 10
                onClicked: { ShotText.copy(root.picturePath); done = true; textBack.restart() }
                Timer { id: textBack; interval: 1600; onTriggered: textBtn.done = false }
            }
            Btn {
                label: "EDIT"; flat: true; fontSize: 10
                onClicked: Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/edit-picture.sh"), root.picturePath])
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: !root.writing && (root.buttons.length > 0 || root.answers)
            spacing: 6
            Btn {
                visible: root.answers
                label: "REPLY"
                onClicked: Notifs.startReply(root.notif)
            }
            Repeater {
                model: root.buttons
                Btn {
                    required property var modelData
                    label: (modelData.text || modelData.identifier || "OK").toUpperCase()
                    onClicked: root.invoke(modelData)
                }
            }
        }
        Loader {
            Layout.fillWidth: true
            Layout.topMargin: 4
            active: root.writing
            visible: active
            sourceComponent: ReplyField { notif: root.notif }
        }
    }

    // countdown line (popup only, not for critical)
    Rectangle {
        visible: root.popup && !root.critical && !root.writing
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 1
        height: 2
        color: root.balloon ? Config.aeroGlowTint : Theme.fg
        width: parent.width - 2
        NumberAnimation on width {
            running: root.popup && !root.critical && !hoverArea.hovered && !Notifs.replying
            from: root.width - 2
            to: 0
            duration: root.timeout
        }
    }

    HoverHandler { id: hoverArea }

    // actions: "default" is what a click on the card does; the rest become buttons
    readonly property var actionList: notif && notif.actions ? Array.from(notif.actions) : []
    readonly property var defaultAction: actionList.find(a => a.identifier === "default") || null
    readonly property var buttons: actionList.filter(a => a.identifier !== "default")

    function invoke(action) {
        const n = notif
        const names = n ? [n.desktopEntry, n.appName] : []
        // the app gets the action (it jumps to the chat / tab / file) but may not be allowed to
        // raise its own window on Wayland — bring it forward ourselves. Scheduled in the
        // Windows singleton first: invoking or hiding destroys this card.
        Windows.focusAppSoon(names)
        if (action) action.invoke()
        Notifs.hidePopup(n)
    }

    // click on the card body = default action (or just focus the app)
    TapHandler {
        enabled: !root.writing
        acceptedButtons: Qt.LeftButton
        onTapped: root.invoke(root.defaultAction)
    }
    TapHandler {
        enabled: !root.writing
        acceptedButtons: Qt.RightButton
        onTapped: Notifs.dismiss(root.notif)
    }

    Timer {
        running: root.popup && !root.critical && !hoverArea.hovered && !Notifs.replying    // nothing moves while one is answered
        interval: root.timeout
        onTriggered: Notifs.hidePopup(root.notif)
    }
}
