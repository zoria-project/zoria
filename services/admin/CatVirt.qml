// CatVirt.qml — virtualization: libvirt/QEMU domains and incus instances.
import QtQuick

QtObject {
    id: self
    required property var admin

    function q(s) { return admin.q(s) }
    function v() { return "virsh -c " + admin.opt.virt + " " }

    readonly property var def: ({
        key: "virt", label: "VIRTUALIZATION",
        views: [
            // ---------------------------------------------------------------- libvirt
            {
                key: "libvirt", label: "LIBVIRT", requires: ["virsh"], autoRefresh: 5000,
                empty: "no virtual machines on this connection",
                columns: [{ t: "ID", w: 5 }, { t: "STATE", w: 12 }, { t: "AUTOSTART", w: 10 }, { t: "NAME", w: 0 }],
                nameCol: 3,
                query: () => self.v() + "list --all; echo '#AUTO'; " + self.v() + "list --all --autostart --name",
                info: () => admin.opt.virt,
                parse: out => {
                    const parts = out.split("#AUTO")
                    const auto = (parts[1] || "").split("\n").map(s => s.trim()).filter(s => s !== "")
                    return (parts[0] || "").split("\n")
                        .map(l => l.match(/^\s*(\d+|-)\s+(\S+)\s+(.+?)\s*$/))
                        .filter(m => m !== null)
                        .map(m => ({
                            cells: [m[1], m[3], auto.indexOf(m[2]) >= 0 ? "yes" : "-", m[2]],
                            data: { name: m[2], state: m[3] },
                            alert: /crashed|blocked/.test(m[3])
                        }))
                },
                rowActions: [
                    { label: "START", cmd: r => self.v() + "start " + self.q(r.name) },
                    { label: "SHUTDOWN", confirm: true, cmd: r => self.v() + "shutdown " + self.q(r.name) },
                    { label: "REBOOT", confirm: true, cmd: r => self.v() + "reboot " + self.q(r.name) },
                    { label: "VIEWER", ro: true, cmd: r => admin.has("virt-viewer")
                        ? admin.launch("virt-viewer -c " + admin.opt.virt + " " + self.q(r.name))
                        : admin.launch("virt-manager --connect " + admin.opt.virt + " --show-domain-console " + self.q(r.name)) },
                    { label: "INFO", ro: true, cmd: r => self.v() + "dominfo " + self.q(r.name) + "; " + self.v() + "domifaddr " + self.q(r.name) + " 2>/dev/null; " + self.v() + "domblklist " + self.q(r.name) },
                    { label: "SUSPEND", cmd: r => self.v() + "suspend " + self.q(r.name) },
                    { label: "RESUME", cmd: r => self.v() + "resume " + self.q(r.name) },
                    { label: "FORCE OFF", confirm: true, danger: true, cmd: r => self.v() + "destroy " + self.q(r.name) },
                    { label: "CONSOLE", terminal: true, cmd: r => self.v() + "console " + self.q(r.name) },
                    { label: "SNAPSHOTS", ro: true, cmd: r => self.v() + "snapshot-list " + self.q(r.name) },
                    { label: "SNAPSHOT…", input: "snapshot name", cmd: (r, val) => self.v() + "snapshot-create-as " + self.q(r.name) + " " + self.q(val) },
                    { label: "REVERT…", input: "snapshot name to revert to", danger: true, cmd: (r, val) => self.v() + "snapshot-revert " + self.q(r.name) + " " + self.q(val) },
                    { label: "AUTOSTART ON", cmd: r => self.v() + "autostart " + self.q(r.name) },
                    { label: "AUTOSTART OFF", cmd: r => self.v() + "autostart --disable " + self.q(r.name) },
                    { label: "EDIT XML", terminal: true, cmd: r => self.v() + "edit " + self.q(r.name) },
                    { label: "UNDEFINE", confirm: true, danger: true, cmd: r => self.v() + "undefine " + self.q(r.name) + " --nvram 2>/dev/null || " + self.v() + "undefine " + self.q(r.name) }
                ],
                globalActions: [
                    { label: "SYSTEM", active: () => admin.opt.virt === "qemu:///system", js: () => admin.setOpt("virt", "qemu:///system") },
                    { label: "SESSION", active: () => admin.opt.virt === "qemu:///session", js: () => admin.setOpt("virt", "qemu:///session") },
                    { label: "VIRT-MANAGER", ro: true, when: () => admin.has("virt-manager"), cmd: () => admin.launch("virt-manager --connect " + admin.opt.virt) },
                    { label: "NETWORKS", cmd: () => self.v() + "net-list --all" },
                    { label: "STORAGE POOLS", cmd: () => self.v() + "pool-list --all --details" },
                    { label: "NODE", cmd: () => self.v() + "nodeinfo" },
                    { label: "HOST CHECK", cmd: () => "virt-host-validate qemu 2>&1 | head -n 40" },
                    { label: "KVM", cmd: () => "lsmod | grep -E '^kvm'; ls -l /dev/kvm" },
                    { label: "DAEMONS", cmd: () => "systemctl status libvirtd.service virtqemud.socket --no-pager 2>&1 | head -n 30" }
                ]
            },
            // ---------------------------------------------------------------- incus
            {
                key: "incus", label: "INCUS", requires: ["incus"], autoRefresh: 5000,
                empty: "no incus instances",
                columns: [{ t: "STATE", w: 9 }, { t: "TYPE", w: 10 }, { t: "NAME", w: 24 }, { t: "IPV4", w: 16 }, { t: "MEMORY", w: 9 }, { t: "SNAPS", w: 6 }, { t: "IMAGE", w: 0 }],
                nameCol: 2,
                query: () => "incus list --format json",
                parse: out => {
                    let j = []
                    try { j = JSON.parse(out) } catch (e) { return [] }
                    return j.map(i => {
                        let ip = ""
                        const nets = (i.state && i.state.network) || {}
                        for (const n of Object.keys(nets)) {
                            if (n === "lo") continue
                            const a = (nets[n].addresses || []).find(x => x.family === "inet")
                            if (a) { ip = a.address; break }
                        }
                        const mem = i.state && i.state.memory ? admin.sysmon.fmtBytes(i.state.memory.usage) : "-"
                        const snaps = (i.snapshots || []).length
                        const image = (i.config && (i.config["image.description"] || i.config["image.os"])) || ""
                        return {
                            cells: [String(i.status || "").toLowerCase(), i.type, i.name, ip, mem, String(snaps), image],
                            data: { name: i.name, type: i.type, status: i.status }
                        }
                    })
                },
                rowActions: [
                    { label: "START", cmd: r => "incus start " + self.q(r.name) },
                    { label: "STOP", confirm: true, cmd: r => "incus stop " + self.q(r.name) },
                    { label: "RESTART", cmd: r => "incus restart " + self.q(r.name) },
                    { label: "SHELL", terminal: true, cmd: r => "incus exec " + self.q(r.name) + " -- sh -c 'command -v bash >/dev/null && exec bash || exec sh'" },
                    { label: "INFO", ro: true, cmd: r => "incus info " + self.q(r.name) },
                    { label: "CONSOLE", terminal: true, cmd: r => "incus console " + self.q(r.name) + (r.type === "virtual-machine" ? " --type=vga" : "") },
                    { label: "SNAPSHOT…", input: "snapshot name", cmd: (r, val) => "incus snapshot create " + self.q(r.name) + " " + self.q(val) },
                    { label: "RESTORE…", input: "snapshot name to restore", danger: true, cmd: (r, val) => "incus snapshot restore " + self.q(r.name) + " " + self.q(val) },
                    { label: "CONFIG", ro: true, cmd: r => "incus config show " + self.q(r.name) },
                    { label: "PAUSE", cmd: r => "incus pause " + self.q(r.name) },
                    { label: "RESUME", cmd: r => "incus resume " + self.q(r.name) },
                    { label: "FORCE STOP", confirm: true, danger: true, cmd: r => "incus stop --force " + self.q(r.name) },
                    { label: "DELETE", confirm: true, danger: true, cmd: r => "incus delete --force " + self.q(r.name) }
                ],
                globalActions: [
                    { label: "LAUNCH…", input: "image and name, e.g. images:archlinux/current mybox", terminal: true, cmd: (r, val) => "incus launch " + val.split(/\s+/).map(s => self.q(s)).join(" ") },
                    { label: "LAUNCH VM…", input: "image and name, e.g. images:debian/12 myvm", terminal: true, cmd: (r, val) => "incus launch --vm " + val.split(/\s+/).map(s => self.q(s)).join(" ") },
                    { label: "LOCAL IMAGES", cmd: () => "incus image list" },
                    { label: "REMOTE IMAGES…", input: "filter, e.g. arch", cmd: (r, val) => "incus image list images: " + self.q(val) + " 2>&1 | head -n 60" },
                    { label: "STORAGE", cmd: () => "incus storage list" },
                    { label: "NETWORKS", cmd: () => "incus network list" },
                    { label: "PROFILES", cmd: () => "incus profile list" }
                ]
            }
        ]
    })
}
