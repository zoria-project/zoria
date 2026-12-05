// CatFirewall.qml — ufw rules (reading them needs root, so they load on demand).
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "firewall", label: "FIREWALL", requires: ["ufw"], rootQuery: true,
        hint: "reading ufw rules needs root — press ^R or LOAD RULES",
        columns: [{ t: "#", w: 5 }, { t: "TO", w: 28 }, { t: "ACTION", w: 12 }, { t: "FROM", w: 0 }],
        nameCol: 1,
        query: () => "pkexec ufw status numbered",
        info: out => { const m = out.match(/Status:\s*(\w+)/); return m ? "ufw " + m[1] : "" },
        parse: out => out.split("\n").map(l => l.match(/^\[\s*(\d+)\]\s+(.+?)\s{2,}(ALLOW|DENY|REJECT|LIMIT)(\s+(?:IN|OUT|FWD))?\s+(.*)$/))
            .filter(m => m !== null)
            .map(m => ({ cells: [m[1], m[2], m[3] + (m[4] || ""), m[5]], data: { num: m[1], to: m[2] } })),
        rowActions: [
            { label: "DELETE RULE", confirm: true, danger: true, reloadRoot: true, cmd: r => "pkexec ufw --force delete " + r.num }
        ],
        globalActions: [
            { label: "LOAD RULES", js: () => admin.reload(false) },
            { label: "ENABLE", cmd: () => "pkexec ufw --force enable" },
            { label: "DISABLE", confirm: true, danger: true, cmd: () => "pkexec ufw disable" },
            { label: "ALLOW…", input: "port/proto or service (e.g. 22/tcp)", cmd: (r, v) => "pkexec ufw allow " + admin.q(v) },
            { label: "DENY…", input: "port/proto or service", cmd: (r, v) => "pkexec ufw deny " + admin.q(v) },
            { label: "LIMIT SSH", cmd: () => "pkexec ufw limit ssh" },
            { label: "VERBOSE", cmd: () => "pkexec ufw status verbose" },
            { label: "NFT RULESET", when: () => admin.has("nft"), cmd: () => "pkexec nft list ruleset" }
        ]
    })
}
