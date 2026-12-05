// CatKernel.qml — kernel modules, boot and bootloader.
import QtQuick

QtObject {
    required property var admin
    readonly property var def: ({
        key: "kernel", label: "KERNEL & BOOT",
        columns: [{ t: "MODULE", w: 26 }, { t: "SIZE", w: 10 }, { t: "USED", w: 5 }, { t: "USED BY", w: 0 }],
        nameCol: 0,
        query: () => "lsmod | tail -n +2 | sort",
        parse: out => out.split("\n").filter(l => l.trim() !== "").map(l => {
            const p = l.trim().split(/\s+/)
            return { cells: [p[0], admin.sysmon.fmtBytes(Number(p[1])), p[2], p[3] || ""], data: { name: p[0] } }
        }),
        rowActions: [
            { label: "MODINFO", ro: true, cmd: r => "modinfo " + admin.q(r.name) },
            { label: "UNLOAD", confirm: true, danger: true, cmd: r => "pkexec modprobe -r " + admin.q(r.name) }
        ],
        globalActions: [
            { label: "KERNEL", cmd: () => "uname -a; echo; cat /proc/cmdline" },
            { label: "INSTALLED KERNELS", cmd: () => "pacman -Q | grep -E '^linux[^ ]* ' ; echo; ls -1 /boot" },
            { label: "BOOT TIME", cmd: () => "systemd-analyze; echo; systemd-analyze blame --no-pager | head -n 20" },
            { label: "BOOTS", cmd: () => "journalctl --list-boots --no-pager | tail -n 10" },
            { label: "BOOTLOADER", cmd: () => "bootctl status 2>/dev/null | head -n 30 || echo 'bootctl unavailable'" },
            { label: "LOAD MODULE…", input: "module name", cmd: (r, v) => "pkexec modprobe " + admin.q(v) },
            { label: "KERNEL ERRORS", cmd: () => "journalctl -k -b -p 3 --no-pager" },
            { label: "SYSCTL…", input: "key, e.g. vm.swappiness", cmd: (r, v) => "sysctl " + admin.q(v) }
        ]
    })
}
