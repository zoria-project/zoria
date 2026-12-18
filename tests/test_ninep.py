"""9P wire and CLI regressions. Temporary roots only, no FUSE mount or network required."""
import json
import os
import select
import time
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / "bin/zoriafs"


def pack(fmt, *args):
    return struct.pack("<" + fmt, *args)


def string(data):
    return pack("H", len(data)) + data


class NineP(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["sh", ROOT / "scripts/build-fs.sh", "--if-stale"], check=True)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "share"
        self.root.mkdir()
        self.env = dict(os.environ, ZORIA_DRIVE=str(self.root), ZORIA_FS=str(self.root))
        (self.root / "preset").write_bytes(b"ATTACHE\n")
        (self.root / "folder").mkdir()
        (self.root / "folder" / "data file").write_bytes(bytes(range(256))*1025)

    def cli(self, *args, ok=True):
        result = subprocess.run([BIN, *args], env=self.env, capture_output=True, timeout=8)
        self.assertEqual(result.returncode == 0, ok, result.stderr)
        return result.stdout

    def test_binary_and_listing(self):
        self.assertEqual(set(self.cli("drive","ls").splitlines()), {b"preset", b"folder/"})
        self.assertEqual(self.cli("drive","cat","folder/data file"), bytes(range(256))*1025)
        self.assertEqual(self.cli("9p","cat","preset"), b"ATTACHE\n")
        self.cli("9p","cat","folder/data file",ok=False)
        for i in range(1200):
            (self.root / f"entry-{i}").touch()
        self.assertEqual(len(self.cli("drive","ls").splitlines()),1202)

    def test_confinement(self):
        outside = self.root.parent / "secret"
        outside.write_bytes(b"private")
        (self.root / "link").symlink_to(outside)
        (self.root / "dirlink").symlink_to(self.root.parent)
        os.mkfifo(self.root / "fifo")
        for path in ["../secret","link","dirlink/secret","fifo","preset/../secret"]:
            self.assertEqual(self.cli("drive","cat",path,ok=False), b"")
        self.assertEqual(set(self.cli("drive","ls").splitlines()), {b"preset", b"folder/"})
        self.cli("drive","--host","-V","ls",ok=False)

    def test_remote_transport_keeps_paths_out_of_command(self):
        fake = self.root.parent / "ssh"
        fake.write_text('#!/bin/sh\nprintf "%s\\n" "$@" > "$ZORIA_DRIVE/args"\nexec "$TEST_BIN" drive serve\n')
        fake.chmod(0o755)
        self.env.update(PATH=str(fake.parent)+":"+self.env["PATH"], TEST_BIN=str(BIN))
        self.assertEqual(self.cli("drive","--host","user@home","cat","folder/data file"),bytes(range(256))*1025)
        self.assertEqual((self.root / "args").read_text().splitlines(),
                         ["-T","--","user@home",'"$HOME/.local/bin/zoria" drive serve'])

    def test_watch_filters_and_does_not_replay(self):
        journal = self.root / "events"
        def publish(rows):
            tmp = self.root / "pending"
            tmp.write_text("".join(json.dumps(dict(seq=i, topic=t, value=v))+"\n" for i,t,v in rows))
            tmp.replace(journal)
        rows = [(1,"workspace","1")]
        publish(rows)
        self.assertEqual(self.cli("9p","cat","events"), journal.read_bytes())
        self.cli("drive","watch",ok=False)
        self.cli("9p","watch","unknown",ok=False)
        with subprocess.Popen([BIN,"9p","watch","workspace"],env=self.env,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
            try:
                time.sleep(0.7)
                rows.extend([(2,"preset","BENTO"), (3,"workspace","2")])
                publish(rows)
                self.assertTrue(select.select([p.stdout],[],[],3)[0])
                self.assertEqual(json.loads(p.stdout.readline())["seq"],3)
                publish(rows + [(4,"panel","open")])
                self.assertFalse(select.select([p.stdout],[],[],0.8)[0])
                # Lose the head of the old journal and then an entire window.
                publish([(4,"panel","open"), (5,"workspace","3")])
                self.assertTrue(select.select([p.stdout],[],[],3)[0])
                self.assertEqual(json.loads(p.stdout.readline())["seq"],5)
                publish([(200,"workspace","4")])
                self.assertTrue(select.select([p.stdout],[],[],3)[0])
                self.assertEqual(json.loads(p.stdout.readline())["seq"],200)
                p.stdout.close()
                self.assertEqual(p.wait(timeout=3),0)
                self.assertIn(b"missed 194 events",p.stderr.read())
            finally:
                if p.poll() is None:
                    p.terminate()

    def test_scoped_controls(self):
        # the same values as a write on the mount (nodes.hpp's formProblem): toggle and +N too
        for path, value in [("workspace","3"), ("panels/notes/ctl","open"), ("panels/notes/ctl","toggle"), ("media/ctl","pause"),
                            ("audio/ctl","volume +5")]:
            target = self.root/path
            target.parent.mkdir(parents=True,exist_ok=True)
            target.write_bytes(b"untouched")
            self.cli("drive","write",path,value,ok=False)
            self.cli("9p","write",path,value+"\nclose",ok=False)
            self.assertEqual(target.read_bytes(),b"untouched")
            ack = json.loads(self.cli("9p","write",path,value))
            self.assertEqual(ack,dict(path=path,value=value,accepted=True))
            self.assertEqual(target.read_text(),value)
        for path,value in [("workspace","0"),("workspace","-1"),("workspace","2x"),("workspace","1000"),
                           ("preset","VESPER"),("panels/notes/ctl","shut"),("panels/../ctl","open"),
                           ("media/ctl","other"),("ctl","open"),("clip/now","edit"),("events","fake")]:
            self.cli("9p","write",path,value,ok=False)
        target = self.root/"workspace"
        target.unlink()
        target.symlink_to(self.root/"preset")
        self.cli("9p","write","workspace","4",ok=False)
        target.unlink()
        os.link(self.root/"preset",target)
        self.cli("9p","write","workspace","4",ok=False)
        self.assertEqual((self.root/"preset").read_bytes(),b"ATTACHE\n")

    def test_raw_controls_require_explicit_permission(self):
        target = self.root/"workspace"
        target.write_text("1")
        for options in [[], ["--controls"]]:
            with subprocess.Popen([BIN,"9p","serve",*options],env=self.env,stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p:
                def call(kind, body, error=False):
                    tag = 65535 if kind == 100 else 1
                    p.stdin.write(pack("IBH",len(body)+7,kind,tag)+body)
                    p.stdin.flush()
                    size,typ,actual = struct.unpack("<IBH",p.stdout.read(7))
                    data = p.stdout.read(size-7)
                    self.assertEqual((typ,actual),(107 if error else kind+1,tag),data)
                    return data
                call(100,pack("I",8192)+string(b"9P2000"))
                fid = pack("I",1)
                call(104,fid+pack("I",0xffffffff)+string(b"user")+string(b""))
                call(110,pack("IIH",1,1,1)+string(b"workspace"))
                call(112,fid+b"\x01",not options)
                for off, count, value in [(0,2,b"2"),(0,1,b"23"),(1,1,b"2"),(0,2,b"xx")]:
                    call(118,fid+pack("QI",off,count)+value,True)
                self.assertEqual(target.read_text(),"1")
                if options:
                    self.assertEqual(call(118,fid+pack("QI",0,2)+b"2\n"),pack("I",2))
                    self.assertEqual(target.read_text(),"2")
                    call(118,fid+pack("QI",0,1)+b"3",True)
                call(120,fid)
                p.stdin.close()
                self.assertEqual(p.wait(timeout=3),0)

    def test_wires_preview_test_and_run(self):
        target = self.root/"panels/notes/ctl"
        target.parent.mkdir(parents=True)
        target.touch()
        event = dict(topic="workspace",value="2",seq=1)
        rule = dict(id="notes",on=dict(topic="workspace",value="2"),when=dict(preset="ATTACHE"),
                    action=dict(path="panels/notes/ctl",value="open"))
        rules = self.root.parent/"rules.json"
        rules.write_text(json.dumps(dict(version=1,rules=[rule])))
        log = self.root/"events"
        log.write_text(json.dumps(event)+"\n")
        self.cli("wires","check",rules)
        preview = json.loads(self.cli("wires","preview",rules))
        self.assertEqual((preview["event"],preview["status"]),(event,"preview"))
        self.assertFalse(target.read_bytes())
        (self.root/"preset").write_text("GHOST\n")
        self.assertEqual(self.cli("wires","preview",rules),b"")
        self.cli("wires","test",rules,"absent",ok=False)
        self.assertFalse(target.read_bytes())
        self.cli("wires","test",rules,"notes")
        self.assertEqual(target.read_text(),"open")
        target.write_text("")
        (self.root/"preset").write_text("ATTACHE\n")
        with subprocess.Popen([BIN,"wires","run",rules],env=self.env,stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
            try:
                time.sleep(0.7)
                self.assertFalse(target.read_bytes())
                tmp = self.root/"pending"
                tmp.write_text("".join(json.dumps(dict(event,seq=i))+"\n" for i in [1,2,3]))
                tmp.replace(log)
                self.assertTrue(select.select([p.stdout],[],[],3)[0])
                self.assertEqual(json.loads(p.stdout.readline())["event"]["seq"],2)
                self.assertEqual(target.read_text(),"open")
                p.stdout.close()
                self.assertEqual(p.wait(timeout=3),0)
            finally:
                if p.poll() is None: p.terminate()

    def test_session_cli(self):
        session = self.root / "wires"
        session.mkdir()
        (session/"status").write_text('{"active":true}\n')
        ctl = session/"ctl"
        ctl.touch()
        rules = ROOT / "examples/wires.json"
        self.assertTrue(json.loads(self.cli("wires","start",rules))["active"])
        self.assertEqual(ctl.read_bytes(),rules.read_bytes())
        self.assertTrue(json.loads(self.cli("9p","cat","wires/status"))["active"])   # status is shared; controls are not
        self.cli("9p","write","wires/ctl","stop",ok=False)
        ctl.write_bytes(b"")
        for op in ("pause", "resume"):
            self.cli("wires",op,"bad/id",ok=False)
            self.cli("wires",op,"notes-on-two")
            self.assertEqual(ctl.read_text(),op+" notes-on-two")
            ctl.write_bytes(b"")
        self.cli("wires","stop")
        self.assertEqual(ctl.read_bytes(),b"stop")
        ctl.unlink()
        ctl.symlink_to(self.root/"preset")
        self.cli("wires","start",rules,ok=False)
        self.assertEqual((self.root/"preset").read_bytes(),b"ATTACHE\n")

    def test_wires_fail_closed(self):
        rules = self.root.parent/"rules.json"
        base = dict(id="one",on=dict(topic="workspace"),action=dict(path="panels/notes/ctl",value="open"))
        reverse = dict(id="two",on=dict(topic="panel",key="notes"),action=dict(path="workspace",value="1"))
        for group in [[base,reverse],[base,base],[dict(base,action=reverse["action"])],
                      [dict(base,when=dict(typo="1"))],[dict(base,action=dict(path="ctl",value="quit"))],
                      [dict(base,on=dict(topic="panel"))], [dict(base,on=dict(topic="unknown"))]]:
            rules.write_text(json.dumps(dict(version=1,rules=group)))
            self.cli("wires","check",rules,ok=False)

    def test_raw_9p2000(self):
        # Independent little-endian wire client. No shared encoder with the server.
        with subprocess.Popen([BIN,"drive","serve"],env=self.env,stdin=subprocess.PIPE,stdout=subprocess.PIPE) as p:
            def call(kind, body, error=False):
                tag = 65535 if kind == 100 else 42
                p.stdin.write(pack("IBH",len(body)+7,kind,tag)+body)
                p.stdin.flush()
                size,typ,actual = struct.unpack("<IBH",p.stdout.read(7))
                data = p.stdout.read(size-7)
                self.assertEqual((typ,actual),(107 if error else kind+1,tag),data)
                return data
            version = pack("I",8192)+string(b"9P2000")
            self.assertEqual(call(100,version),version)
            fid = pack("I",1)
            attach = fid+pack("I",0xffffffff)+string(b"me")+string(b"")
            self.assertEqual(call(104,attach)[0],128)
            call(110,pack("IIH",1,2,1)+string(b"../secret"),True)
            partial = call(110,pack("IIH",1,2,2)+string(b"folder")+string(b"bad"))
            self.assertEqual(partial[:2],pack("H",1))
            call(124,pack("I",2),True)
            call(110,pack("IIH",1,1,1)+string(b"preset"))
            stat = call(124,fid)
            self.assertEqual(struct.unpack_from("<HH",stat),(len(stat)-2,len(stat)-4))
            self.assertEqual(struct.unpack_from("<Q",stat,35)[0],8)
            call(112,fid+b"\x01",True)
            call(112,fid+b"\0")
            self.assertEqual(call(116,fid+pack("QI",2,3)),pack("I",3)+b"TAC")
            call(118,fid+pack("QI",0,3)+b"bad",True)
            call(120,fid)
            call(124,fid,True)
            call(100,version)
            p.stdin.close()
            self.assertEqual(p.wait(timeout=3),0)
        self.assertEqual((self.root / "preset").read_bytes(),b"ATTACHE\n")


if __name__ == "__main__":
    unittest.main()
