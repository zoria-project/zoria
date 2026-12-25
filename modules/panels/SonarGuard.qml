// SonarGuard.qml — the other half of SONAR: what on this computer waits for others to connect and whether anyone can
// reach it (the firewall's say included), and the firewall itself: on or off, what it does by default each way, its
// rules (SONAR's own marked), and what is staged to change, with Apply (pkexec: the system asks for the password, one
// question per rule) and Revert.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

GridLayout {
    id: guard
    columns: width > 640 ? 2 : 1
    columnSpacing: 14
    rowSpacing: 10
    readonly property color warn: Theme.critical

    component Head: Txt { color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }

    ColumnLayout {                                      // who listens
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        spacing: 3
        Head { text: Theme.say("WHO LISTENS") }
        Txt { visible: Sonar.listen.length === 0; text: Sonar.ready ? "nothing waits for connections" : "…"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
        Repeater {
            model: Sonar.listen.slice(0, 10)
            delegate: RowLayout {
                required property var modelData
                readonly property bool risky: modelData.verdict === "open" || modelData.verdict === "unguarded"
                Layout.fillWidth: true
                spacing: 6
                Rectangle { width: 7; height: 7; radius: 4; color: parent.risky ? guard.warn : modelData.verdict === "limited" ? Theme.amber : "transparent"; border.width: 1; border.color: parent.risky ? guard.warn : Theme.fgDim }
                Txt { Layout.preferredWidth: 92; text: ":" + modelData.port + "/" + modelData.proto; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall }
                Txt { Layout.preferredWidth: 96; text: modelData.prog + (modelData.service ? " " + modelData.service : ""); elide: Text.ElideRight; font.pixelSize: Theme.fontSmall }
                Txt { Layout.fillWidth: true; text: Sonar.verdictWords[modelData.verdict] || modelData.verdict; elide: Text.ElideRight; color: parent.risky ? guard.warn : Theme.fgDim; font.pixelSize: Theme.fontSmall }
            }
        }
        Txt { visible: Sonar.listen.length > 10; text: "and " + (Sonar.listen.length - 10) + " more"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
    }

    ColumnLayout {                                      // the firewall
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        spacing: 3
        Head { text: Theme.say("FIREWALL") + (Sonar.firewall.tool ? "  ·  " + Sonar.firewall.tool : "") }
        Txt {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontSmall
            color: Sonar.firewall.present && !Sonar.firewall.active ? guard.warn : Theme.fg
            text: !Sonar.ready ? "…" : !Sonar.firewall.present ? "No firewall FATHOM can read (ufw is not installed)."
                : !Sonar.firewall.active ? "ufw is off: everything that listens can be reached."
                : "On.  Incoming: " + Sonar.firewall.incoming + "   ·   Outgoing: " + Sonar.firewall.outgoing
        }
        Repeater {
            model: Sonar.firewall.rules || []
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 6
                Txt { Layout.fillWidth: true; text: modelData.text; elide: Text.ElideRight; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                      color: modelData.action === "deny" || modelData.action === "reject" ? Theme.fg : Theme.fgDim }
                Txt { visible: modelData.ours; text: Theme.say("FATHOM"); color: Theme.fgFaint; font.pixelSize: 9 }
            }
        }
        Txt { visible: Sonar.firewall.present && (Sonar.firewall.rules || []).length === 0 && Sonar.ready; text: "no rules of your own"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }

        // what Apply will do
        Repeater {
            model: Sonar.staged
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 6
                Txt { Layout.fillWidth: true; elide: Text.ElideRight; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                      text: (modelData.undo ? "− " : "+ ") + "deny out to " + modelData.ip + (modelData.label !== modelData.ip ? "  (" + modelData.label + ")" : "")
                      color: modelData.undo ? Theme.fgDim : guard.warn }
                Btn { label: "×"; flat: true; fontSize: 10; onClicked: Sonar.unstage(modelData.ip) }
            }
        }
        Flow {
            visible: Sonar.staged.length > 0
            Layout.fillWidth: true
            spacing: 6
            Btn { label: Theme.say("REVERT"); enabled: !Sonar.applying; onClicked: Sonar.revert() }
            Btn { label: Sonar.applying ? Theme.say("APPLYING…") : Theme.say("APPLY") + (Sonar.questions > 1 ? " (" + Sonar.questions + " questions)" : ""); active: true; enabled: !Sonar.applying; onClicked: Sonar.apply() }
        }
        Txt { visible: Sonar.applyNote !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap; text: Sonar.applyNote; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
    }
}
