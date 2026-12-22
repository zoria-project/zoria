#!/usr/bin/env python3
"""Exercise real ncurses input with a private PTY, home and settings."""
import json
import os
import pty
import select
import signal
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

binary = Path(__file__).resolve().parents[1] / "bin/weles"


def edit(root, args, actions, ready=b"WELES", kill=False):
    pid, fd = pty.fork()
    if not pid:
        os.chdir(root)
        os.execvpe("weles", ["weles", "--tui", *args],
                  dict(PATH=f"{binary.parent}:/usr/bin:/bin", TERM="xterm-256color", LANG="C.UTF-8",
                       HOME=str(root), XDG_RUNTIME_DIR=str(root), USER="tester"))
    output = bytearray()

    def drain(timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end and select.select([fd], [], [], max(0,end-time.monotonic()))[0]:
            try:
                data = os.read(fd, 16384)
            except OSError:
                break
            if not data:
                break
            output.extend(data)
    try:
        for _ in range(80):
            drain(.1)
            if ready in output:
                break
        assert ready in output, output[-500:]
        for data in actions:
            if callable(data):
                data()
                continue
            if isinstance(data, float):
                drain(data)
                continue
            os.write(fd, data.encode())
            drain(.15)
        if kill:                 # the finally below ends it with SIGKILL, in the middle of its work
            return bytes(output)
        for _ in range(50):
            drain(.1)
            p, status = os.waitpid(pid, os.WNOHANG)
            if p:
                pid = None
                assert status == 0, output[-500:]
                return bytes(output)
            time.sleep(.01)  # PTY may close before the child becomes waitable.
        raise AssertionError(output[-600:])
    finally:
        if pid:
            os.kill(pid, signal.SIGKILL)
            os.waitpid(pid, 0)
        os.close(fd)


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    subprocess.run(["git","init","-q",root], check=True)
    config = root/".config/weles"
    config.mkdir(parents=True)
    (config/"weles.conf").write_text("[welcome]\nlogin=\nnickname=Bunny\n")
    screen = edit(root, [], ["q"])
    for label in (b"Bunny", b"contributions", b"Start", b"Recent", b"Vi mode", b"New file"):
        assert label in screen, (label, screen[-500:])
    f = root/"a.txt"
    f.write_bytes(b"\xef\xbb\xbfabc\r\n")
    edit(root, ["a.txt"], ["Łódź ", "\x13\x11"])
    assert f.read_bytes() == "\ufeffŁódź abc\r\n".encode(), f.read_bytes()
    ruled = root/"ruled"
    ruled.mkdir()
    (ruled/".editorconfig").write_text("root = true\n[*]\nindent_size = 3\nindent_style = space\nend_of_line = crlf\ninsert_final_newline = true\n")
    screen = edit(root, ["ruled/a.txt"], ["\ta\rb", "\x13", "\x11"])
    assert (ruled/"a.txt").read_bytes() == b"   a\r\n   b\r\n", (ruled/"a.txt").read_bytes()
    edit(root, ["--vi", "b.txt"], ["ihello", "\x1b", ":wq\r"])
    assert (root/"b.txt").read_bytes() == b"hello"
    edit(root, ["--vi", "modes.txt"], ["iabc\x1b0vl\x1bxV\x1bd\x1bA!\x1b:wq\r"])
    assert (root/"modes.txt").read_text() == "ac!", "Esc must switch modes even without pauses"
    edit(root, [], ["o", "c.txt\r", "test\x11\x11"])
    assert not (root/"c.txt").exists()
    edit(root, ["a.txt"], ["x", lambda: f.write_bytes(b"external"), "\x13", "\x11\x11"])
    assert f.read_bytes() == b"external", "clobbered external changes"
    screen = edit(root, [], ["p", "a.txt\r", "\x1bOP", "\x1b", "\x11"])
    assert b"F1 home" in screen and screen.count(b"Bunny") >= 2, screen[-500:]
    edit(root, [], ["n", "new.txt\r", "keep", "\x1bOP", "1", "\x1b", "\x13\x11"])
    assert (root/"new.txt").read_text() == "keep"
    nested = root/"nested"
    nested.mkdir()
    target = nested/"longfilename.py"
    target.write_text("def hello():\n    return 42\n")
    screen = edit(root, [str(root)], ["p", "lgflpy", "\r", "#", "\x13\x11"])
    assert target.read_text().startswith("#def hello()"), screen[-450:]
    screen = edit(root, ["a.txt"], ["\x10", "new.txt", "\r", "\x11"])
    assert b"keep" in screen, screen[-450:]
    edit(root, ["--", "--vi"], ["literal", "\x13\x11"])
    assert (root/"--vi").read_text() == "literal"
    assert b"weles --tui" in subprocess.check_output([binary, "--help"])
    for args in (["--unknown"], ["--debug"], ["--tui", "a", "b"]):
        result = subprocess.run([binary, *args], capture_output=True, timeout=3)
        assert result.returncode == 2, result
    if shutil.which("gdb"):
        program = root/"program with spaces"
        (root/"main.c").write_text("int main(void) { return 0; }\n")
        subprocess.run(["cc", "-g", root/"main.c", "-o", program], check=True)
        result = subprocess.run([binary, "--debug", program, "--tui"], cwd=root,
                                input=b"break main\nshow args\nquit\n", capture_output=True, timeout=10)
        assert result.returncode == 0 and b"Breakpoint 1" in result.stdout and b"--tui" in result.stdout, result
        edit(root, ["--debug", str(program)], ["quit\r"], ready=b"(gdb)")
    # killed with unsaved text: the copy is there, the file is untouched, and the next start says so
    copies = lambda: list((root/".local/state/weles/weles-recovery").glob("*/*.json"))
    lost = root/"lost.txt"
    lost.write_text("on disk\n")
    assert not copies(), "every window before this one closed"
    edit(root, ["lost.txt"], ["Łódź tonie ", 3.0], kill=True)
    assert lost.read_text() == "on disk\n"
    left, = copies()
    kept = json.loads(left.read_text())
    assert kept["path"] == str(lost.resolve()) and kept["text"] == "Łódź tonie on disk\n", kept
    assert left.parent.stat().st_mode & 0o777 == 0o700
    screen = edit(root, ["a.txt"], [.3, "\x11"])
    assert b"1 unsaved from last time" in screen, screen[-500:]
    assert copies() == [left], "looking does not use it up"
    edit(root, ["a.txt"], ["discarded", 3.0, "\x11\x11"])
    assert copies() == [left], "edits given up on purpose leave no copy"
    themed = root/"themed"
    themed.mkdir(mode=0o700)
    themes = themed/".config/weles/themes"
    themes.mkdir(parents=True)
    (themed/".config/weles/weles.conf").write_text("[General]\nlook=json:pulse.json\n")
    (themed/"test.txt").write_text("theme")
    theme = themes/"pulse.json"
    theme.write_text('{"name":"Pulse"}')
    screen = edit(themed, ["test.txt"], [lambda: theme.write_text('{"name":"Quartz"}'), .6, "\x11"], ready=b"Pulse")
    assert b"Quartz" in screen, screen[-500:]
    screen = edit(themed, [str(theme)], ["!", .6, "\x11\x11"], ready=b"Quartz")
    assert b"Invalid theme preview" in screen and theme.read_text() == '{"name":"Quartz"}', screen[-500:]
    theme.write_text("{")
    screen = edit(themed, ["test.txt"], ["\x11"], ready=b"Quartz")
    assert b"Invalid theme" in screen, screen[-500:]
    print("WELES TUI passed")
