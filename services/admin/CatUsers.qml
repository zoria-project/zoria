// CatUsers.qml — users and groups.
import QtQuick

QtObject {
    required property var admin
    function isUsers() { return admin.opt.accounts === "users" }

    readonly property var def: ({
        key: "accounts", label: "USERS",
        columns: [{ t: "NAME", w: 18 }, { t: "ID", w: 7 }, { t: "GROUPS / MEMBERS", w: 44 }, { t: "SHELL / HOME", w: 0 }],
        nameCol: 0,
        query: () => !isUsers()
            ? "getent group | awk -F: '{print $1\"|\"$3\"|\"$4}' | sort -t'|' -k2 -n"
            : "getent passwd | awk -F: '($3>=1000 && $3<60000) || $3==0 {print $1\"|\"$3\"|\"$6\"|\"$7}' | "
              + "while IFS='|' read -r u id home sh; do printf '%s|%s|%s|%s %s\\n' \"$u\" \"$id\" \"$(id -nG \"$u\" | tr ' ' ',')\" \"$sh\" \"$home\"; done",
        parse: out => admin.pipeRows(out, ["name", "id", "groups", "rest"]),
        rowActions: [
            { label: "INFO", ro: true, when: () => isUsers(), cmd: r => "id " + admin.q(r.name) + "; last -n 5 " + admin.q(r.name) + " 2>/dev/null" },
            { label: "ADD TO GROUP…", when: () => isUsers(), input: "group name", cmd: (r, v) => "pkexec gpasswd -a " + admin.q(r.name) + " " + admin.q(v) },
            { label: "REMOVE FROM GROUP…", when: () => isUsers(), input: "group name", cmd: (r, v) => "pkexec gpasswd -d " + admin.q(r.name) + " " + admin.q(v) },
            { label: "SHELL…", when: () => isUsers(), input: "shell path (e.g. /usr/bin/fish)", cmd: (r, v) => "pkexec usermod -s " + admin.q(v) + " " + admin.q(r.name) },
            { label: "PASSWORD", when: () => isUsers(), terminal: true, cmd: r => "sudo passwd " + admin.q(r.name) },
            { label: "LOCK", when: () => isUsers(), confirm: true, danger: true, cmd: r => "pkexec usermod -L " + admin.q(r.name) },
            { label: "UNLOCK", when: () => isUsers(), cmd: r => "pkexec usermod -U " + admin.q(r.name) },
            { label: "DELETE USER", when: () => isUsers(), confirm: true, danger: true, terminal: true, cmd: r => "sudo userdel -r " + admin.q(r.name) },
            { label: "MEMBERS", ro: true, when: () => !isUsers(), cmd: r => "getent group " + admin.q(r.name) },
            { label: "ADD USER…", when: () => !isUsers(), input: "user name", cmd: (r, v) => "pkexec gpasswd -a " + admin.q(v) + " " + admin.q(r.name) },
            { label: "DELETE GROUP", when: () => !isUsers(), confirm: true, danger: true, cmd: r => "pkexec groupdel " + admin.q(r.name) }
        ],
        globalActions: [
            { label: "USERS", active: () => isUsers(), js: () => admin.setOpt("accounts", "users") },
            { label: "GROUPS", active: () => !isUsers(), js: () => admin.setOpt("accounts", "groups") },
            { label: "NEW USER…", input: "user name", terminal: true, cmd: (r, v) => "sudo useradd -m " + admin.q(v) + " && sudo passwd " + admin.q(v) },
            { label: "NEW GROUP…", input: "group name", cmd: (r, v) => "pkexec groupadd " + admin.q(v) },
            { label: "WHO", cmd: () => "who" },
            { label: "LAST LOGINS", cmd: () => "last -n 20 2>/dev/null" },
            { label: "SUDOERS", cmd: () => "getent group wheel sudo 2>/dev/null" }
        ]
    })
}
