// CatSnapshots.qml — system snapshots (snapper on btrfs): list, take one, see what changed, delete, roll back.
// Reading the list needs root, so it loads on demand like the firewall rules. A rollback makes the chosen snapshot the
// default subvolume for the next boot; nothing changes in the running system until you restart.
import QtQuick

QtObject {
    required property var admin
    readonly property string sn: "snapper -c root"
    readonly property var def: ({
        key: "snapshots", label: "SNAPSHOTS", requires: ["snapper"], rootQuery: true,
        hint: "reading snapshots needs root — press ^R or LOAD",
        columns: [{ t: "#", w: 6 }, { t: "TYPE", w: 8 }, { t: "DATE", w: 22 }, { t: "CLEANUP", w: 10 }, { t: "DESCRIPTION", w: 0 }],
        nameCol: 4,
        empty: "no snapshots yet — CREATE… takes one",
        query: () => "pkexec " + sn + " --csvout --separator '|' list --columns number,type,date,cleanup,description",
        info: out => { const n = out.split("\n").filter(l => /^\d+\|/.test(l) && !/^0\|/.test(l)).length; return n + " snapshot" + (n === 1 ? "" : "s") },
        parse: out => out.split("\n").filter(l => /^\d+\|/.test(l) && !/^0\|/.test(l)).map(l => {
            const p = l.split("|")
            return { cells: [p[0], p[1] || "", p[2] || "", p[3] || "", p.slice(4).join("|")], data: { num: p[0] } }
        }).reverse(),
        rowActions: [
            { label: "WHAT CHANGED", ro: true, cmd: r => "pkexec " + sn + " status " + r.num + "..0 | head -n 80" },
            { label: "DELETE", confirm: true, danger: true, reloadRoot: true, cmd: r => "pkexec " + sn + " delete " + r.num },
            { label: "ROLL BACK TO THIS", confirm: true, danger: true, terminal: true,
              cmd: r => "echo 'Rolling back to snapshot " + r.num + ". The running system stays as it is until you restart.'; sudo " + sn + " rollback " + r.num + " && echo 'Done. Restart to boot into it.'" }
        ],
        globalActions: [
            { label: "LOAD", js: () => admin.reload(false) },
            { label: "CREATE…", input: "what this snapshot is for", reloadRoot: true, cmd: (r, v) => "pkexec " + sn + " create --cleanup-algorithm number --description " + admin.q(v) + " && echo created" },
            { label: "CLEAN UP", confirm: true, reloadRoot: true, cmd: () => "pkexec " + sn + " cleanup number && echo 'old snapshots removed by the number rule'" },
            { label: "SPACE USED", cmd: () => "pkexec btrfs filesystem du -s /.snapshots 2>/dev/null || echo 'could not measure /.snapshots'" },
            { label: "BTRFS ASSISTANT", when: () => admin.has("btrfs-assistant"), cmd: () => "btrfs-assistant-launcher >/dev/null 2>&1 & echo opened" }
        ]
    })
}
