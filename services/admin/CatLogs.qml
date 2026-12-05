// CatLogs.qml — journal of the current boot.
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "logs", label: "LOGS",
        columns: [{ t: "TIME", w: 9 }, { t: "SOURCE", w: 22 }, { t: "MESSAGE", w: 0 }],
        nameCol: 1,
        query: () => "journalctl -b -p " + admin.opt.prio + " -n 300 --no-pager -o short-iso --reverse",
        parse: out => out.split("\n").filter(l => /^\d{4}-/.test(l)).map(l => {
            const p = l.split(" ")
            const time = (p[0].split("T")[1] || "").slice(0, 8)
            const ident = (p[2] || "").replace(/:$/, "")
            return { cells: [time, ident, p.slice(3).join(" ")], data: { ident: ident.replace(/\[\d+\]$/, "") } }
        }),
        rowActions: [
            { label: "SHOW SOURCE", ro: true, cmd: r => "journalctl -b -t " + admin.q(r.ident) + " -n 40 --no-pager" }
        ],
        globalActions: [
            { label: "ERRORS", active: () => admin.opt.prio === "3", js: () => admin.setOpt("prio", "3") },
            { label: "WARNINGS", active: () => admin.opt.prio === "4", js: () => admin.setOpt("prio", "4") },
            { label: "ALL", active: () => admin.opt.prio === "6", js: () => admin.setOpt("prio", "6") },
            { label: "KERNEL", cmd: () => "journalctl -k -b -p 4 -n 50 --no-pager" },
            { label: "PREVIOUS BOOT", cmd: () => "journalctl -b -1 -p 3 -n 50 --no-pager" },
            { label: "FOLLOW", terminal: true, cmd: () => "journalctl -f" },
            { label: "DISK USAGE", cmd: () => "journalctl --disk-usage" }
        ]
    })
}
