// SonarDetail.qml — the chosen host under SONAR's map: who talks to it and how much (the radar's look; the browser shows
// this in its third column), and what to do about it: block the host (staged for the firewall below; Apply asks for
// the password), take SONAR's own block away again, or open the window scanner on the program.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: detail
    property bool showText: true
    readonly property var h: Sonar.selectedHost
    spacing: 4
    visible: !!h

    Txt {
        visible: detail.showText
        Layout.fillWidth: true
        elide: Text.ElideRight
        text: detail.h ? (Theme.tonal ? detail.h.prog : detail.h.prog.toUpperCase()) + "  →  " + Sonar.label(detail.h) + "  :" + detail.h.ports.join(",") + (detail.h.service ? " " + detail.h.service : "") : ""
        font.bold: true
    }
    Txt {
        visible: detail.showText
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: detail.h ? "↓ " + Sonar.rate(detail.h.rateIn) + "   ↑ " + Sonar.rate(detail.h.rateOut) + "   ·   " + detail.h.conns + (detail.h.conns === 1 ? " connection" : " connections")
                         + (detail.h.rtt !== null ? "   ·   " + detail.h.rtt + " ms" : "") + "   ·   " + detail.h.ip
                         + "   ·   first seen " + Sonar.ago(detail.h.since) + (detail.h.system ? "   ·   another user's program" : "") : ""
        color: Theme.fgDim; font.pixelSize: Theme.fontSmall
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Btn {
            readonly property bool blocked: !!detail.h && Sonar.isBlocked(detail.h.ip)
            visible: !!detail.h && Sonar.firewall.present
            label: !detail.h ? "" : Sonar.isStaged(detail.h.ip) ? Theme.say("STAGED") : blocked ? Theme.say("UNBLOCK") : Theme.say("BLOCK HOST")
            danger: !blocked
            enabled: !!detail.h && !Sonar.isStaged(detail.h.ip)
            onClicked: Sonar.stage(detail.h.ip, Sonar.label(detail.h), blocked)
        }
        Btn {
            visible: !!detail.h && detail.h.pid > 0 && Nox.offered("sonar")
            label: Theme.say("ASK NOX")
            onClicked: Nox.aboutProgram(detail.h.pid, detail.h.prog, "talks to " + Sonar.label(detail.h) + " (" + detail.h.ip + "), " + detail.h.conns + " connection(s), "
                                        + "in " + Sonar.rate(detail.h.rateIn) + " out " + Sonar.rate(detail.h.rateOut) + ", first seen " + Sonar.ago(detail.h.since))
        }
        Btn {
            visible: !!detail.h && detail.h.pid > 0
            label: Theme.say("SCAN PROCESS")
            onClicked: { Scan.wantPid = detail.h.pid; if (!Ui.scanner) Ui.toggleScanner() }
        }
    }
}
