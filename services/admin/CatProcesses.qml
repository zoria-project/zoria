// CatProcesses.qml — top processes by CPU, auto refresh.
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "processes", label: "PROCESSES", autoRefresh: 3000,
        columns: [{ t: "PID", w: 8 }, { t: "USER", w: 10 }, { t: "CPU%", w: 6 }, { t: "MEM%", w: 6 }, { t: "RSS", w: 8 }, { t: "COMMAND", w: 0 }],
        nameCol: 5,
        query: () => "ps -eo pid=,user=,pcpu=,pmem=,rss=,comm= --sort=-pcpu | head -n 80",
        parse: out => out.split("\n").filter(l => l.trim() !== "").map(l => {
            const p = l.trim().split(/\s+/)
            const rss = admin.sysmon.fmtBytes(Number(p[4]) * 1024)
            return { cells: [p[0], p[1], p[2], p[3], rss, p.slice(5).join(" ")], data: { pid: p[0], user: p[1], comm: p.slice(5).join(" ") } }
        }),
        rowActions: [
            { label: "SIGTERM", confirm: true, cmd: r => admin.sudo("kill " + r.pid, r.user) },
            { label: "SIGKILL", confirm: true, danger: true, cmd: r => admin.sudo("kill -9 " + r.pid, r.user) },
            { label: "NICE +10", cmd: r => admin.sudo("renice -n 10 -p " + r.pid, r.user) },
            { label: "DETAILS", ro: true, cmd: r => "ps -o pid,ppid,user,etime,nlwp,args -p " + r.pid + "; ls -l /proc/" + r.pid + "/exe 2>&1" },
            { label: "OPEN FILES", ro: true, cmd: r => "ls -l /proc/" + r.pid + "/fd 2>&1 | head -n 40" }
        ],
        globalActions: [
            { label: "TOP MEMORY", cmd: () => "ps -eo pid,user,pmem,rss,comm --sort=-rss | head -n 15" },
            { label: "KILL BY NAME…", input: "process name", confirm: true, cmd: (r, v) => "pkill -x " + admin.q(v) + " && echo killed || echo 'no such process'" }
        ]
    })
}
