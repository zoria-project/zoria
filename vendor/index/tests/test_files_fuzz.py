"""INDEX, the file manager (ROADMAP 40): random strings of what can be done in it, by seed. Whatever the string, the
program must end well, answer in JSON, say nothing on stderr, leave no half-made file behind, and lose no file's
content: none of the actions tried here deletes for good, so everything that was there must still be somewhere under
the temporary home (the Trash counts). Offscreen, in a temporary home; nothing of yours is touched.

A few seeds by default, so it runs with the other tests. More, or others:
    ZORIA_FILES_FUZZ=300 ZORIA_FILES_FUZZ_SEED=7000 python3 -m unittest tests/test_files_fuzz.py
and ZORIA_FILES_BIN names another build to run (one with sanitizers)."""
import hashlib
import json
import os
import random
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = Path(os.environ.get("ZORIA_FILES_BIN") or ROOT / "bin/index")
MANY = int(os.environ.get("ZORIA_FILES_FUZZ") or 12)
FIRST = int(os.environ.get("ZORIA_FILES_FUZZ_SEED") or 1)

# Only what stays inside the temporary home: nothing that opens a program, a terminal or another window, and nothing
# that deletes for good.
ACTIONS = ["select-all", "select-pattern", "invert-selection", "duplicate", "trash", "undo", "undo", "rename", "rename-many", "new-folder", "new-file",
           "template:=text", "template:=script", "pin-here", "unpin-here", "pin", "unpin", "split", "new-tab", "close-tab", "copy-to-other",
           "move-to-other", "copy", "cut", "paste", "paste-link", "compress", "extract", "queue-run", "queue-drop"]
ANSWERS = ["", "Cancel", "Skip", "Keep Both", "Replace", "x", "new name", "{name} #", "*.txt", "pack.tar.gz", "ż ó.zip"]


def setUpModule():
    if not os.environ.get("INDEX_BUILT"):                           # built already by whoever runs several suites
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


def contents(root):
    out = set()
    for p in root.rglob("*"):
        if p.is_file() and not p.is_symlink() and "/config/" not in str(p) and "/cache/" not in str(p) and "/info/" not in str(p) and "/state/" not in str(p):
            try:
                out.add(hashlib.sha1(p.read_bytes()).hexdigest())
            except OSError:
                pass
    return out


def half_made(root):
    return [str(p) for p in root.rglob("*") if ".zoria-part-" in p.name or ".zoria-rename" in p.name or ".zoria-extract" in p.name]


def environment(tmp, **more):
    return dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(tmp), XDG_DATA_HOME=str(tmp / "data"), XDG_CONFIG_HOME=str(tmp / "config"),
                XDG_STATE_HOME=str(tmp / "state"), XDG_CACHE_HOME=str(tmp / "cache"), ZORIA_FILES_ROOT=str(tmp / "no-root"), ZORIA_FILES_DRIVES="",
                ZORIA_FILES_GVFS=str(tmp / "no-servers"), ASAN_OPTIONS="detect_leaks=0:halt_on_error=1", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1",
                **more)


def judge(run, tmp, before):
    problems = []
    if run is None:
        problems.append("it hung")
    else:
        if run.returncode != 0:
            problems.append(f"exit {run.returncode}: {run.stderr[-600:]}")
        elif run.stderr.strip():
            problems.append("stderr: " + run.stderr.strip()[-300:])
        try:
            json.loads(run.stdout)
        except ValueError:
            problems.append("no JSON: " + run.stdout[:200])
    lost = before - contents(tmp)
    if lost:
        problems.append(f"{len(lost)} files' content is gone")
    if half_made(tmp):
        problems.append(f"left half-made: {half_made(tmp)[:2]}")
    return problems


