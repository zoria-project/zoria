// RavenPanel.qml — RAVEN (ROADMAP 27; services/Raven.qml): the computers on your network that run it, what waits for
// your answer, and what went across. A file chosen with "Send with RAVEN…" waits at the top until a computer is clicked.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "raven"
    defaultWidth: 560
    defaultHeight: 560
    minWidth: 420
    minHeight: 320
    subtitle: !Config.ravenOn ? "switched off: no port is open, nobody sees this computer"
        : Raven.me ? Raven.me.name + "  ·  " + Raven.peers.length + (Raven.peers.length === 1 ? " computer" : " computers") + " on the network" : "starting…"

    headerExtra: [
        Btn { label: "INBOX"; flat: true; fontSize: 10; onClicked: Raven.openInbox() },
        Btn { label: Config.ravenOn ? "ON" : "OFF"; fontSize: 10; active: Config.ravenOn; onClicked: Settings.set(Settings.schema.find(i => i.key === "ravenOn"), !Config.ravenOn) }
    ]
    property bool phoneShown: false
    Timer { interval: 5000; repeat: true; triggeredOnStart: true; running: root.visible && Config.ravenDrive; onTriggered: RavenDrive.refresh() }
    function fpText(fp) { return String(fp).slice(0, 16).replace(/(.{4})/g, "$1 ").trim() + " …" }

    Flickable {
        anchors.fill: parent
        contentHeight: col.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: col
            width: parent.width
            spacing: 10

            Txt { visible: Raven.lastError !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.critical; font.pixelSize: Theme.fontSmall; text: Raven.lastError }

            // ---- the drive: folders kept the same on your computers and the phone (services/RavenDrive.qml)
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Txt { text: Theme.say("THE DRIVE"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                Txt { Layout.fillWidth: true; elide: Text.ElideRight; color: RavenDrive.error !== "" ? Theme.critical : Theme.fgFaint; font.pixelSize: Theme.fontSmall; text: RavenDrive.summary }
                Btn { visible: Config.ravenDrive; label: root.phoneShown ? "HIDE THE CODE" : "ADD A PHONE"; flat: true; fontSize: 10
                      onClicked: { root.phoneShown = !root.phoneShown; if (root.phoneShown) RavenDrive.makeQr() } }
                Btn { label: Config.ravenDrive ? "ON" : "OFF"; fontSize: 10; active: Config.ravenDrive; onClicked: RavenDrive.setOn(!Config.ravenDrive) }
            }
            Rectangle {
                visible: root.phoneShown && Config.ravenDrive
                Layout.fillWidth: true
                implicitHeight: phoneRow.implicitHeight + 20
                color: Theme.bgAlt; border.width: 1; border.color: Theme.lineDim; radius: Math.min(Theme.radius, 6)
                RowLayout {
                    id: phoneRow
                    x: 10; y: 10; width: parent.width - 20
                    spacing: 12
                    Rectangle {                    // the code on white, whatever the look: phones read dark on light
                        implicitWidth: 168; implicitHeight: 168
                        color: "white"; radius: 4
                        Image {
                            anchors.fill: parent; anchors.margins: 6
                            visible: RavenDrive.qrReady
                            source: RavenDrive.qrReady ? "file://" + RavenDrive.qrPath + "?" + RavenDrive.qrRevision : ""
                            sourceSize: Qt.size(312, 312)
                            smooth: false
                            cache: false
                        }
                    }
                    Txt {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: Theme.fontSmall
                        text: "On the phone, in the Syncthing app: Add Device, then scan this code. The phone then asks to join; "
                            + "answer it in INDEX, under Drive, and share folders from a folder's right click there."
                            + (RavenDrive.state.id ? "\n\n" + String(RavenDrive.state.id).slice(0, 15) + "…" : "")
                    }
                }
            }

            // ---- someone wants to send you something
            Repeater {
                model: Raven.offers
                Rectangle {
                    id: off
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: offCol.implicitHeight + 20
                    color: "transparent"; border.width: 1; border.color: Theme.accent; radius: Math.min(Theme.radius, 8)
                    ColumnLayout {
                        id: offCol
                        x: 10; y: 10; width: parent.width - 20; spacing: 6
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.bold: true
                              text: off.modelData.kind === "drive" ? off.modelData.from + " wants to share RAVEN's drive with this computer"
                                  : off.modelData.from + " wants to send you " + off.modelData.files.map(f => f.name).join(", ") + "  ·  " + Raven.sizeText(off.modelData.total) }
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; color: off.modelData.known ? Theme.fgDim : Theme.fg; font.pixelSize: Theme.fontSmall
                              text: off.modelData.known ? "A computer you have accepted before  ·  " + root.fpText(off.modelData.fp)
                                  : "You have not met this computer. Its screen shows six digits now: accept only if they are " + off.modelData.code + "." }
                        RowLayout {
                            spacing: 8
                            Btn { label: "ACCEPT"; active: true; onClicked: Raven.accept(off.modelData.id) }
                            Btn { label: "REFUSE"; onClicked: Raven.refuse(off.modelData.id) }
                        }
                    }
                }
            }
            // ---- your own sending to a computer not met before
            Repeater {
                model: Raven.confirms
                Rectangle {
                    id: con
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: conCol.implicitHeight + 20
                    color: "transparent"; border.width: 1; border.color: Theme.accent; radius: Math.min(Theme.radius, 8)
                    ColumnLayout {
                        id: conCol
                        x: 10; y: 10; width: parent.width - 20; spacing: 6
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.bold: true; text: "First time sending to " + con.modelData.to }
                        Txt { Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall
                              text: "Its screen will show six digits. Go on only if they are " + con.modelData.code + ": then it is the computer you mean, and it is remembered." }
                        RowLayout {
                            spacing: 8
                            Btn { label: "THEY MATCH: SEND"; active: true; onClicked: Raven.proceed(con.modelData.id) }
                            Btn { label: "CANCEL"; onClicked: Raven.cancel(con.modelData.id) }
                        }
                    }
                }
            }

            // ---- what is waiting to be sent, and to whom
            Txt { visible: Raven.pending.length > 0; Layout.fillWidth: true; wrapMode: Text.Wrap
                  text: "Send " + Raven.pending.map(p => String(p).split("/").pop()).join(", ") + " to:" }
            Txt { text: Theme.say("ON YOUR NETWORK"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            Txt { visible: Raven.peers.length === 0; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall
                  text: Config.ravenOn ? "No other computer with RAVEN switched on is on this network now." : "Switch RAVEN on to see them and to be seen." }
            Repeater {
                model: Raven.peers
                RowLayout {
                    id: peer
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Txt { text: peer.modelData.name; font.bold: true }
                        Txt { color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; text: peer.modelData.addr + "  ·  " + (peer.modelData.known ? "met before" : "not met yet") + "  ·  " + root.fpText(peer.modelData.fp) }
                    }
                    Btn { visible: Config.ravenDrive && RavenDrive.running; label: "SHARE THE DRIVE"; flat: true; fontSize: 10
                          Accessible.name: "Share RAVEN's drive with " + peer.modelData.name; onClicked: Raven.shareDrive(peer.modelData.id) }
                    Btn { visible: peer.modelData.known; label: "FORGET"; flat: true; fontSize: 10; onClicked: Raven.forget(peer.modelData.fp) }
                    Btn { visible: Raven.pending.length > 0; label: "SEND"; active: true; fontSize: 10; onClicked: Raven.sendTo(peer.modelData.id) }
                }
            }
            Btn { visible: Raven.pending.length > 0; label: "CANCEL"; flat: true; fontSize: 10; onClicked: Raven.pending = [] }

            // ---- what went across
            Txt { visible: Raven.transfers.length > 0; text: Theme.say("TRANSFERS"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            Repeater {
                model: Raven.transfers.slice().reverse()
                ColumnLayout {
                    id: tr
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Txt { Layout.fillWidth: true; elide: Text.ElideMiddle; font.pixelSize: Theme.fontSmall
                              color: tr.modelData.state === "failed" ? Theme.critical : Theme.fg
                              text: (tr.modelData.way === "in" ? "↓ " : "↑ ") + (tr.modelData.folder ? Theme.g(0xF024B) + " " : "") + (tr.modelData.label || "…")
                                    + (tr.modelData.state === "failed" ? "  ·  " + tr.modelData.text : tr.modelData.state === "done" ? "  ·  done" : "") }
                        Btn { visible: tr.modelData.way === "in" && tr.modelData.state === "done"; label: "OPEN"; flat: true; fontSize: 10; onClicked: Raven.openReceived(tr.modelData) }
                    }
                    Rectangle {
                        visible: tr.modelData.state === "going" && tr.modelData.total > 0
                        Layout.fillWidth: true; height: 3; color: Theme.bgRaised
                        Rectangle { width: parent.width * Math.min(1, tr.modelData.done / Math.max(1, tr.modelData.total)); height: parent.height; color: Theme.accent }
                    }
                }
            }
        }
    }
}
