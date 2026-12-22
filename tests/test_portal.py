"""xdg-desktop-portal-zoria (tools/apps/portal.cpp, ROADMAP 204) on a private session bus of its own: the real
xdg-desktop-portal in front of it, told by a portals.conf of the test's to ask ZORIA; never your portals.

Settings: the preset dark or light and its accent read through the portal, and a new look told to the apps at once.
FileChooser: INDEX (offscreen, choosing by itself) answering a file, a folder, a picture and a cancel, saving a
name with the app's types, several files at once, and SaveFiles' folder.
AppChooser: a link handed to the system by an app, INDEX asked which program, and that program started with it."""
import json
import os
import shutil
import subprocess
import tempfile
import textwrap
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PORTAL = Path(os.environ.get("ZORIA_TEST_BIN") or ROOT / "bin") / "zoria-portal"
FILES = Path(os.environ.get("ZORIA_TEST_BIN") or ROOT / "bin") / "zoria-files"          # other builds of the two, when asked
FRONT = Path("/usr/lib/xdg-desktop-portal")


def ay(path):
    """a path as gdbus's text for "ay": its own b'…' inside a variant goes out wrong (gdbus 2.86)"""
    return "@ay [" + ", ".join(str(b) for b in os.fsencode(path) + b"\0") + "]"


@unittest.skipUnless(PORTAL.exists() and shutil.which("dbus-run-session") and shutil.which("gdbus") and FRONT.exists(),
                     "needs bin/zoria-portal (scripts/build-apps.sh), dbus-run-session, gdbus and xdg-desktop-portal")
