#!/usr/bin/env python3
"""SONAR in a private Hyprland session, on made-up connections, listeners and firewall (never yours, never the network):

  tests/sonar_panel.py [--shots DIR]

GHOST shows the sonar, SLAB WORKSPACE the column browser. The panel must read the programs and hosts, mark the one
reached for the first time, judge every listener against the firewall, list the firewall's rules, choose a host and
stage a block. Apply is never pressed here (it would ask for a root password).
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from shots import ROOT  # noqa: E402

FAIL = []

ESTABLISHED = """tcp 0 0 192.168.0.7:40001 140.82.112.3:443 users:(("firefox",pid=4101,fd=50))
\t cubic rtt:28.4/2 bytes_sent:120000 bytes_received:4800000
tcp 0 0 192.168.0.7:40002 142.250.1.1:443 users:(("firefox",pid=4101,fd=51))
\t cubic rtt:12.1/1 bytes_sent:9000 bytes_received:300000
tcp 0 0 192.168.0.7:40003 155.133.230.69:443 users:(("steam",pid=4200,fd=10))
\t cubic rtt:42.0/3 bytes_sent:5000 bytes_received:90000000
tcp 0 0 192.168.0.7:40004 192.168.0.20:22000 users:(("syncthing",pid=4300,fd=9))
\t cubic rtt:0.8/0.1 bytes_sent:700 bytes_received:900
tcp 0 0 192.168.0.7:40005 185.12.4.9:8443 users:(("curl",pid=4400,fd=3))
\t cubic rtt:160.5/9 bytes_sent:300 bytes_received:200
tcp 0 0 10.8.0.2:40006 10.8.0.1:53 users:(("vesktop",pid=4500,fd=7))
\t cubic rtt:6.2/1 bytes_sent:100 bytes_received:100
udp 0 0 192.168.0.7:68 192.168.0.1:67
"""
LISTENING = """tcp LISTEN 0 128 0.0.0.0:22 0.0.0.0:* users:(("sshd",pid=900,fd=3))
tcp LISTEN 0 128 127.0.0.1:631 0.0.0.0:*
udp UNCONN 0 0 0.0.0.0:22000 0.0.0.0:* users:(("syncthing",pid=4300,fd=9))
tcp LISTEN 0 128 *:1716 *:* users:(("kdeconnectd",pid=950,fd=2))
"""
RULES = ("### tuple ### allow tcp 22 0.0.0.0/0 any 0.0.0.0/0 in\n"
         "### tuple ### allow any 22000 0.0.0.0/0 any 192.168.0.0/24 in\n"
         "### tuple ### deny any any 203.0.113.66 any 0.0.0.0/0 out comment=" + "revish-sonar".encode().hex() + "\n")
NAMES = {"140.82.112.3": "github.com", "142.250.1.1": "fonts.example", "155.133.230.69": "cdn.example",
         "192.168.0.20": "nas.lan", "185.12.4.9": "", "10.8.0.1": "", "192.168.0.1": "router.lan"}


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        FAIL.append(what)


def fixtures():
    d = Path(tempfile.mkdtemp(prefix="revish-sonar-"))
    (d / "established.txt").write_text(ESTABLISHED)
    (d / "listening.txt").write_text(LISTENING)
    for sub in ("etc/ufw", "etc/default"):
        (d / "root" / sub).mkdir(parents=True)
    (d / "root/etc/ufw/ufw.conf").write_text("ENABLED=yes\n")
    (d / "root/etc/default/ufw").write_text('DEFAULT_INPUT_POLICY="DROP"\nDEFAULT_OUTPUT_POLICY="ACCEPT"\n')
    (d / "root/etc/ufw/user.rules").write_text(RULES)
    (d / "root/etc/ufw/user6.rules").write_text("")
    # SONAR has met everything but curl's host before; the names are known (no lookups leave the machine)
    lines = ["seeded"]
    for prog, ip in (("firefox", "140.82.112.3"), ("firefox", "142.250.1.1"), ("steam", "155.133.230.69"),
                     ("syncthing", "192.168.0.20"), ("vesktop", "10.8.0.1"), ("system", "192.168.0.1")):
        lines.append(f"seen\t{prog}\t{ip}\t{int(time.time()) - 86400}")
    lines += [f"dns\t{ip}\t{name}" for ip, name in NAMES.items()]
    (d / "state/revish").mkdir(parents=True)
    (d / "state/revish/sonar.tsv").write_text("\n".join(lines) + "\n")
    return d


def run(preset, shots):
    from hsession import session
    d = fixtures()
    env_extra = {"REVISH_SONAR_SS": str(d / "established.txt"), "REVISH_SONAR_LISTEN": str(d / "listening.txt"),
                 "REVISH_SONAR_ROOT": str(d / "root"), "REVISH_SONAR_STATE": str(d / "state/revish/sonar.tsv")}
    with session(preset, lua=True, env_extra=env_extra) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True).stdout.strip()

        def state():
            return json.loads(ipc("action", "sonarState") or "{}")

        ipc("panel", "open", "net")
        for _ in range(20):
            time.sleep(0.5)
            if state().get("ready"):
                break
        st = state()
        check(st.get("ready"), f"{preset}: the panel reads")
        check(st.get("hosts") == 7, f"{preset}: seven hosts ({st.get('hosts')})")
        check(st.get("programs") == ["curl", "firefox", "steam", "syncthing", "system", "vesktop"], f"{preset}: the programs ({st.get('programs')})")
        check(st.get("fresh") == 1, f"{preset}: one host is new ({st.get('fresh')})")
        check(sorted(st.get("listen", [])) == ["1716/tcp:denied", "22/tcp:open", "22000/udp:limited", "631/tcp:local"],
              f"{preset}: who can reach what listens ({st.get('listen')})")
        fw = st.get("firewall", {})
        check(fw.get("present") and fw.get("active") and fw.get("incoming") == "deny" and fw.get("rules") == 3, f"{preset}: the firewall ({fw})")
        ipc("action", "sonarSelect", "firefox", "140.82.112.3")
        time.sleep(0.8)
        st = state()
        check(st.get("selected") == "firefox|140.82.112.3" and st.get("program") == "firefox", f"{preset}: a host chosen")
        if shots:
            subprocess.run(["grim", str(Path(shots) / f"sonar-{preset}.png")], env=env)
        ipc("action", "sonarStage", "185.12.4.9")
        time.sleep(0.8)
        check(state().get("staged") == ["185.12.4.9"], f"{preset}: a block staged, not applied")
        if shots:
            subprocess.run(["grim", str(Path(shots) / f"sonar-{preset}-staged.png")], env=env)
        rules = (d / "root/etc/ufw/user.rules").read_text()
        check(rules == RULES, f"{preset}: the firewall's files untouched")


def main():
    shots = sys.argv[sys.argv.index("--shots") + 1] if "--shots" in sys.argv else None
    for preset in ("maximalist", "nextstep"):           # nextstep: SLAB WORKSPACE's key
        run(preset, shots)
    print(f"{len(FAIL)} failed" if FAIL else "all good")
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
