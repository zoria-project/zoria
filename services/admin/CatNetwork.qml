// CatNetwork.qml — NetworkManager connections, live connection map, traceroute.
import QtQuick

QtObject {
    id: cat
    required property var admin
    readonly property string netmap: admin.helper("netmap")

    readonly property var def: ({
        key: "network", label: "NETWORK",
        globalActions: [
            { label: "IP ADDR", cmd: () => "ip -brief addr" },
            { label: "ROUTES", cmd: () => "ip route" },
            { label: "DNS", cmd: () => "resolvectl status 2>/dev/null | head -n 30 || cat /etc/resolv.conf" },
            { label: "PING", cmd: () => "ping -c 3 -W 2 1.1.1.1" }
        ],
        views: [
            {
                key: "connections", label: "CONNECTIONS",
                columns: [{ t: "STATE", w: 12 }, { t: "TYPE", w: 10 }, { t: "DEVICE", w: 12 }, { t: "CONNECTION", w: 0 }],
                nameCol: 3,
                query: () => "nmcli -t -f NAME,TYPE,DEVICE,STATE connection show",
                parse: out => out.split("\n").filter(l => l !== "").map(l => {
                    const p = admin.splitNm(l)
                    const type = (p[1] || "").replace("802-11-wireless", "wifi").replace("802-3-ethernet", "ethernet")
                    return { cells: [p[3] || "-", type, p[2] || "-", p[0]], data: { name: p[0], device: p[2], state: p[3] } }
                }),
                rowActions: [
                    { label: "CONNECT", cmd: r => "nmcli connection up id " + admin.q(r.name) },
                    { label: "DISCONNECT", confirm: true, cmd: r => "nmcli connection down id " + admin.q(r.name) },
                    { label: "DETAILS", ro: true, cmd: r => "nmcli connection show id " + admin.q(r.name) + " | grep -E '^(connection|ipv4|ipv6|IP4|IP6|GENERAL)\\.' | head -n 40" },
                    { label: "DELETE", confirm: true, danger: true, cmd: r => "nmcli connection delete id " + admin.q(r.name) }
                ],
                globalActions: [
                    { label: "LISTENING", cmd: () => "ss -tulpn 2>/dev/null | head -n 40" },
                    { label: "WIFI SCAN", cmd: () => "nmcli device wifi rescan 2>/dev/null; sleep 2; nmcli -f IN-USE,SSID,SIGNAL,SECURITY device wifi list" },
                    { label: "WIFI CONNECT…", input: "SSID", terminal: true, cmd: (r, v) => "nmcli --ask device wifi connect " + admin.q(v) }
                ]
            },
            {
                // process -> remote endpoints, refreshed every 3 s; ◆ marks new connections
                key: "map", label: "NET MAP", view: "text", align: "left",
                autoRefresh: 3000,
                query: () => cat.netmap + " map"
            },
            {
                key: "trace", label: "TRACE", view: "text", align: "left",
                query: () => cat.netmap + " trace " + admin.q(admin.opt.traceHost || "1.1.1.1"),
                globalActions: [
                    { label: "TARGET…", input: "host or IP", setOpt: "traceHost" },
                    { label: "RETRACE", js: () => admin.reload(false) }
                ]
            }
        ]
    })
}
