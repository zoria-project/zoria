// CatUnits.qml — every systemd unit type (system or user manager).
import QtQuick

QtObject {
    id: self
    required property var admin

    function unitView(type, label) {
        return {
            key: type, label: label,
            columns: [{ t: "ACTIVE", w: 9 }, { t: "SUB", w: 10 }, { t: "STARTUP", w: 9 }, { t: "UNIT", w: 40 }, { t: "DESCRIPTION", w: 0 }],
            nameCol: 3,
            empty: "no " + type + " units",
            query: () => "systemctl" + admin.scopeFlag() + " list-units --type=" + type + " --all --no-legend --plain --no-pager; echo '#FILES'; "
                + "systemctl" + admin.scopeFlag() + " list-unit-files --type=" + type + " --no-legend --no-pager",
            parse: out => {
                const units = {}
                let files = false
                for (const line of out.split("\n")) {
                    if (line === "#FILES") { files = true; continue }
                    const p = line.trim().split(/\s+/)
                    if (p.length < 2 || p[0].indexOf("." + type) < 0) continue
                    if (!files) {
                        units[p[0]] = { unit: p[0], load: p[1], active: p[2], sub: p[3], desc: p.slice(4).join(" "), enabled: "" }
                    } else {
                        if (p[0].indexOf("@." + type) >= 0) continue
                        if (!units[p[0]]) units[p[0]] = { unit: p[0], load: "-", active: "inactive", sub: "dead", desc: "", enabled: "" }
                        units[p[0]].enabled = p[1]
                    }
                }
                const rank = u => u.active === "failed" ? 0 : (u.active === "active" ? 1 : 2)
                return Object.values(units)
                    .sort((a, b) => rank(a) - rank(b) || a.unit.localeCompare(b.unit))
                    .map(u => ({ cells: [u.active, u.sub, u.enabled || "-", u.unit, u.desc], data: u, alert: u.active === "failed" }))
            },
            rowActions: self.unitActions
        }
    }

    readonly property var unitActions: [
        { label: "START", cmd: r => admin.systemctl("start " + admin.q(r.unit)) },
        { label: "STOP", confirm: true, cmd: r => admin.systemctl("stop " + admin.q(r.unit)) },
        { label: "RESTART", cmd: r => admin.systemctl("restart " + admin.q(r.unit)) },
        { label: "ENABLE", cmd: r => admin.systemctl("enable " + admin.q(r.unit)) },
        { label: "DISABLE", confirm: true, cmd: r => admin.systemctl("disable " + admin.q(r.unit)) },
        { label: "STATUS", ro: true, cmd: r => "systemctl" + admin.scopeFlag() + " status " + admin.q(r.unit) + " --no-pager -l | head -n 40" },
        { label: "LOGS", ro: true, cmd: r => "journalctl" + admin.scopeFlag() + " -u " + admin.q(r.unit) + " -n 60 --no-pager" },
        { label: "UNIT FILE", ro: true, cmd: r => "systemctl" + admin.scopeFlag() + " cat " + admin.q(r.unit) + " --no-pager" },
        { label: "RELOAD", cmd: r => admin.systemctl("reload " + admin.q(r.unit)) },
        { label: "MASK", confirm: true, danger: true, cmd: r => admin.systemctl("mask " + admin.q(r.unit)) },
        { label: "UNMASK", cmd: r => admin.systemctl("unmask " + admin.q(r.unit)) },
        { label: "DEPENDENCIES", ro: true, cmd: r => "systemctl" + admin.scopeFlag() + " list-dependencies " + admin.q(r.unit) + " --no-pager | head -n 60" },
        { label: "RESET FAILED", cmd: r => admin.systemctl("reset-failed " + admin.q(r.unit)) },
        { label: "EDIT", terminal: true, cmd: r => (admin.opt.scope === "user" ? "systemctl --user edit --full " : "sudo systemctl edit --full ") + admin.q(r.unit) }
    ]

    readonly property var def: ({
        key: "units", label: "SYSTEMD",
        views: [
            self.unitView("service", "SERVICES"),
            self.unitView("socket", "SOCKETS"),
            {
                key: "timers", label: "TIMERS",
                columns: [{ t: "NEXT", w: 17 }, { t: "LEFT", w: 10 }, { t: "LAST", w: 17 }, { t: "TIMER", w: 34 }, { t: "ACTIVATES", w: 0 }],
                nameCol: 3,
                query: () => "systemctl" + admin.scopeFlag() + " list-timers --all -o json --no-pager",
                parse: out => {
                    let j = []
                    try { j = JSON.parse(out) } catch (e) { return [] }
                    return j.map(t => ({
                        cells: [admin.fmtUsec(t.next), admin.fmtLeft(t.next), admin.fmtUsec(t.last), t.unit, t.activates],
                        data: { unit: t.unit, activates: t.activates }
                    }))
                },
                rowActions: [
                    { label: "RUN NOW", cmd: r => admin.systemctl("start " + admin.q(r.activates)) },
                    { label: "ENABLE", cmd: r => admin.systemctl("enable --now " + admin.q(r.unit)) },
                    { label: "DISABLE", confirm: true, cmd: r => admin.systemctl("disable --now " + admin.q(r.unit)) },
                    { label: "STATUS", ro: true, cmd: r => "systemctl" + admin.scopeFlag() + " status " + admin.q(r.unit) + " " + admin.q(r.activates) + " --no-pager | head -n 40" },
                    { label: "LOGS", ro: true, cmd: r => "journalctl" + admin.scopeFlag() + " -u " + admin.q(r.activates) + " -n 40 --no-pager" },
                    { label: "UNIT FILE", ro: true, cmd: r => "systemctl" + admin.scopeFlag() + " cat " + admin.q(r.unit) + " " + admin.q(r.activates) + " --no-pager" }
                ],
                globalActions: [
                    { label: "CRONTAB", cmd: () => "crontab -l 2>&1 || true" }
                ]
            },
            self.unitView("target", "TARGETS"),
            self.unitView("mount", "MOUNTS"),
            self.unitView("automount", "AUTOMOUNTS"),
            self.unitView("swap", "SWAP"),
            self.unitView("path", "PATHS"),
            self.unitView("slice", "SLICES"),
            self.unitView("scope", "SCOPES"),
            self.unitView("device", "DEVICES")
        ],
        globalActions: [
            { label: "SYSTEM", active: () => admin.opt.scope === "system", js: () => admin.setOpt("scope", "system") },
            { label: "USER", active: () => admin.opt.scope === "user", js: () => admin.setOpt("scope", "user") },
            { label: "FAILED", cmd: () => "systemctl" + admin.scopeFlag() + " --failed --no-pager" },
            { label: "RESET ALL FAILED", cmd: () => admin.systemctl("reset-failed") },
            { label: "DAEMON-RELOAD", cmd: () => admin.systemctl("daemon-reload") },
            { label: "DEFAULT TARGET", cmd: () => "systemctl get-default" },
            { label: "FIND UNIT…", input: "pattern, e.g. *bluetooth*", cmd: (r, v) => "systemctl" + admin.scopeFlag() + " list-unit-files " + admin.q(v) + " --no-pager" },
            { label: "SECURITY", cmd: () => "systemd-analyze" + admin.scopeFlag() + " security --no-pager 2>&1 | head -n 40" }
        ]
    })
}
