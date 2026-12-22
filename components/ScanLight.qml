// ScanLight.qml — a picture in one ink with faint scan lines (portrait-scan.frag), as GHOST's lock screen draws yours twice:
// dim, and bright under the beam (GhostScan.qml). A file of its own: written inside GhostScan.qml under the name of a
// service (Scan), it kept a running shell from loading the new version when the package was updated (2026-12-22).
import QtQuick
import qs.config

ShaderEffect {
    property var source
    property color ink
    property color faint: ink
    property real cells: 1
    property real beam: -1
    property real flip: Theme.fg.hslLightness < 0.5 ? 1 : 0
    fragmentShader: "portrait-scan.frag.qsb"
}
