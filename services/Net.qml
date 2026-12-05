// Net.qml — NetworkManager (nmcli): active connection, Wi-Fi radio, scan, connect, ethernet.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    property string name: ""          // active connection name
    property string type: ""          // wifi / ethernet / ""
    readonly property bool online: name !== ""
    property bool wifiEnabled: true
    property string wifiDevice: ""
    property var networks: []         // [{ ssid, signal, secure, active }]
    property var ethernet: []         // [{ device, state, connection }]
    property bool scanning: false
    property bool scannedOnce: false
    property string busySsid: ""
    property string error: ""
    property string needsPassword: "" // SSID that asked for a password

    function split(line) {
        const out = []
        let cur = ""
        for (let i = 0; i < line.length; i++) {
            const c = line[i]
            if (c === "\\" && i + 1 < line.length) { cur += line[++i]; continue }
            if (c === ":") { out.push(cur); cur = ""; continue }
            cur += c
        }
        out.push(cur)
        return out
    }

    function refresh() { if (!stateProc.running) stateProc.running = true }
    function prepare() {
        refresh()
        if (wifiEnabled) scan()
    }
    function scan() {
        if (scanProc.running) return
        scanning = true
        scanProc.running = true
    }
    function setWifi(on) {
        Quickshell.execDetached(["nmcli", "radio", "wifi", on ? "on" : "off"])
        wifiEnabled = on
        later.restart()
    }
    function connect(ssid, password) {
        if (connectProc.running) return
        error = ""
        busySsid = ssid
        needsPassword = ""
        connectProc.ssid = ssid
        connectProc.password = String(password || "")
        connectProc.command = ["sh", "-c",
            "nmcli connection up id " + q(ssid) + " >/dev/null 2>&1 || nmcli --ask device wifi connect " + q(ssid) + " 2>&1"]
        connectProc.running = true
    }
    function disconnectDevice(dev) {
        Quickshell.execDetached(["nmcli", "device", "disconnect", dev])
        later.restart()
    }
    function connectDevice(dev) {
        Quickshell.execDetached(["nmcli", "device", "connect", dev])
        later.restart()
    }
    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }

    Process {
        id: stateProc
        command: ["sh", "-c", "nmcli -t -f TYPE,STATE,CONNECTION,DEVICE device; echo '#RADIO'; nmcli radio wifi"]
        stdout: StdioCollector {
            onStreamFinished: {
                const parts = text.split("#RADIO")
                let n = "", t = "", wdev = ""
                const eth = []
                for (const line of parts[0].split("\n")) {
                    const p = root.split(line)
                    if (p.length < 4) continue
                    if (p[0] === "wifi" && wdev === "") wdev = p[3]
                    if (p[0] === "ethernet") eth.push({ device: p[3], state: p[1], connection: p[2] })
                    if (p[1] !== "connected" || (p[0] !== "wifi" && p[0] !== "ethernet")) continue
                    if (t === "ethernet") continue
                    t = p[0]
                    n = p[2]
                }
                root.name = n
                root.type = t
                root.wifiDevice = wdev
                root.ethernet = eth
                root.wifiEnabled = (parts[1] || "").trim() === "enabled"
            }
        }
    }

    Process {
        id: scanProc
        command: ["nmcli", "-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list", "--rescan", "yes"]
        stdout: StdioCollector {
            onStreamFinished: {
                const seen = {}
                const list = []
                for (const line of text.split("\n")) {
                    const p = root.split(line)
                    if (p.length < 4 || p[1] === "") continue
                    const net = { ssid: p[1], signal: Number(p[2]) || 0, secure: p[3] !== "" && p[3] !== "--", active: p[0] === "*" }
                    if (seen[net.ssid] && !net.active) continue
                    seen[net.ssid] = true
                    list.push(net)
                }
                list.sort((a, b) => (b.active - a.active) || (b.signal - a.signal))
                root.networks = list
                root.scanning = false
                root.scannedOnce = true
            }
        }
        onExited: {
            root.scanning = false
            root.scannedOnce = true
        }
    }

    Process {
        id: connectProc
        property string ssid: ""
        property string password: ""
        stdinEnabled: true
        onStarted: {
            // Feed the secret over the pipe: never expose it in argv, the environment or a file.
            if (password !== "") write(password + "\n")
            password = ""
        }
        stdout: StdioCollector { id: connectOut }
        onExited: (code, status) => {
            root.busySsid = ""
            if (code !== 0) {
                const msg = connectOut.text.trim()
                if (/secrets|password|802-11-wireless-security/i.test(msg)) root.needsPassword = connectProc.ssid
                else root.error = msg.split("\n").pop() || ("nmcli exit " + code)
            }
            later.restart()
            root.scan()
        }
    }

    // NetworkManager says when something changes (nmcli monitor, one process for the whole session): the state is read
    // then, not every 10 s. A slow read stays as a safety net, and as the only source when the monitor cannot run.
    Process {
        id: monitor
        running: !Debug.off("dbus")
        command: ["nmcli", "monitor"]
        stdout: SplitParser { onRead: line => later.restart() }
        onExited: restartMonitor.start()
    }
    Timer { id: restartMonitor; interval: 15000; onTriggered: monitor.running = true }
    Timer { id: later; interval: 800; onTriggered: root.refresh() }
    Timer { interval: monitor.running ? 60000 : 10000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.refresh() }
    // Warm the list before the first popup open. Without this, its first layout is built
    // against an empty model and only the second open gets the completed scan.
    Timer { interval: 700; running: true; repeat: false; onTriggered: { if (root.wifiEnabled) root.scan() } }
}