class Fuzz(unittest.TestCase):
    def one(self, seed, build):
        rnd = random.Random(seed)
        tmp = Path(tempfile.mkdtemp(prefix="index-fuzz-")).resolve()
        try:
            args, env = build(rnd, tmp)
            before = contents(tmp)
            try:
                run = subprocess.run([str(FILES), *args], env=env, capture_output=True, text=True, timeout=120)
            except subprocess.TimeoutExpired:
                run = None
            problems = judge(run, tmp, before)
            if problems:
                said = " ".join(a.replace(str(tmp), "T") for a in args)[:700]
                return f"seed {seed}: {problems} :: {said} :: answer {env.get('ZORIA_FILES_ANSWER')!r}"
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        return None

    def many(self, build):
        bad = [b for b in (self.one(seed, build) for seed in range(FIRST, FIRST + MANY)) if b]
        self.assertEqual(bad, [], "\n" + "\n".join(bad))

    def test_strings_of_actions_in_a_window(self):
        def build(rnd, tmp):
            here, other = tmp / "here", tmp / "other"
            for d in (here, other, here / "sub", here / "sub2"):
                d.mkdir(parents=True)
            names = []
            for i in range(rnd.randint(2, 7)):
                f = rnd.choice([here, other, here / "sub"]) / (rnd.choice(["a", "b", "c d", "ż", "-x", "p"]) + str(i) + rnd.choice([".txt", ".md", "", ".jpg"]))
                f.write_bytes(rnd.randbytes(rnd.choice([1, 300, 9000])) + str(i).encode())
                names.append(f)
            args = [str(here)]
            if rnd.random() < 0.4:
                args += ["--split", str(other)] + (["--right"] if rnd.random() < 0.5 else [])
            if rnd.random() < 0.2:
                args += ["--hold"]
            if rnd.random() < 0.4:
                args += ["--view", rnd.choice(["list", "icons", "compact"])]
            if rnd.random() < 0.3:
                args += ["--choose-view", rnd.choice(["list", "icons", "compact", "everywhere"])]
            if rnd.random() < 0.4:
                args += ["--lazy-thumbs"]
            if rnd.random() < 0.4:
                args += ["--tidy", "0"]
            if rnd.random() < 0.3:
                args += ["--click-header"] + [str(rnd.randint(0, 3)) for _ in range(rnd.randint(1, 3))]
            if rnd.random() < 0.3:
                args += ["--copied"] + [str(p) for p in rnd.sample(names, min(2, len(names)))]
            acts = [rnd.choice(ACTIONS) for _ in range(rnd.randint(2, 9))]
            pool = [n for n in names if n.parent == here] + [here / "sub", here / "sub2"]
            args += ["--action", acts[0]] + [str(p) for p in rnd.sample(pool, rnd.randint(0, min(3, len(pool))))]
            for a in acts[1:]:
                args += ["--then", a]
            more = {"ZORIA_FILES_ANSWER": rnd.choice(ANSWERS)}
            if rnd.random() < 0.25:                                 # as on a server: the folder read beside the window
                more.update(ZORIA_FILES_SLOW=str(here), ZORIA_FILES_SLOW_MS=str(rnd.choice([0, 5, 40])))
            return args, environment(tmp, **more)

        self.many(build)

    def test_strings_of_jobs_in_the_queue(self):
        def build(rnd, tmp):
            a, b = tmp / "a", tmp / "b"
            for d in (a, b, a / "tree/deep", tmp / "data"):
                d.mkdir(parents=True)
            things = [a / "tree"]
            for i in range(rnd.randint(1, 5)):
                f = rnd.choice([a, b, a / "tree", a / "tree/deep"]) / f"{rnd.choice(['f', 'g h', 'ż'])}{i}{rnd.choice(['.txt', '.bin', ''])}"
                f.write_bytes(rnd.randbytes(rnd.choice([0, 1, 5000, 200_000])) + str(i).encode())
                things.append(f)
            for i in range(rnd.randint(0, 2)):                      # names that are taken on the other side
                f = rnd.choice(things[1:]) if len(things) > 1 else None
                if f and f.parent == a:
                    (b / f.name).write_bytes(b"already here " + str(i).encode())
            ops = []
            for _ in range(rnd.randint(1, 6)):
                kind = rnd.choice(["copy", "copy", "move", "trash"])
                op = {"kind": kind, "sources": [str(p) for p in rnd.sample(things, rnd.randint(1, min(3, len(things))))]}
                if kind != "trash":
                    op["dest"] = str(rnd.choice([a, b, a / "tree", a / "tree/deep", b / "not-there"]))
                    op["policy"] = rnd.choice(["skip", "keep-both", "replace"])
                    if rnd.random() < 0.2:
                        op["cancelAtBytes"] = rnd.choice([0, 1, 4096, 100_000])
                ops.append(op)
            spec = tmp / "ops.json"
            spec.write_text(json.dumps({"ops": ops}))
            more = {"ZORIA_FILES_CHUNK": str(rnd.choice([1, 512, 4096, 65536]))}
            if rnd.random() < 0.2:
                more["ZORIA_FILES_FREE"] = str(rnd.choice([0, 1000, 10**12]))
            return ["--run-ops", str(spec)], environment(tmp, **more)

        self.many(build)


if __name__ == "__main__":
    unittest.main()
