// NetPanel.qml — SONAR: who your programs talk to (a sonar in most looks, a column browser in the inspector look; the
// chosen host can be blocked), what on this computer can be reached and what the firewall says (PRESETS D31), then the
// live traffic per interface with 2-minute graphs and the addresses.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.settings

FloatingPanel {
    id: root
    key: "net"
    defaultWidth: 720
    defaultHeight: 780
    minWidth: 420
    minHeight: 300

    readonly property var shownIfaces: NetMon.ifaces.filter(i => NetMon.showVirtual || i.type !== "virt")
    readonly property real totalRx: NetMon.ifaces.reduce((s, i) => s + i.rxRate, 0)
    readonly property real totalTx: NetMon.ifaces.reduce((s, i) => s + i.txRate, 0)
    subtitle: "↓ " + NetMon.rate(totalRx) + "   ↑ " + NetMon.rate(totalTx)
        + (Config.netAlertMbps > 0 ? "   ·   alert > " + Config.netAlertMbps + " Mb/s up" : "")

    headerExtra: [
        Btn { label: NetMon.showVirtual ? "ALL IFACES" : "PHYSICAL"; flat: true; fontSize: 10; onClicked: NetMon.showVirtual = !NetMon.showVirtual }
    ]

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: col.implicitHeight
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            width: parent.width
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Txt {
                    id: noticesLabel
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "Notify me about new hosts"
                    color: Theme.fg
                }
                SettingSwitch {
                    objectName: "sonarNotices"
                    Accessible.name: noticesLabel.text
                    checked: Config.sonarNewHosts
                    onToggled: Settings.setConfig("sonarNewHosts", !checked)
                }
            }

            // ------------------------------------------------ the map
            Txt { text: Theme.say("WHO YOUR PROGRAMS TALK TO"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            Loader {
                Layout.fillWidth: true
                Layout.preferredHeight: item ? item.implicitHeight : 0
                sourceComponent: Config.scannerStyle === "inspector" ? browserView : radarView
            }
            Component { id: radarView; SonarRadar {} }
            Component { id: browserView; SonarBrowser {} }
            Txt {
                visible: Config.scannerStyle !== "inspector"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "distance = round trip   ·   red = reached for the first time in the last ten minutes   ·   dim = your own network"
                color: Theme.fgFaint; font.pixelSize: 10
            }
            SonarDetail { Layout.fillWidth: true; showText: Config.scannerStyle !== "inspector" }
            Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; height: 1; color: Theme.lineDim }
            SonarGuard { Layout.fillWidth: true }
            Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; height: 1; color: Theme.lineDim }

            Txt { visible: NetMon.ifaces.length === 0; text: "sampling /sys/class/net …"; color: Theme.fgFaint }

            // ------------------------------------------------ interfaces
            Repeater {
                model: root.shownIfaces
                Rectangle {
                    id: card
                    required property var modelData
                    readonly property var i: modelData
                    readonly property real scaleMax: Math.max(1024, ...i.rxHist, ...i.txHist)
                    Layout.fillWidth: true
                    implicitHeight: inner.implicitHeight + 16
                    color: "transparent"
                    border.width: 1
                    border.color: i.state === "up" ? Theme.lineDim : Theme.bgRaised

                    ColumnLayout {
                        id: inner
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 8
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            Txt { text: card.i.name; font.bold: true }
                            Txt {
                                text: card.i.type + " · " + card.i.state + (card.i.signal >= 0 ? " · signal " + Math.min(100, card.i.signal) + "%" : "")
                                color: card.i.state === "up" ? Theme.fgDim : Theme.fgFaint
                                font.pixelSize: Theme.fontSmall
                            }
                            Txt {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignRight
                                text: NetMon.addrs[card.i.name] || ""
                                color: Theme.fgFaint
                                font.pixelSize: 10
                                elide: Text.ElideLeft
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 18
                            Txt { text: "↓ " + NetMon.rate(card.i.rxRate); font.family: Theme.fontDisplay; font.pixelSize: 20 }
                            Txt { text: "↑ " + NetMon.rate(card.i.txRate); font.family: Theme.fontDisplay; font.pixelSize: 20; color: Theme.amber }
                            Item { Layout.fillWidth: true }
                            Txt {
                                text: "total ↓" + NetMon.bytes(card.i.rx) + " ↑" + NetMon.bytes(card.i.tx) + "   peak ↓" + NetMon.rate(card.i.peakRx) + " ↑" + NetMon.rate(card.i.peakTx)
                                color: Theme.fgFaint
                                font.pixelSize: 10
                            }
                        }

                        // download (white) and upload (amber) on the same scale
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54
                            visible: card.i.state === "up" || card.i.rxHist.some(v => v > 0)
                            Rectangle { anchors.fill: parent; color: Theme.bg; border.width: 1; border.color: Theme.bgRaised }
                            Sparkline { anchors.fill: parent; anchors.margins: 2; values: card.i.rxHist; maxValue: card.scaleMax }
                            Sparkline { anchors.fill: parent; anchors.margins: 2; values: card.i.txHist; maxValue: card.scaleMax; lineColor: Theme.amber }
                            Txt { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 3; text: NetMon.rate(card.scaleMax); font.pixelSize: 9; color: Theme.fgFaint }
                        }
                    }
                }
            }

            // ------------------------------------------------ routing
            Txt {
                Layout.topMargin: 4
                Layout.fillWidth: true
                text: "gateway " + (NetMon.gateway || "—") + "   ·   dns " + (NetMon.dns || "—")
                color: Theme.fgFaint
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.WrapAnywhere
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Btn { label: "REFRESH INFO"; fontSize: 10; onClicked: NetMon.infoPending = true }
                Btn { label: "NET MAP ↗"; fontSize: 10; onClicked: { const i = Admin.categories.findIndex(c => c.key === "network"); if (i >= 0) { Admin.selectCategory(i); Admin.selectView(1) } if (!Ui.admin) Ui.toggleAdmin() } }
                Btn { label: "TRACEROUTE ↗"; fontSize: 10; onClicked: { const i = Admin.categories.findIndex(c => c.key === "network"); if (i >= 0) { Admin.selectCategory(i); Admin.selectView(2) } if (!Ui.admin) Ui.toggleAdmin() } }
            }
        }
    }
}
