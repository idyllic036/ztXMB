#!/usr/bin/python3 -I
"""zrn-store without a network: the server is a dictionary."""
import hashlib, importlib.machinery, importlib.util, io, json, os, shutil, sys, tempfile, unittest, zipfile
from contextlib import redirect_stdout
from pathlib import Path

TOOL = Path(__file__).resolve().parent.parent / "zrn-store"
sys.dont_write_bytecode = True


def archive(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files.items():
            z.writestr(n, d)
    return b.getvalue()


class Store(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="zrn-store-test."))
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        l = importlib.machinery.SourceFileLoader("store", str(TOOL))
        self.m = importlib.util.module_from_spec(importlib.util.spec_from_loader("store", l))
        l.exec_module(self.m)
        self.m.GAMES, self.m.CONFIG, self.m.OWN = self.tmp / "Games", self.tmp / "store.conf", self.tmp / "store.json"
        self.web, self.games = {}, []
        def fetch(url):
            if url not in self.web:
                raise self.m.Problem("gone")
            return io.BytesIO(self.web[url])
        self.m.fetch = fetch
        (self.tmp / "bin").mkdir()
        self.adder('echo \'{"id": "win-1"}\'')
        old = os.environ["PATH"]
        self.addCleanup(os.environ.__setitem__, "PATH", old)
        os.environ["PATH"] = f"{self.tmp}/bin:{old}"

    def adder(self, line):
        p = self.tmp / "bin/zrn-games"
        p.write_text(f"#!/bin/sh\n{line}\n")
        p.chmod(0o755)

    def offer(self, gid, data, start, **kv):
        url = f"https://x.test/{gid}.zip"
        self.web[url] = data
        g = {"id": gid, "name": gid.title(), "system": "windows", "start": start, "unpacked": 1000,
             "files": [{"url": gid + ".zip", "size": len(data), "sha1": hashlib.sha1(data).hexdigest()}], **kv}
        self.games.append(g)
        self.m.OWN.write_text(json.dumps({"name": "Test", "base": "https://x.test/", "games": self.games}))
        return g

    def run_(self, *a):
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(self.m.main(list(a)), 0)
        return [json.loads(l) for l in out.getvalue().splitlines()]

    def refused(self, gid):
        with redirect_stdout(io.StringIO()), self.assertRaises(self.m.Problem) as e:
            self.m.main(["install", gid])
        left = [p for p in self.tmp.glob("Games/*/*")]
        self.assertEqual(left, [])
        return str(e.exception)

    def test_install(self):
        self.offer("ball", archive({"ball/ball.exe": b"MZ", "ball/data/a": b"a"}), "ball/ball.exe")
        self.assertIsNone(self.run_("list")[0]["game"])
        self.assertEqual(self.run_("install", "ball")[-1], {"ok": True, "game": "win-1"})
        self.assertEqual((self.m.GAMES / "Windows/Ball/ball/ball.exe").read_bytes(), b"MZ")
        self.assertEqual(self.run_("list")[0]["game"], "win-1")
        self.assertEqual([p.name for p in (self.m.GAMES / "Windows").iterdir()], ["Ball"])
        with self.assertRaises(self.m.Problem):
            self.m.main(["install", "ball"])

    def test_refusals_leave_nothing(self):
        good = archive({"a.exe": b"MZ"})
        self.offer("sum", good, "a.exe")["files"][0]["sha1"] = "0" * 40
        self.offer("size", good, "a.exe")["files"][0]["size"] -= 1
        self.offer("program", good, "b.exe")
        self.offer("broken", b"no archive", "a.exe")
        self.offer("outside", archive({"../../a.exe": b"MZ"}), "a.exe")
        self.offer("root", archive({"/a.exe": b"MZ"}), "a.exe")
        self.offer("bomb", archive({"a.exe": bytes(80 << 20)}), "a.exe")
        self.offer("space", good, "a.exe", unpacked=1 << 60)
        self.offer("adder", good, "a.exe")
        self.web.pop("https://x.test/program.zip")
        for g in ("sum", "size", "broken", "outside", "root", "bomb", "space", "program"):
            with self.subTest(g):
                self.refused(g)
        self.adder("exit 1")
        self.assertIn("added", self.refused("adder"))

    def test_own_folder_is_not_touched(self):
        self.offer("ball", archive({"a.exe": b"MZ"}), "a.exe")
        mine = self.m.GAMES / "Windows/Ball/save"
        mine.parent.mkdir(parents=True)
        mine.write_text("mine")
        with self.assertRaises(self.m.Problem):
            self.m.main(["install", "ball"])
        self.assertEqual(mine.read_text(), "mine")

    def test_other_catalogue(self):
        self.offer("ball", archive({"a.exe": b"MZ"}), "a.exe")
        self.web["https://y.test/list.json"] = json.dumps({"name": "Mine", "games": [dict(self.games[0], id="other")]}).encode()
        self.m.CONFIG.write_text("# comment\ncatalogue = https://y.test/list.json\n")
        g, = self.run_("list")
        self.assertEqual((g["id"], g["source"]), ("other", "Mine"))
        for bad in (b"no json", b"[]", b'{"games": [{"id": "x"}]}'):
            self.web["https://y.test/list.json"] = bad
            with self.assertRaises(self.m.Problem):
                self.m.main(["list"])


if __name__ == "__main__":
    unittest.main()
