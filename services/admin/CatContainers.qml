// CatContainers.qml — podman / docker: containers, images, volumes, networks, pods.
import QtQuick

QtObject {
    id: self
    required property var admin

    function e() { return admin.engine() }
    function q(s) { return admin.q(s) }
    readonly property var engines: ["podman", "docker"]

    readonly property var def: ({
        key: "containers", label: "CONTAINERS",
        views: [
            // ---------------------------------------------------------------- containers
            {
                key: "containers", label: "CONTAINERS", requires: self.engines, autoRefresh: 5000,
                empty: "no containers",
                columns: [{ t: "STATE", w: 9 }, { t: "NAME", w: 24 }, { t: "IMAGE", w: 34 }, { t: "STATUS", w: 22 }, { t: "PORTS", w: 0 }],
                nameCol: 1,
                query: () => self.e() + " ps -a --format '{{.ID}}|{{.Names}}|{{.Image}}|{{.State}}|{{.Status}}|{{.Ports}}'",
                info: () => "engine: " + self.e(),
                parse: out => admin.pipeRows(out, ["id", "name", "image", "state", "status", "ports"],
                    d => [d.state, d.name.replace(/^\[|\]$/g, ""), d.image, d.status, d.ports])
                    .map(r => { r.alert = /exited \([1-9]/i.test(r.data.status); return r }),
                rowActions: [
                    { label: "START", cmd: r => self.e() + " start " + self.q(r.id) },
                    { label: "STOP", confirm: true, cmd: r => self.e() + " stop " + self.q(r.id) },
                    { label: "RESTART", cmd: r => self.e() + " restart " + self.q(r.id) },
                    { label: "LOGS", ro: true, cmd: r => self.e() + " logs --tail 80 " + self.q(r.id) },
                    { label: "SHELL", terminal: true, cmd: r => self.e() + " exec -it " + self.q(r.id) + " sh -c 'command -v bash >/dev/null && exec bash || exec sh'" },
                    { label: "INSPECT", ro: true, cmd: r => self.e() + " inspect " + self.q(r.id) + " | head -n 120" },
                    { label: "STATS", ro: true, cmd: r => self.e() + " stats --no-stream " + self.q(r.id) },
                    { label: "TOP", ro: true, cmd: r => self.e() + " top " + self.q(r.id) },
                    { label: "PAUSE", cmd: r => self.e() + " pause " + self.q(r.id) },
                    { label: "UNPAUSE", cmd: r => self.e() + " unpause " + self.q(r.id) },
                    { label: "FOLLOW LOGS", terminal: true, cmd: r => self.e() + " logs -f --tail 50 " + self.q(r.id) },
                    { label: "REMOVE", confirm: true, danger: true, cmd: r => self.e() + " rm -f " + self.q(r.id) }
                ],
                globalActions: [
                    { label: "RUN…", input: "image, e.g. docker.io/library/alpine", terminal: true, cmd: (r, v) => self.e() + " run --rm -it " + self.q(v) },
                    { label: "STATS ALL", cmd: () => self.e() + " stats --no-stream" },
                    { label: "PRUNE STOPPED", confirm: true, danger: true, cmd: () => self.e() + " container prune -f" }
                ]
            },
            // ---------------------------------------------------------------- images
            {
                key: "images", label: "IMAGES", requires: self.engines,
                empty: "no images",
                columns: [{ t: "ID", w: 14 }, { t: "REPOSITORY", w: 46 }, { t: "TAG", w: 16 }, { t: "SIZE", w: 10 }, { t: "CREATED", w: 0 }],
                nameCol: 1,
                query: () => self.e() + " images --format '{{.ID}}|{{.Repository}}|{{.Tag}}|{{.Size}}|{{.CreatedSince}}'",
                parse: out => admin.pipeRows(out, ["id", "repo", "tag", "size", "created"]),
                rowActions: [
                    { label: "RUN", terminal: true, cmd: r => self.e() + " run --rm -it " + self.q(r.repo + ":" + r.tag) },
                    { label: "PULL UPDATE", cmd: r => self.e() + " pull " + self.q(r.repo + ":" + r.tag) },
                    { label: "INSPECT", ro: true, cmd: r => self.e() + " image inspect " + self.q(r.id) + " | head -n 80" },
                    { label: "HISTORY", ro: true, cmd: r => self.e() + " history " + self.q(r.id) },
                    { label: "REMOVE", confirm: true, danger: true, cmd: r => self.e() + " rmi " + self.q(r.id) }
                ],
                globalActions: [
                    { label: "PULL…", input: "image, e.g. docker.io/library/debian:stable", cmd: (r, v) => self.e() + " pull " + self.q(v) },
                    { label: "SEARCH…", input: "search term", cmd: (r, v) => self.e() + " search --limit 20 " + self.q(v) },
                    { label: "PRUNE DANGLING", confirm: true, cmd: () => self.e() + " image prune -f" }
                ]
            },
            // ---------------------------------------------------------------- volumes
            {
                key: "volumes", label: "VOLUMES", requires: self.engines,
                empty: "no volumes",
                columns: [{ t: "NAME", w: 40 }, { t: "DRIVER", w: 10 }, { t: "MOUNTPOINT", w: 0 }],
                nameCol: 0,
                query: () => self.e() + " volume ls --format '{{.Name}}|{{.Driver}}|{{.Mountpoint}}'",
                parse: out => admin.pipeRows(out, ["name", "driver", "mountpoint"]),
                rowActions: [
                    { label: "INSPECT", ro: true, cmd: r => self.e() + " volume inspect " + self.q(r.name) },
                    { label: "REMOVE", confirm: true, danger: true, cmd: r => self.e() + " volume rm " + self.q(r.name) }
                ],
                globalActions: [
                    { label: "CREATE…", input: "volume name", cmd: (r, v) => self.e() + " volume create " + self.q(v) },
                    { label: "PRUNE UNUSED", confirm: true, danger: true, cmd: () => self.e() + " volume prune -f" }
                ]
            },
            // ---------------------------------------------------------------- networks
            {
                key: "networks", label: "NETWORKS", requires: self.engines,
                columns: [{ t: "ID", w: 14 }, { t: "NAME", w: 30 }, { t: "DRIVER", w: 0 }],
                nameCol: 1,
                query: () => self.e() + " network ls --format '{{.ID}}|{{.Name}}|{{.Driver}}'",
                parse: out => admin.pipeRows(out, ["id", "name", "driver"]),
                rowActions: [
                    { label: "INSPECT", ro: true, cmd: r => self.e() + " network inspect " + self.q(r.name) },
                    { label: "REMOVE", confirm: true, danger: true, cmd: r => self.e() + " network rm " + self.q(r.name) }
                ],
                globalActions: [
                    { label: "CREATE…", input: "network name", cmd: (r, v) => self.e() + " network create " + self.q(v) },
                    { label: "PRUNE UNUSED", confirm: true, cmd: () => self.e() + " network prune -f" }
                ]
            },
            // ---------------------------------------------------------------- pods (podman)
            {
                key: "pods", label: "PODS", requires: ["podman"],
                empty: "no pods",
                columns: [{ t: "ID", w: 14 }, { t: "NAME", w: 30 }, { t: "STATUS", w: 12 }, { t: "CONTAINERS", w: 0 }],
                nameCol: 1,
                query: () => "podman pod ps --format '{{.ID}}|{{.Name}}|{{.Status}}|{{.NumberOfContainers}}'",
                parse: out => admin.pipeRows(out, ["id", "name", "status", "count"]),
                rowActions: [
                    { label: "START", cmd: r => "podman pod start " + self.q(r.id) },
                    { label: "STOP", confirm: true, cmd: r => "podman pod stop " + self.q(r.id) },
                    { label: "RESTART", cmd: r => "podman pod restart " + self.q(r.id) },
                    { label: "INSPECT", ro: true, cmd: r => "podman pod inspect " + self.q(r.id) + " | head -n 80" },
                    { label: "REMOVE", confirm: true, danger: true, cmd: r => "podman pod rm -f " + self.q(r.id) }
                ]
            }
        ],
        globalActions: [
            { label: "PODMAN", when: () => admin.has("podman") && admin.has("docker"), active: () => admin.engine() === "podman", js: () => admin.setOpt("engine", "podman") },
            { label: "DOCKER", when: () => admin.has("podman") && admin.has("docker"), active: () => admin.engine() === "docker", js: () => admin.setOpt("engine", "docker") },
            { label: "INFO", when: () => admin.has("podman") || admin.has("docker"), cmd: () => self.e() + " info 2>&1 | head -n 50" },
            { label: "DISK USAGE", when: () => admin.has("podman") || admin.has("docker"), cmd: () => self.e() + " system df" },
            { label: "PRUNE ALL", when: () => admin.has("podman") || admin.has("docker"), confirm: true, danger: true, cmd: () => self.e() + " system prune -f" }
        ]
    })
}
