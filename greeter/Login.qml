// Login.qml — one screen of the ZORIA greeter: the time, and on the first screen the panel (who, password, which
// session, power). Everything it shows and does goes through `g`, the greeter (shell.qml).
import QtQuick
import Quickshell

Item {
    id: root
    required property var g                     // the greeter (shell.qml): look, users, sessions, greetd
    property bool showPanel: true
    readonly property bool textMode: g.v("layout", "card") === "console"
    readonly property string face: textMode ? g.v("monoFont", "monospace") : g.v("font", "sans")
    readonly property int radius: textMode ? 0 : parseInt(g.v("radius", "12")) || 0
    readonly property int line: Math.max(1, parseInt(g.v("borderWidth", "1")) || 1)
    readonly property int unit: Math.max(14, Math.round(height / 54))        // 20 px at 1080p
    function label(s) { return textMode ? String(s).toUpperCase() : s }
    readonly property string picture: g.v("background", "")
    readonly property bool pictured: picture !== ""
    readonly property color over: pictured ? g.v("overPicture", "#ffffff") : g.v("text", "#eceff3")   // as the SDDM theme
    readonly property color shade: g.v("overShadow", "#80000000")
    property int sessionIndex: 0
    property int userIndex: 0

    Connections {
        target: g
        function onClearPassword() { password.text = ""; password.forceActiveFocus() }
        function onSessionsChanged() { root.pickSession() }
        function onUsersChanged() { root.pickUser() }
    }
    function pickSession() {
        const want = g.remembered().session
        const i = g.sessions.findIndex(s => s.id === want)
        sessionIndex = i >= 0 ? i : 0
    }
    function pickUser() {
        if (user.text !== "") return
        const want = g.remembered().user || ""
        user.text = want !== "" ? want : (g.users.length === 1 ? g.users[0] : "")
        userIndex = Math.max(0, g.users.indexOf(user.text))
        ;(user.text === "" ? user : password).forceActiveFocus()
    }
    function submit() { if (!g.busy) g.login(user.text, password.text, g.sessions[sessionIndex] || null) }

    Image {
        anchors.fill: parent
        visible: root.pictured
        source: root.pictured ? (root.picture.indexOf("/") === 0 ? "file://" + root.picture : Quickshell.shellPath(root.picture)) : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    // ------------------------------------------------------------ the time
    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: root.showPanel ? panel.top : parent.verticalCenter
        anchors.bottomMargin: root.unit * 2
        spacing: 2
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            id: clock
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.over
            style: root.pictured ? Text.Raised : Text.Normal
            styleColor: root.shade
            font.family: root.face
            font.pixelSize: root.unit * 4.4
            textFormat: Text.PlainText
            text: Qt.formatTime(new Date(), g.v("clockFormat", "HH:mm"))
        }
        Text {
            id: date
            anchors.horizontalCenter: parent.horizontalCenter
            color: root.pictured ? root.over : g.v("dim", "#9aa3ae")
            style: root.pictured ? Text.Raised : Text.Normal
            styleColor: root.shade
            font.family: root.face
            font.pixelSize: root.unit
            textFormat: Text.PlainText
            text: root.label(Qt.formatDate(new Date(), g.v("dateFormat", "dddd d MMMM")))
        }
        Timer {
            interval: 1000; running: true; repeat: true
            onTriggered: {
                clock.text = Qt.formatTime(new Date(), g.v("clockFormat", "HH:mm"))
                date.text = root.label(Qt.formatDate(new Date(), g.v("dateFormat", "dddd d MMMM")))
            }
        }
    }

    // ------------------------------------------------------------ the panel
    Rectangle {
        id: panel
        visible: root.showPanel
        anchors.centerIn: parent
        anchors.verticalCenterOffset: root.unit * 2
        width: root.unit * 22
        height: content.implicitHeight + root.unit * 2.4
        radius: root.radius
        color: g.v("panel", "#1e2023")
        border.width: root.line
        border.color: g.v("border", "#3a3f46")

        Column {
            id: content
            x: root.unit * 1.2
            y: root.unit * 1.2
            width: parent.width - root.unit * 2.4
            spacing: root.unit * 0.7

            Text {
                width: parent.width
                color: g.v("text", "#eceff3")
                font.family: root.face
                font.pixelSize: root.unit * 1.15
                font.bold: true
                textFormat: Text.PlainText
                text: root.label(g.v("title", "ZORIA"))
                elide: Text.ElideRight
            }
            Text {
                visible: text !== ""
                width: parent.width
                color: g.v("dim", "#9aa3ae")
                font.family: root.face
                font.pixelSize: root.unit * 0.8
                textFormat: Text.PlainText
                text: g.v("greeting", "")
                elide: Text.ElideRight
            }

            Field {
                id: user
                hint: "User name"
                KeyNavigation.tab: password.input
                onAccepted: password.forceActiveFocus()
            }
            Field {
                id: password
                hint: g.prompt !== "" ? g.prompt : "Password"
                secret: true
                KeyNavigation.tab: sessionButton
                onAccepted: root.submit()
            }

            Text {
                visible: text !== ""
                width: parent.width
                wrapMode: Text.Wrap
                color: g.failed ? g.v("danger", "#ff6b5e") : g.v("dim", "#9aa3ae")
                font.family: root.face
                font.pixelSize: root.unit * 0.8
                textFormat: Text.PlainText
                text: g.message
            }

            Row {
                width: parent.width
                spacing: root.unit * 0.5
                Push {
                    id: sessionButton
                    width: parent.width - loginButton.width - parent.spacing
                    text: g.sessions.length > 0 ? (g.sessions[root.sessionIndex] || g.sessions[0]).name : "No sessions"
                    onClicked: root.sessionIndex = (root.sessionIndex + 1) % Math.max(1, g.sessions.length)
                    KeyNavigation.tab: loginButton
                }
                Push {
                    id: loginButton
                    width: root.unit * 6
                    strong: true
                    text: g.busy ? "…" : "Log in"
                    onClicked: root.submit()
                    KeyNavigation.tab: suspendButton
                }
            }

            Rectangle { width: parent.width; height: root.line; color: g.v("border", "#3a3f46") }

            Row {
                width: parent.width
                spacing: root.unit * 0.5
                readonly property real each: (width - 2 * spacing) / 3
                Push { id: suspendButton; width: parent.each; text: "Suspend"; onClicked: g.power("suspend"); KeyNavigation.tab: rebootButton }
                Push { id: rebootButton; width: parent.each; text: "Restart"; onClicked: g.power("reboot"); KeyNavigation.tab: offButton }
                Push { id: offButton; width: parent.each; text: "Shut down"; onClicked: g.power("poweroff"); KeyNavigation.tab: user.input }
            }
        }
    }

    Text {
        visible: root.showPanel
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.unit
        color: root.pictured ? root.over : g.v("dim", "#9aa3ae")
        style: root.pictured ? Text.Raised : Text.Normal
        styleColor: root.shade
        font.family: root.face
        font.pixelSize: root.unit * 0.7
        textFormat: Text.PlainText
        text: root.label("F1 session · F2 user · F10 suspend · F11 restart · F12 shut down")
    }

    Shortcut { enabled: root.showPanel; sequence: "F1"; onActivated: sessionButton.clicked() }
    Shortcut {
        enabled: root.showPanel
        sequence: "F2"
        onActivated: if (g.users.length > 0) {
            root.userIndex = (root.userIndex + 1) % g.users.length
            user.text = g.users[root.userIndex]
            password.forceActiveFocus()
        }
    }
    Shortcut { enabled: root.showPanel; sequence: "F10"; onActivated: g.power("suspend") }
    Shortcut { enabled: root.showPanel; sequence: "F11"; onActivated: g.power("reboot") }
    Shortcut { enabled: root.showPanel; sequence: "F12"; onActivated: g.power("poweroff") }

    Component.onCompleted: { pickSession(); pickUser() }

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
        color: g.v("field", "#25282c")
        border.width: root.line
        border.color: input.activeFocus ? g.v("accent", "#2dd4bf") : g.v("border", "#3a3f46")
        function forceActiveFocus() { input.forceActiveFocus() }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            x: root.unit * 0.6
            visible: input.text === ""
            textFormat: Text.PlainText
            text: root.label(field.hint)
            color: g.v("dim", "#9aa3ae")
            font.family: root.face
            font.pixelSize: root.unit * 0.85
        }
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: root.unit * 0.6
            anchors.rightMargin: root.unit * 0.6
            verticalAlignment: TextInput.AlignVCenter
            color: g.v("text", "#eceff3")
            selectionColor: g.v("accent", "#2dd4bf")
            selectedTextColor: g.v("onAccent", "#0b1211")
            font.family: root.face
            font.pixelSize: root.unit * 0.9
            echoMode: field.secret ? TextInput.Password : TextInput.Normal
            passwordCharacter: root.textMode ? "*" : "●"
            clip: true
            onAccepted: field.accepted()
        }
    }

    component Push: Rectangle {
        id: push
        property string text: ""
        property bool strong: false
        signal clicked()
        activeFocusOnTab: true
        height: root.unit * 1.9
        radius: Math.min(root.radius, 8)
        color: strong ? g.v("accent", "#2dd4bf") : (area.containsMouse || activeFocus ? g.v("field", "#25282c") : "transparent")
        border.width: root.line
        border.color: activeFocus || strong ? g.v("accent", "#2dd4bf") : g.v("border", "#3a3f46")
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
            color: push.strong ? g.v("onAccent", "#0b1211") : g.v("text", "#eceff3")
            font.family: root.face
            font.pixelSize: root.unit * 0.8
            font.bold: push.strong
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: push.clicked() }
    }
}
