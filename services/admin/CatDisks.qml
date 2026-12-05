// CatDisks.qml — disk management: devices, filesystems, SMART, btrfs.
import QtQuick

QtObject {
    id: self
    required property var admin

    function q(s) { return admin.q(s) }

    readonly property var def: ({
        key: "disks", label: "DISKS",
        views: [
            // ---------------------------------------------------------------- devices
            {
                key: "devices", label: "DEVICES",
                columns: [{ t: "DEVICE", w: 22 }, { t: "TYPE", w: 6 }, { t: "FS", w: 11 }, { t: "LABEL", w: 14 }, { t: "SIZE", w: 8 }, { t: "USE", w: 5 }, { t: "MOUNTPOINT", w: 0 }],
                nameCol: 0,
                query: () => "lsblk -J -o NAME,PATH,SIZE,TYPE,FSTYPE,LABEL,MOUNTPOINT,FSUSE%,MODEL,TRAN",
                parse: out => {
                    const rows = []
                    let j = null
                    try { j = JSON.parse(out) } catch (e) { return rows }
                    const walk = (list, depth, parentDisk) => {
                        for (const d of (list || [])) {
                            const disk = d.type === "disk" ? d.path : parentDisk
                            const name = (depth > 0 ? "  ".repeat(depth - 1) + "└─" : "") + d.name
                            const label = d.type === "disk" ? (d.model || "") : (d.label || "")
                            rows.push({
                                cells: [name, d.type || "", d.fstype || "", label, d.size || "", d["fsuse%"] || "", d.mountpoint || ""],
                                data: { path: d.path, type: d.type, fstype: d.fstype || "", mountpoint: d.mountpoint || "", disk: disk }
                            })
                            walk(d.children, depth + 1, disk)
                        }
                    }
                    walk(j.blockdevices, 0, "")
                    return rows
                },
                rowActions: [
                    { label: "MOUNT", cmd: r => "udisksctl mount -b " + self.q(r.path) },
                    { label: "UNMOUNT", confirm: true, cmd: r => "udisksctl unmount -b " + self.q(r.path) },
                    { label: "OPEN", ro: true, cmd: r => admin.launch(admin.config.fileManager + " " + self.q(r.mountpoint || "/")) },
                    { label: "PARTITIONS", ro: true, cmd: r => "pkexec parted -s " + self.q(r.disk || r.path) + " unit MiB print free" },
                    { label: "SMART", ro: true, cmd: r => "pkexec smartctl -H -A " + self.q(r.disk || r.path) },
                    { label: "UNLOCK LUKS", terminal: true, cmd: r => "udisksctl unlock -b " + self.q(r.path) },
                    { label: "LOCK LUKS", confirm: true, cmd: r => "udisksctl lock -b " + self.q(r.path) },
                    { label: "CHECK FS (RO)", terminal: true, cmd: r => "sudo fsck -n " + self.q(r.path) },
                    { label: "LABEL…", input: "new filesystem label", terminal: true, cmd: (r, v) =>
                        "case " + self.q(r.fstype) + " in ext*) sudo e2label " + self.q(r.path) + " " + self.q(v) + ";; btrfs) sudo btrfs filesystem label " + self.q(r.mountpoint || r.path) + " " + self.q(v) + ";; vfat) sudo fatlabel " + self.q(r.path) + " " + self.q(v) + ";; *) echo 'unsupported filesystem';; esac" },
                    { label: "FORMAT…", input: "filesystem: ext4 | btrfs | xfs | vfat | exfat", danger: true, terminal: true, cmd: (r, v) =>
                        "echo 'THIS ERASES " + r.path + "'; lsblk " + self.q(r.path) + "; printf 'type YES to format as %s: ' " + self.q(v) + "; read a; [ \"$a\" = YES ] && sudo mkfs." + v.replace(/[^a-z0-9]/g, "") + " " + self.q(r.path) },
                    { label: "POWER OFF", confirm: true, danger: true, cmd: r => "udisksctl power-off -b " + self.q(r.disk || r.path) }
                ],
                globalActions: [
                    { label: "DF", cmd: () => "df -h -x tmpfs -x devtmpfs -x efivarfs" },
                    { label: "IO STATS", cmd: () => admin.has("iostat") ? "iostat -dxh 1 2 | tail -n +4" : "awk '$4>0 {printf \"%-12s reads %-10s writes %s\\n\", $3, $4, $8}' /proc/diskstats" },
                    { label: "LARGEST DIRS…", input: "path, e.g. /home or /var", cmd: (r, v) => "du -xh --max-depth=1 " + self.q(v) + " 2>/dev/null | sort -h | tail -n 20" },
                    { label: "FSTRIM", confirm: true, cmd: () => "pkexec fstrim -av" },
                    { label: "PARTITION MANAGER", ro: true, when: () => admin.has("partitionmanager") || admin.has("gparted"), cmd: () => admin.launch(admin.has("partitionmanager") ? "partitionmanager" : "gparted") }
                ]
            },
            // ---------------------------------------------------------------- filesystems
            {
                key: "filesystems", label: "FILESYSTEMS",
                columns: [{ t: "MOUNTPOINT", w: 28 }, { t: "SOURCE", w: 26 }, { t: "FS", w: 8 }, { t: "SIZE", w: 8 }, { t: "USED", w: 8 }, { t: "USE", w: 5 }, { t: "OPTIONS", w: 0 }],
                nameCol: 0,
                query: () => "findmnt -J --real -o TARGET,SOURCE,FSTYPE,SIZE,USED,USE%,OPTIONS",
                parse: out => {
                    const rows = []
                    let j = null
                    try { j = JSON.parse(out) } catch (e) { return rows }
                    const walk = list => {
                        for (const f of (list || [])) {
                            rows.push({
                                cells: [f.target, f.source, f.fstype, f.size || "", f.used || "", f["use%"] || "", f.options || ""],
                                data: { target: f.target, source: f.source, fstype: f.fstype }
                            })
                            walk(f.children)
                        }
                    }
                    walk(j.filesystems)
                    return rows
                },
                rowActions: [
                    { label: "OPEN", ro: true, cmd: r => admin.launch(admin.config.fileManager + " " + self.q(r.target)) },
                    { label: "USAGE", ro: true, cmd: r => "df -h " + self.q(r.target) + "; echo; du -xh --max-depth=1 " + self.q(r.target) + " 2>/dev/null | sort -h | tail -n 15" },
                    { label: "UNMOUNT", confirm: true, danger: true, cmd: r => "pkexec umount " + self.q(r.target) },
                    { label: "REMOUNT RO", confirm: true, cmd: r => "pkexec mount -o remount,ro " + self.q(r.target) },
                    { label: "REMOUNT RW", cmd: r => "pkexec mount -o remount,rw " + self.q(r.target) }
                ],
                globalActions: [
                    { label: "FSTAB", cmd: () => "cat /etc/fstab" },
                    { label: "EDIT FSTAB", terminal: true, cmd: () => "sudoedit /etc/fstab" },
                    { label: "MOUNT -A", confirm: true, cmd: () => "pkexec mount -a && echo ok" },
                    { label: "SWAP", cmd: () => "swapon --show; echo; zramctl 2>/dev/null" }
                ]
            },
            // ---------------------------------------------------------------- SMART
            {
                key: "smart", label: "SMART", requires: ["smartctl"], rootQuery: true,
                hint: "SMART needs root — press ^R to read health of all disks",
                columns: [{ t: "DISK", w: 14 }, { t: "MODEL", w: 30 }, { t: "SIZE", w: 8 }, { t: "BUS", w: 6 }, { t: "HEALTH", w: 0 }],
                nameCol: 0,
                query: () => "pkexec sh " + admin.script("smart-health.sh"),
                parse: out => admin.pipeRows(out, ["disk", "model", "size", "tran", "health"]).map(r => {
                    r.alert = !/PASSED|OK/i.test(r.data.health)
                    return r
                }),
                rowActions: [
                    { label: "FULL REPORT", ro: true, cmd: r => "pkexec smartctl -a " + self.q(r.disk) },
                    { label: "ERROR LOG", ro: true, cmd: r => "pkexec smartctl -l error " + self.q(r.disk) },
                    { label: "SHORT TEST", cmd: r => "pkexec smartctl -t short " + self.q(r.disk) },
                    { label: "LONG TEST", confirm: true, cmd: r => "pkexec smartctl -t long " + self.q(r.disk) },
                    { label: "TEST RESULTS", ro: true, cmd: r => "pkexec smartctl -l selftest " + self.q(r.disk) }
                ]
            },
            // ---------------------------------------------------------------- btrfs
            {
                key: "btrfs", label: "BTRFS", requires: ["btrfs"], rootQuery: true,
                hint: "listing subvolumes needs root — press ^R",
                columns: [{ t: "ID", w: 7 }, { t: "GEN", w: 9 }, { t: "PARENT", w: 8 }, { t: "PATH", w: 0 }],
                nameCol: 3,
                query: () => "pkexec btrfs subvolume list -p /",
                parse: out => out.split("\n").map(l => l.match(/^ID (\d+) gen (\d+) parent (\d+) top level \d+ path (.+)$/))
                    .filter(m => m !== null)
                    .map(m => ({ cells: [m[1], m[2], m[3], m[4]], data: { id: m[1], path: m[4] } })),
                rowActions: [
                    { label: "SHOW", ro: true, cmd: r => "pkexec btrfs subvolume show -r " + r.id + " /" }
                ],
                globalActions: [
                    { label: "USAGE", cmd: () => "pkexec btrfs filesystem usage -h /" },
                    { label: "DEVICE STATS", cmd: () => "pkexec btrfs device stats /" },
                    { label: "SCRUB START", confirm: true, cmd: () => "pkexec btrfs scrub start /" },
                    { label: "SCRUB STATUS", cmd: () => "pkexec btrfs scrub status /" },
                    { label: "BALANCE STATUS", cmd: () => "pkexec btrfs balance status /" },
                    { label: "SNAPPER LIST", when: () => admin.has("snapper"), cmd: () => "pkexec snapper list" },
                    { label: "SNAPPER SNAPSHOT…", when: () => admin.has("snapper"), input: "description", cmd: (r, v) => "pkexec snapper create --description " + self.q(v) + " && echo created" }
                ]
            }
        ]
    })
}
