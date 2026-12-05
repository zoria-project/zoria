// CatPackages.qml — pacman: pending updates and maintenance.
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "packages", label: "PACKAGES",
        columns: [{ t: "PACKAGE", w: 32 }, { t: "INSTALLED", w: 24 }, { t: "AVAILABLE", w: 0 }],
        nameCol: 0,
        empty: "system is up to date",
        query: () => "if command -v checkupdates >/dev/null; then checkupdates; else echo 'checkupdates missing (pacman-contrib)'; fi; true",
        parse: out => out.split("\n").filter(l => l.indexOf("->") > 0).map(l => {
            const p = l.trim().split(/\s+/)
            return { cells: [p[0], p[1], p[3] || ""], data: { pkg: p[0] } }
        }),
        rowActions: [
            { label: "INFO", ro: true, cmd: r => "pacman -Qi " + admin.q(r.pkg) }
        ],
        globalActions: [
            { label: "UPGRADE", terminal: true, cmd: () => "if command -v paru >/dev/null; then paru -Syu; elif command -v yay >/dev/null; then yay -Syu; else sudo pacman -Syu; fi" },
            { label: "SEARCH…", input: "package name", cmd: (r, v) => "pacman -Ss " + admin.q(v) + " | head -n 40" },
            { label: "INSTALL…", input: "package name", terminal: true, cmd: (r, v) => "sudo pacman -S " + admin.q(v) },
            { label: "REMOVE…", input: "package name", terminal: true, cmd: (r, v) => "sudo pacman -Rns " + admin.q(v) },
            { label: "OWNER OF…", input: "file path", cmd: (r, v) => "pacman -Qo " + admin.q(v) },
            { label: "ORPHANS", cmd: () => "pacman -Qdtq || echo 'no orphaned packages'" },
            { label: "REMOVE ORPHANS", terminal: true, cmd: () => "sudo pacman -Rns $(pacman -Qdtq)" },
            { label: "CACHE SIZE", cmd: () => "du -sh /var/cache/pacman/pkg" },
            { label: "CLEAN CACHE", confirm: true, cmd: () => "pkexec paccache -rk2" },
            { label: "HISTORY", cmd: () => "grep -E '\\[ALPM\\] (installed|upgraded|removed)' /var/log/pacman.log | tail -n 30" }
        ]
    })
}
