// CatHardware.qml — PCI and USB devices, sensors and friends.
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "hardware", label: "HARDWARE",
        columns: [{ t: "BUS", w: 5 }, { t: "ADDRESS", w: 10 }, { t: "ID", w: 11 }, { t: "DEVICE", w: 0 }],
        nameCol: 3,
        query: () => "lspci -nn 2>/dev/null | sed 's/^/PCI|/'; lsusb 2>/dev/null | sed 's/^/USB|/'",
        parse: out => out.split("\n").filter(l => l.indexOf("|") > 0).map(l => {
            const bus = l.slice(0, 3)
            const rest = l.slice(4)
            if (bus === "PCI") {
                const addr = rest.split(" ")[0]
                const desc = rest.slice(addr.length + 1)
                const id = (desc.match(/\[([0-9a-f]{4}:[0-9a-f]{4})\]/) || ["", ""])[1]
                return { cells: ["PCI", addr, id, desc.replace(/\s*\[[0-9a-f]{4}:[0-9a-f]{4}\]/, "")], data: { bus: "PCI", addr: addr } }
            }
            const m = rest.match(/^Bus (\d+) Device (\d+): ID ([0-9a-f]{4}:[0-9a-f]{4})\s*(.*)$/)
            if (!m) return null
            return { cells: ["USB", m[1] + ":" + m[2], m[3], m[4]], data: { bus: "USB", addr: m[1] + ":" + m[2] } }
        }).filter(r => r !== null),
        rowActions: [
            { label: "DETAILS", ro: true, cmd: r => r.bus === "PCI" ? "lspci -vk -s " + admin.q(r.addr) : "lsusb -v -s " + admin.q(r.addr) + " 2>/dev/null | head -n 60" }
        ],
        globalActions: [
            { label: "SENSORS", cmd: () => "sensors" },
            { label: "CPU", cmd: () => "lscpu" },
            { label: "MEMORY", cmd: () => "free -h; echo; swapon --show" },
            { label: "GPU", cmd: () => "lspci -k | grep -EA3 'VGA|3D|Display'" },
            { label: "DISKS", cmd: () => "lsblk -d -o NAME,MODEL,SIZE,ROTA,TRAN" },
            { label: "INPUT DEVICES", cmd: () => "grep -E '^N:' /proc/bus/input/devices | cut -d'\"' -f2" },
            { label: "USB TREE", cmd: () => "lsusb -t" }
        ]
    })
}
