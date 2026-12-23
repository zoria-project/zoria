// ZORIA login screen for SDDM (Qt 6). One panel: who, password, which session, and the power buttons; the time above it.
// Every colour, the font, the corner radius and the layout come from theme.conf / theme.conf.user (`config`).
// Keys: Tab moves, Enter logs in, F1 next session, F2 next user, F10 suspend, F11 restart, F12 shut down.
import QtQuick
import QtQuick.Controls
import SddmComponents 2.0

Rectangle {
    id: root
    width: 1920
    height: 1080
    color: config.desktop

    readonly property bool textMode: config.layout === "console"
    readonly property string face: textMode ? config.monoFont : config.font
    readonly property int radius: textMode ? 0 : (parseInt(config.radius) || 0)
    readonly property int line: Math.max(1, parseInt(config.borderWidth) || 1)
    readonly property int unit: Math.max(14, Math.round(height / 54))        // 20 px at 1080p
    function label(s) { return textMode ? s.toUpperCase() : s }

    // text drawn straight on the desktop: over a picture white with a shadow on a dark preset, its ink with a light halo
    // on a light one (overPicture, overShadow)
    readonly property bool pictured: config.background !== ""
    readonly property color over: pictured ? (config.overPicture || "#ffffff") : config.text
    readonly property color shade: config.overShadow || "#80000000"
    property int sessionIndex: sessionModel.lastIndex
    property string message: ""
    property bool failed: false

    TextConstants { id: textConstants }
    Connections {
        target: sddm
        function onLoginFailed() { root.failed = true; root.message = textConstants.loginFailed; password.text = ""; password.forceActiveFocus() }
        function onLoginSucceeded() { root.failed = false; root.message = textConstants.loginSucceeded }
        function onInformationMessage(msg) { root.message = msg }
    }
    function login() {
        root.failed = false
        root.message = ""
        sddm.login(user.text, password.text, root.sessionIndex)
    }
    function sessionName(i) {
        // the model has no "get": a hidden Repeater exposes the names
        return i >= 0 && i < sessionNames.count && sessionNames.itemAt(i) ? sessionNames.itemAt(i).name : ""
    }
    Repeater { id: sessionNames; model: sessionModel; Item { required property string name; visible: false } }
    Repeater { id: userNames; model: userModel; Item { required property string name; visible: false } }
    property int userIndex: userModel.lastIndex >= 0 ? userModel.lastIndex : 0

    Image {
        anchors.fill: parent
        visible: config.background !== ""
        source: config.background
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    // ---------------------------------------------------------------- the time
    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: panel.top
        anchors.bottomMargin: root.unit * 2
        spacing: 2
        Text {
            id: clock
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.over
            style: root.pictured ? Text.Raised : Text.Normal
            styleColor: root.shade
            font.family: root.face
            font.pixelSize: root.unit * 4.4
            textFormat: Text.PlainText
            text: Qt.formatTime(new Date(), config.clockFormat)
        }
        Text {
            id: date
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.pictured ? root.over : config.dim
            style: root.pictured ? Text.Raised : Text.Normal
            styleColor: root.shade
            font.family: root.face
            font.pixelSize: root.unit
            textFormat: Text.PlainText
            text: root.label(Qt.formatDate(new Date(), config.dateFormat))
        }
        Timer {
            interval: 1000; running: true; repeat: true
            onTriggered: { clock.text = Qt.formatTime(new Date(), config.clockFormat); date.text = root.label(Qt.formatDate(new Date(), config.dateFormat)) }
        }
    }

    // ---------------------------------------------------------------- the panel
    Rectangle {
        id: panel
        anchors.centerIn: parent
        anchors.verticalCenterOffset: root.unit * 2
        width: root.unit * 22
        height: content.implicitHeight + root.unit * 2.4
        radius: root.radius
        color: config.panel
        border.width: root.line
        border.color: config.border

        Column {
            id: content
            x: root.unit * 1.2
            y: root.unit * 1.2
            width: parent.width - root.unit * 2.4
            spacing: root.unit * 0.7

            Text {
                width: parent.width
                color: config.text
                font.family: root.face
                font.pixelSize: root.unit * 1.15
                font.bold: true
                textFormat: Text.PlainText
                text: root.label(config.title !== "" ? config.title : sddm.hostName)
                elide: Text.ElideRight
            }
            Text {
                visible: text !== ""
                width: parent.width
                color: config.dim
                font.family: root.face
                font.pixelSize: root.unit * 0.8
                textFormat: Text.PlainText
                text: config.greeting !== "" ? config.greeting : sddm.hostName
                elide: Text.ElideRight
            }

            component Field: Rectangle {
                id: field
                property alias input: input
                property alias text: input.text
                property string hint: ""
                property bool secret: false
                signal accepted()
                width: content.width
                height: root.unit * 2.1
                radius: Math.min(root.radius, 8)
                color: config.field
                border.width: root.line
                border.color: input.activeFocus ? config.accent : config.border
                function forceActiveFocus() { input.forceActiveFocus() }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    x: root.unit * 0.6
                    visible: input.text === "" && !input.activeFocus
                    textFormat: Text.PlainText
                    text: root.label(field.hint)
                    color: config.dim
                    font.family: root.face
                    font.pixelSize: root.unit * 0.85
                }
                TextInput {
                    id: input
                    anchors.fill: parent
                    anchors.leftMargin: root.unit * 0.6
                    anchors.rightMargin: root.unit * 0.6
                    verticalAlignment: TextInput.AlignVCenter
                    color: config.text
                    selectionColor: config.accent
                    selectedTextColor: config.onAccent
                    font.family: root.face
                    font.pixelSize: root.unit * 0.9
                    echoMode: field.secret ? TextInput.Password : TextInput.Normal
                    passwordCharacter: root.textMode ? "*" : "●"
                    clip: true
                    onAccepted: field.accepted()
                }
            }

            Field {
                id: user
                hint: textConstants.userName
                text: userModel.lastUser
                KeyNavigation.tab: password.input
                onAccepted: password.forceActiveFocus()
            }
            Field {
                id: password
                hint: textConstants.password
                secret: true
                KeyNavigation.tab: sessionButton
                onAccepted: root.login()
            }

            Text {
                visible: text !== ""
                width: parent.width
                wrapMode: Text.Wrap
                color: root.failed ? config.danger : config.dim
                font.family: root.face
                font.pixelSize: root.unit * 0.8
                textFormat: Text.PlainText
                text: keyboard.capsLock ? textConstants.capslockWarning : root.message
            }

            component Push: Rectangle {
                id: push
                property string text: ""
                property bool strong: false
                signal clicked()
                activeFocusOnTab: true
                height: root.unit * 1.9
                radius: Math.min(root.radius, 8)
                color: strong ? config.accent : (area.containsMouse || activeFocus ? config.field : "transparent")
                border.width: root.line
                border.color: activeFocus ? config.accent : (strong ? config.accent : config.border)
                Keys.onReturnPressed: push.clicked()
                Keys.onEnterPressed: push.clicked()
                Keys.onSpacePressed: push.clicked()
                Text {
                    anchors.centerIn: parent
                    width: parent.width - root.unit * 0.8
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: root.label(push.text)
                    color: push.strong ? config.onAccent : config.text
                    font.family: root.face
                    font.pixelSize: root.unit * 0.8
                    font.bold: push.strong
                }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: push.clicked() }
            }

            Row {
                width: parent.width
                spacing: root.unit * 0.5
                Push {
                    id: sessionButton
                    width: parent.width - loginButton.width - parent.spacing
                    text: root.sessionName(root.sessionIndex) || textConstants.session
                    onClicked: root.sessionIndex = (root.sessionIndex + 1) % Math.max(1, sessionNames.count)
                    KeyNavigation.tab: loginButton
                }
                Push {
                    id: loginButton
                    width: root.unit * 6
                    strong: true
                    text: textConstants.login
                    onClicked: root.login()
                    KeyNavigation.tab: suspendButton
                }
            }

            Rectangle { width: parent.width; height: root.line; color: config.border }

            Row {
                width: parent.width
                spacing: root.unit * 0.5
                readonly property real each: (width - 2 * spacing) / 3
                Push { id: suspendButton; width: parent.each; visible: sddm.canSuspend; text: textConstants.suspend; onClicked: sddm.suspend(); KeyNavigation.tab: rebootButton }
                Push { id: rebootButton; width: parent.each; visible: sddm.canReboot; text: textConstants.reboot; onClicked: sddm.reboot(); KeyNavigation.tab: offButton }
                Push { id: offButton; width: parent.each; visible: sddm.canPowerOff; text: textConstants.shutdown; onClicked: sddm.powerOff(); KeyNavigation.tab: user.input }
            }
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.unit
        color: root.pictured ? root.over : config.dim
        style: root.pictured ? Text.Raised : Text.Normal
        styleColor: root.shade
        font.family: root.face
        font.pixelSize: root.unit * 0.7
        textFormat: Text.PlainText
        text: root.label("F1 session · F2 user · F10 suspend · F11 restart · F12 shut down")
    }

    Shortcut { sequence: "F1"; onActivated: sessionButton.clicked() }
    Shortcut { sequence: "F2"; onActivated: { if (userNames.count > 0) { root.userIndex = (root.userIndex + 1) % userNames.count; user.text = userNames.itemAt(root.userIndex).name; password.forceActiveFocus() } } }
    Shortcut { sequence: "F10"; onActivated: if (sddm.canSuspend) sddm.suspend() }
    Shortcut { sequence: "F11"; onActivated: if (sddm.canReboot) sddm.reboot() }
    Shortcut { sequence: "F12"; onActivated: if (sddm.canPowerOff) sddm.powerOff() }

    Component.onCompleted: (user.text === "" ? user : password).forceActiveFocus()
}