class Portal(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="zoria-portal-"))
        for d in ("state/zoria", "portals", "run", "home/pick/sub"):
            (self.tmp / d).mkdir(parents=True)
        (self.tmp / "run").chmod(0o700)
        (self.tmp / "portals/zoria.portal").write_text((ROOT / "integrations/portal/zoria.portal").read_text())
        # with XDG_DESKTOP_PORTAL_DIR set, xdg-desktop-portal reads its portals.conf from there too
        (self.tmp / "portals/zoriatest-portals.conf").write_text(
            "[preferred]\ndefault=zoria\norg.freedesktop.impl.portal.Lockdown=none\norg.freedesktop.impl.portal.Access=none\n")
        self.look(dark=True, accent="#ff8000")

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def look(self, dark, accent):
        f = self.tmp / "state/zoria/app-theme.json"
        f.with_suffix(".tmp").write_text('{"preset": "TEST", "dark": %s, "accent": "%s"}' % ("true" if dark else "false", accent))
        f.with_suffix(".tmp").replace(f)

    def session(self, body, front=True, timeout=120, system=False):
        """BODY (sh) on a private bus with the portal (and the frontend) running; its output"""
        t = self.tmp
        script = t / "session.sh"
        script.write_text(textwrap.dedent(f"""\
            #!/bin/sh
            cd {t}
            {"export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS" if system else ""}
            ZORIA_PROFILE_STATE={t}/state ZORIA_PORTAL_CHOOSER={t}/choose.sh {PORTAL} 2>portal.err &
            # asked of the bus, not of the name: a call to it would start the installed package's portal first
            for i in $(seq 60); do gdbus call --session --dest org.freedesktop.DBus --object-path / --method org.freedesktop.DBus.NameHasOwner org.freedesktop.impl.portal.desktop.zoria 2>/dev/null | grep -q true && break; sleep 0.1; done
            """) + (f"XDG_DESKTOP_PORTAL_DIR={t}/portals XDG_CURRENT_DESKTOP=zoriatest {FRONT} -r 2>front.err &\n"
                    "for i in 1 2 3 4 5 6 7 8 9 10; do gdbus introspect --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop 2>/dev/null | grep -q portal.Settings && break; sleep 0.3; done\n"
                    if front else "") + textwrap.dedent(body) + "\nkill $(jobs -p) 2>/dev/null\n")
        script.chmod(0o755)
        env = {"HOME": str(t / "home"), "PATH": os.environ["PATH"], "XDG_RUNTIME_DIR": str(t / "run"), "XDG_DATA_DIRS": "/usr/share"}
        r = subprocess.run(["dbus-run-session", "--", str(script)], env=env, capture_output=True, text=True, timeout=timeout)
        return r.stdout

    def read(self, key):
        return (f"gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop "
                f"--method org.freedesktop.portal.Settings.ReadOne org.freedesktop.appearance {key}\n")

    def test_settings_the_preset_dark_or_light_and_its_accent(self):
        out = self.session(self.read("color-scheme") + self.read("accent-color") + self.read("contrast") +
                           "gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop "
                           "--method org.freedesktop.portal.Settings.ReadAll \"['org.freedesktop.appearance']\"\n")
        lines = out.splitlines()
        self.assertEqual(lines[0], "(<uint32 1>,)", out)                         # dark
        self.assertEqual(lines[1], "(<(1.0, 0.50196078431372548, 0.0)>,)")      # #ff8000
        self.assertEqual(lines[2], "(<uint32 0>,)")
        self.assertIn("'color-scheme': <uint32 1>", lines[3])
        self.assertIn("'accent-color': <(1.0, 0.50196078431372548, 0.0)>", lines[3])

    def test_a_new_look_reaches_the_apps_at_once(self):
        t = self.tmp
        out = self.session(f"""\
            timeout 4 gdbus monitor --session --dest org.freedesktop.portal.Desktop > monitor.txt &
            sleep 0.7
            printf '{{"preset": "PAPER", "dark": false, "accent": "#0050ff"}}' > {t}/state/zoria/app-theme.json.tmp
            mv {t}/state/zoria/app-theme.json.tmp {t}/state/zoria/app-theme.json
            sleep 1.5
            """ + self.read("color-scheme") + "sleep 2; grep SettingChanged monitor.txt\n")
        self.assertIn("(<uint32 2>,)", out)                                     # light now
        self.assertIn("SettingChanged ('org.freedesktop.appearance', 'color-scheme', <uint32 2>)", out)
        self.assertIn("SettingChanged ('org.freedesktop.appearance', 'accent-color', <(0.0, 0.31372549019607843, 1.0)>)", out)
        self.assertNotIn("'contrast'", out)                                     # only what changed

    def chooser(self):
        """INDEX, offscreen, choosing the name in pick.txt; its shared drive and the installed zoriafs never started"""
        t = self.tmp
        pick = t / "home/pick"
        (pick / "notes.txt").write_text("x\n")
        shutil.copy(ROOT / "assets/app-icons/lacquer.svg", pick / "cover.svg")
        (t / "choose.sh").write_text(textwrap.dedent(f"""\
            #!/bin/sh
            printf '%s\\n' "$*" >> {t}/args.log
            printf '%s %s\\n' "$ZORIA_BASE_CONFIG_HOME" "$XDG_CONFIG_HOME" > {t}/env.log
            exec env HOME={t}/home XDG_CACHE_HOME={t}/home/.cache XDG_DATA_HOME={t}/home/.local/share XDG_CONFIG_HOME={t}/home/.config \\
                ZORIA_FILES_ROOT={t}/none ZORIA_FILES_DRIVES= QT_QPA_PLATFORM=offscreen {FILES} "$@" --choose-for-test "$(cat {t}/pick.txt)"
            """))
        (t / "choose.sh").chmod(0o755)
        return pick

    def method(self, name, n, title, options):
        return (f"gdbus call --session --timeout 90 --dest org.freedesktop.impl.portal.desktop.zoria --object-path /org/freedesktop/portal/desktop "
                f"--method org.freedesktop.impl.portal.FileChooser.{name} /org/freedesktop/portal/desktop/request/1_1/t{n} app '' {title} \"{options}\"\n")

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_saving_and_several_files_are_answered_by_index(self):
        t = self.tmp
        pick = self.chooser()
        folder = f"'current_folder': <{ay(pick)}>"
        types = "'filters': <[('Web page', [(uint32 0, '*.html')]), ('Text', [(uint32 0, '*.txt'), (uint32 1, 'text/plain')])]>"
        out = self.session(
            "echo '' > pick.txt\n" + self.method("SaveFile", 1, "'Save the page'", "{" + folder + ", 'current_name': <'Tree of Life.html'>, " + types + "}") +
            "echo 'notes.txt' > pick.txt\n" + self.method("SaveFile", 2, "''", "{'current_file': <" + ay(pick / "notes.txt") + ">}") +
            "echo 'notes.txt,cover.svg' > pick.txt\n" + self.method("OpenFile", 3, "''", "{" + folder + ", 'multiple': <true>}") +
            "echo '' > pick.txt\n" + self.method("SaveFiles", 4, "''", "{" + folder + ", 'files': <[" + ay("a.ogg") + ", " + ay("b.ogg") + "]>}") +
            "echo 'notes.txt' > pick.txt\n" + self.method("OpenFile", 5, "''", "{" + folder + ", " + types + ", 'current_filter': <('Text', [(uint32 0, '*.txt'), (uint32 1, 'text/plain')])>}"),
            front=False)
        lines = out.splitlines()
        self.assertEqual(lines[0], f"(uint32 0, {{'uris': <['file://{pick}/Tree%20of%20Life.html']>}})", out)
        self.assertEqual(lines[1], "(uint32 1, @a{sv} {})")                     # an existing file: "Replace?" said Cancel
        self.assertEqual(lines[2], f"(uint32 0, {{'uris': <['file://{pick}/cover.svg', 'file://{pick}/notes.txt']>}})")
        self.assertEqual(lines[3], f"(uint32 0, {{'uris': <['file://{pick}/a.ogg', 'file://{pick}/b.ogg']>}})")
        self.assertEqual(lines[4], f"(uint32 0, {{'uris': <['file://{pick}/notes.txt']>}})")
        self.assertFalse((pick / "Tree of Life.html").exists())                # the app writes it, never the chooser
        args = (t / "args.log").read_text().splitlines()
        self.assertEqual(args, [f"{pick} --choose save --title Save the page --name Tree of Life.html --filter Web page|*.html --filter Text|*.txt;text/plain",
                                f"{pick} --choose save --name notes.txt",
                                f"{pick} --choose file --multiple",
                                f"{pick} --choose folder",
                                f"{pick} --choose file --filter Web page|*.html --filter Text|*.txt;text/plain --filter-current 1"])

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_opening_is_answered_by_index(self):
        t = self.tmp
        pick = self.chooser()
        call = ("gdbus call --session --timeout 90 --dest org.freedesktop.impl.portal.desktop.zoria --object-path /org/freedesktop/portal/desktop "
                "--method org.freedesktop.impl.portal.FileChooser.OpenFile /org/freedesktop/portal/desktop/request/1_1/t{0} app '' {1} \"{2}\"\n")
        folder = f"'current_folder': <{ay(pick)}>"
        out = self.session(
            f"echo notes.txt > pick.txt\n" + call.format(1, "'Open a note'", "{" + folder + "}") +
            f"echo sub > pick.txt\n" + call.format(2, "''", "{" + folder + ", 'directory': <true>}") +
            f"echo cover.svg > pick.txt\n" + call.format(3, "''", "{" + folder + ", 'filters': <[('Pictures', [(uint32 1, 'image/png'), (uint32 0, '*.svg')])]>}") +
            f"echo - > pick.txt\n" + call.format(4, "''", "{" + folder + "}"), front=False)
        lines = out.splitlines()
        self.assertEqual(lines[0], f"(uint32 0, {{'uris': <['file://{pick}/notes.txt']>}})", out)
        self.assertEqual(lines[1], f"(uint32 0, {{'uris': <['file://{pick}/sub']>}})")
        self.assertEqual(lines[2], f"(uint32 0, {{'uris': <['file://{pick}/cover.svg']>}})")
        self.assertEqual(lines[3], "(uint32 1, @a{sv} {})")                     # cancelled
        args = (t / "args.log").read_text().splitlines()
        # the folders under the profiles go along: INDEX reads its icon theme there, as when it is opened from the dock
        self.assertEqual((t / "env.log").read_text().split(), [str(t / "home/.config")])
        self.assertEqual(args, [f"{pick} --choose file --title Open a note", f"{pick} --choose folder",
                                f"{pick} --choose picture --filter Pictures|image/png;*.svg", f"{pick} --choose file"])

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_which_program_is_answered_by_index_and_started(self):
        t = self.tmp
        apps = t / "home/.local/share/applications"
        apps.mkdir(parents=True)
        for name in ("one", "two"):
            (apps / f"{name}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Program {name}\nExec=sh -c 'echo {name} \"$0\" >> {t}/started' %u\nMimeType=x-scheme-handler/zoriatest;\n")
        (t / "home/.config").mkdir(exist_ok=True)
        (t / "home/.config/mimeapps.list").write_text("[Default Applications]\nx-scheme-handler/zoriatest=one.desktop\nx-scheme-handler/https=web.desktop\n")
        (apps / "web.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Web\nExec=sh -c 'echo web \"$0\" >> {t}/started' %u\nMimeType=x-scheme-handler/https;\n")
        self.chooser()
        ask = (t / "choose.sh").read_text().replace("--choose-for-test", "--program-for-test")
        (t / "choose.sh").write_text(ask)
        link = "zoriatest://example.org/tree"
        opened = ("gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop "
                  f"--method org.freedesktop.portal.OpenURI.OpenURI '' '{link}' \"{{'ask': <true>}}\"\n")
        direct = ("gdbus call --session --timeout 90 --dest org.freedesktop.impl.portal.desktop.zoria --object-path /org/freedesktop/portal/desktop "
                  "--method org.freedesktop.impl.portal.AppChooser.ChooseApplication /org/freedesktop/portal/desktop/request/1_1/a{0} two '' \"['one', 'two']\" \"{1}\"\n")
        out = self.session("echo 'pick:two,open' > pick.txt\n" + opened + "for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do [ -s started ] && break; sleep 0.3; done; cat started\n" +
                           "echo 'pick:two,always,open' > pick.txt\n" + direct.format(1, "{'content_type': <'x-scheme-handler/zoriatest'>, 'uri': <'" + link + "'>}") +
                           "echo '' > pick.txt\n" + direct.format(2, "{'uri': <'" + link + "'>}"))
        lines = out.splitlines()
        self.assertIn(f"two {link}", lines, out + (t / "front.err").read_text())        # the program picked is the one that got the link
        self.assertIn("(uint32 0, {'choice': <'two'>})", lines)
        self.assertEqual(lines[-1], "(uint32 1, @a{sv} {})")                             # closed
        self.assertIn("zoriatest=two.desktop", (t / "home/.config/mimeapps.list").read_text())
        args = (t / "args.log").read_text().splitlines()
        self.assertTrue(args[0].startswith("--choose program --mime x-scheme-handler/zoriatest --for " + link), args)
        self.assertEqual(args[1:], [f"--choose program --mime x-scheme-handler/zoriatest --for {link} --from two one two"] * 2)

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_always_is_not_asked_again_unless_the_app_wants_to_choose(self):
        t = self.tmp
        apps = t / "home/.local/share/applications"
        apps.mkdir(parents=True)
        for name in ("one", "two"):
            (apps / f"{name}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Program {name}\nExec=sh -c 'echo {name} \"$0\" >> {t}/started' %u\nMimeType=x-scheme-handler/zoriatest;\n")
        self.chooser()
        (t / "choose.sh").write_text((t / "choose.sh").read_text().replace("--choose-for-test", "--program-for-test"))
        def opened(n, options):
            return (f"gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop --method org.freedesktop.portal.OpenURI.OpenURI '' 'zoriatest://{n}' \"{options}\" >/dev/null\n"
                    f"for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do grep -q '//{n}' started 2>/dev/null && break; sleep 0.3; done; wc -l < args.log\n")
        out = self.session("echo 'pick:two,always,open' > pick.txt\n" + opened(1, "{}") + opened(2, "{}") + "echo 'pick:one,open' > pick.txt\n" + opened(3, "{'ask': <true>}") + "cat started\n")
        self.assertEqual(out.split(), ["1", "1", "2", "two", "zoriatest://1", "two", "zoriatest://2", "one", "zoriatest://3"], out)

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_consent_is_asked_once_kept_listed_and_taken_back(self):
        t = self.tmp
        (t / "portals/zoriatest-portals.conf").write_text("[preferred]\ndefault=zoria\norg.freedesktop.impl.portal.Lockdown=none\n")
        self.chooser()
        (t / "choose.sh").write_text((t / "choose.sh").read_text().replace("--choose-for-test", "--consent-for-test"))
        helper = ROOT / "bin/zoria-helper"
        ask = ("gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop --method org.freedesktop.portal.Camera.AccessCamera '{}' >/dev/null; "
               "sleep 1.2; echo \"$(wc -l < args.log) $(" + str(helper) + " consents list)\"\n")
        forget = (f"app=$({helper} consents list | sed 's/.*\"app\": *\"\\([^\"]*\\)\".*/\\1/'); {helper} consents remove devices camera \"$app\"; echo \"removed $? $({helper} consents list)\"\n")
        out = self.session("echo allow > pick.txt\n" + ask + ask + forget + "echo deny > pick.txt\n" + ask + forget + "echo esc > pick.txt\n" + ask + ask
                           + f"{helper} consents remove documents x y 2>/dev/null; echo \"other $?\"\n").splitlines()
        rows = lambda line: [(c["id"], c["allowed"]) for c in json.loads(line[line.index("["):])]
        self.assertEqual([(ln.split()[0], rows(ln)) for ln in out[:2]], [("1", [("camera", True)])] * 2, out)         # asked once, the second time not
        self.assertTrue(out[2].startswith("removed 0 []"), out)
        self.assertEqual((out[3].split()[0], rows(out[3])), ("2", [("camera", False)]), out)                          # taken back: asked again
        self.assertTrue(out[4].startswith("removed 0 []"), out)
        self.assertEqual([(ln.split()[0], rows(ln)) for ln in out[5:7]], [("3", [("camera", False)])] * 2, out)        # closed: the system keeps a no
        self.assertEqual(out[7], "other 2")
        asked = (t / "args.log").read_text()
        self.assertIn("--about camera --lasting", asked)

    @unittest.skipUnless(FILES.exists(), "needs bin/zoria-files (scripts/build-apps.sh)")
    def test_who_you_are_is_told_only_when_you_allow_it(self):
        import getpass
        t = self.tmp
        self.chooser()
        (t / "choose.sh").write_text((t / "choose.sh").read_text().replace("--choose-for-test", "--consent-for-test"))
        face = t / "home/pick/my face.svg"
        (t / "home/pick/cover.svg").rename(face)
        look = {"preset": "TEST", "dark": True, "accent": "#ff8000"}
        (t / "with.json").write_text(json.dumps({**look, "picture": str(face)}))
        (t / "gone.json").write_text(json.dumps({**look, "picture": "/nowhere/me.png"}))
        # an app that stays for its answer: the system closes the question of one that has gone
        (t / "who.py").write_text(textwrap.dedent("""\
            from gi.repository import Gio, GLib
            bus, loop = Gio.bus_get_sync(Gio.BusType.SESSION), GLib.MainLoop()
            def told(c, sender, path, iface, signal, args): print("Response", args.print_(True)); loop.quit()
            bus.signal_subscribe("org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response", None, None, 0, told)
            bus.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Account", "GetUserInformation",
                          GLib.Variant("(sa{sv})", ("", {"reason": GLib.Variant("s", "To sign recipes")})), None, 0, 5000)
            GLib.timeout_add_seconds(10, lambda: (print("none"), loop.quit()))
            loop.run()
            """))
        ask = "python3 who.py\n"
        out = self.session("cp with.json state/zoria/app-theme.json; echo allow > pick.txt\n" + ask + "echo deny > pick.txt\n" + ask + "echo esc > pick.txt\n" + ask
                           + "cp gone.json state/zoria/app-theme.json; echo allow > pick.txt\n" + ask).splitlines()
        self.assertEqual(len(out), 4, out)
        self.assertIn("uint32 0", out[0])
        self.assertIn(f"'id': <'{getpass.getuser()}'>", out[0])
        self.assertIn("my%20face.svg", out[0])
        for no, code in ((out[1], 1), (out[2], 2)):
            self.assertIn(f"uint32 {code}", no)
            self.assertNotIn("'id'", no)
            self.assertNotIn("image", no)
        self.assertIn("'name'", out[3])
        self.assertNotIn("me.png", out[3])                                       # a picture that is gone is not promised
        asked = (t / "args.log").read_text().splitlines()
        self.assertIn("--about identity", asked[0])
        self.assertIn("--reason To sign recipes", asked[0])
        self.assertNotIn("--picture", asked[3])

    def test_an_app_keeps_the_machine_awake_until_it_lets_go_or_is_gone(self):
        t = self.tmp
        (t / "logind.py").write_text(textwrap.dedent("""\
            # logind's part of it on the test's own bus: a lock lasts as long as its descriptor
            import os, select
            from gi.repository import Gio, GLib
            locks = []
            def call(c, s, p, i, method, args, inv):
                if method == "Inhibit":
                    r, w = os.pipe()
                    locks.append((r, args.unpack()))
                    fds = Gio.UnixFDList.new()
                    n = fds.append(w)
                    os.close(w)
                    inv.return_value_with_unix_fd_list(GLib.Variant("(h)", (n,)), fds)
                else:
                    held = [(*a, 1000, 1) for r, a in locks if not select.select([r], [], [], 0)[0]]
                    inv.return_value(GLib.Variant("(a(ssssuu))", (held,)))
            xml = '<node><interface name="org.freedesktop.login1.Manager"><method name="Inhibit"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="h" direction="out"/></method><method name="ListInhibitors"><arg type="a(ssssuu)" direction="out"/></method></interface></node>'
            bus = Gio.bus_get_sync(Gio.BusType.SESSION)
            bus.register_object("/org/freedesktop/login1", Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0], call, None, None)
            Gio.bus_own_name_on_connection(bus, "org.freedesktop.login1", 0, None, None)
            GLib.MainLoop().run()
            """))
        (t / "app.py").write_text(textwrap.dedent("""\
            import sys, time
            from gi.repository import Gio, GLib
            bus = Gio.bus_get_sync(Gio.BusType.SESSION)
            def ask(flags, why):
                return bus.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Inhibit", "Inhibit",
                                     GLib.Variant("(sua{sv})", ("", flags, {"reason": GLib.Variant("s", why)})), None, 0, 5000, None).unpack()[0]
            one = ask(4, "Copying"); two = ask(12, "A film")
            time.sleep(1.5)
            bus.call_sync("org.freedesktop.portal.Desktop", two, "org.freedesktop.portal.Request", "Close", None, None, 0, 5000, None)
            time.sleep(1.5)
            """))
        look = "python3 -c 'import json,sys; print(json.dumps([sorted(x[2]+\"/\"+x[0]+\"/\"+x[3] for x in json.load(sys.stdin)[\"data\"][0]), [y[\"why\"] for y in json.load(open(\"run/zoria-awake.json\"))]]))'"
        listed = "busctl --user --json=short call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager ListInhibitors | " + look + "\n"
        out = self.session("python3 logind.py & sleep 0.6\n" + listed + "python3 app.py & sleep 1\n" + listed + "sleep 1.4\n" + listed + "sleep 2\n" + listed, system=True)
        self.assertEqual([json.loads(ln) for ln in out.splitlines()],
                         [[[], []], [["A film/idle/block", "Copying/idle/block"], ["A film"]], [["Copying/idle/block"], []], [[], []]],
                         out + (t / "portal.err").read_text())

    def test_the_older_way_to_ask_is_answered_too(self):
        (self.tmp / "app.py").write_text(textwrap.dedent("""\
            import json, sys, time
            from gi.repository import Gio, GLib
            NAME = "org.freedesktop.ScreenSaver"
            def connect():
                return Gio.DBusConnection.new_for_address_sync(__import__("os").environ["DBUS_SESSION_BUS_ADDRESS"],
                    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
            def call(bus, path, method, args=None):
                return bus.call_sync(NAME, path, NAME, method, args, None, 0, 5000, None).unpack()
            def awake():
                time.sleep(0.3)
                return sorted([h["who"], h["why"]] for h in json.load(open("run/zoria-awake.json")))
            a, b = connect(), connect()
            out = [call(a, "/ScreenSaver", "GetActive")[0]]
            one = call(a, "/ScreenSaver", "Inhibit", GLib.Variant("(ss)", ("/usr/bin/player", "A  film")))[0]
            two = call(b, "/org/freedesktop/ScreenSaver", "Inhibit", GLib.Variant("(ss)", ("", "Playing")))[0]
            out += [one > 0 and two > 0 and one != two, awake()]
            call(b, "/ScreenSaver", "UnInhibit", GLib.Variant("(u)", (one,)))              # not its own: nothing happens
            call(b, "/ScreenSaver", "UnInhibit", GLib.Variant("(u)", (99,)))
            out.append(awake())
            call(a, "/ScreenSaver", "UnInhibit", GLib.Variant("(u)", (one,)))
            out.append(awake())
            b.close_sync()                                                                  # gone without a word
            out.append(awake())
            print(json.dumps(out))
            """))
        both, last = [["An app", "Playing"], ["player", "A film"]], [["An app", "Playing"]]
        out = self.session("python3 app.py 2>&1\n", front=False, system=True)
        self.assertEqual(json.loads(out), [False, True, both, both, last, []])
        out = self.session("kill %1; sleep 0.3; XDG_CURRENT_DESKTOP=KDE " + str(PORTAL) + " & sleep 1\n"
                           "gdbus call --session --dest org.freedesktop.DBus --object-path / --method org.freedesktop.DBus.NameHasOwner org.freedesktop.ScreenSaver\n", front=False)
        self.assertIn("(false,)", out)

    def test_the_portal_files_name_the_backend(self):
        portal = (ROOT / "integrations/portal/zoria.portal").read_text()
        self.assertIn("DBusName=org.freedesktop.impl.portal.desktop.zoria", portal)
        self.assertIn("org.freedesktop.impl.portal.Settings;org.freedesktop.impl.portal.FileChooser;org.freedesktop.impl.portal.AppChooser;org.freedesktop.impl.portal.Screenshot;org.freedesktop.impl.portal.ScreenCast;org.freedesktop.impl.portal.Access;org.freedesktop.impl.portal.Account;org.freedesktop.impl.portal.Inhibit;", portal)
        service = (ROOT / "integrations/portal/org.freedesktop.impl.portal.desktop.zoria.service").read_text()
        self.assertIn("Exec=/usr/lib/zoria/zoria-portal", service)
        self.assertIn("SystemdService=xdg-desktop-portal-zoria.service", service)
        pkg = (ROOT / "packaging/arch/PKGBUILD").read_text()
        for f in ("usr/lib/zoria/zoria-portal", "usr/share/xdg-desktop-portal/portals/zoria.portal",
                  "usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.zoria.service",
                  "usr/lib/systemd/user/xdg-desktop-portal-zoria.service"):
            self.assertIn(f, pkg)


if __name__ == "__main__":
    unittest.main()
