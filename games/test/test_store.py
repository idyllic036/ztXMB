#!/usr/bin/python3 -I
"""zrn-store without a network: the server is a dictionary, or a small one on this machine."""
import hashlib, http.server, importlib.machinery, importlib.util, io, json, os, shutil, sys, tempfile, threading, unittest
import urllib.parse, zipfile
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
        self.real_fetch = self.m.fetch
        def fetch(url, timeout=0):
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
            self.m.main(["install", "own:" + gid])
        left = [p for p in self.tmp.glob("Games/*/*")] + [p for p in self.tmp.glob("Games/.*")]
        self.assertEqual(left, [])
        return str(e.exception)

    def test_install(self):
        self.offer("ball", archive({"ball/ball.exe": b"MZ", "ball/data/a": b"a"}), "ball/ball.exe")
        self.assertIsNone(self.run_("find")[0]["game"])
        self.assertEqual(self.run_("install", "own:ball")[-1], {"ok": True, "game": "win-1"})
        self.assertEqual((self.m.GAMES / "Windows/Ball/ball/ball.exe").read_bytes(), b"MZ")
        self.assertEqual(self.run_("find")[0]["game"], "win-1")
        self.assertEqual([p.name for p in (self.m.GAMES / "Windows").iterdir()], ["Ball"])
        with self.assertRaises(self.m.Problem):
            self.m.main(["install", "own:ball"])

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
            self.m.main(["install", "own:ball"])
        self.assertEqual(mine.read_text(), "mine")

    def test_other_catalogue(self):
        self.offer("ball", archive({"a.exe": b"MZ"}), "a.exe")
        self.web["https://y.test/list.json"] = json.dumps({"name": "Mine", "games": [dict(self.games[0], id="other")]}).encode()
        self.m.CONFIG.write_text("# comment\nown = no\ncatalogue = https://y.test/list.json\n")
        g, = self.run_("find")
        self.assertEqual((g["id"].partition(":")[2], g["source"]), ("other", "Mine"))
        for bad in (b"no json", b"[]", b'{"games": [{"id": "x"}]}'):
            self.web["https://y.test/list.json"] = bad
            self.assertIn("could not be read", self.run_("find")[0]["trouble"])

    # ---- a server ----

    def server(self, items):
        """items: {identifier: (metadata, {file: bytes})}"""
        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a): pass

            def do_GET(h):
                u = urllib.parse.urlsplit(h.path)
                parts = [urllib.parse.unquote(x) for x in u.path.split("/")][1:]
                q = urllib.parse.parse_qs(u.query)
                out = None
                if parts[:1] == ["lib"]:
                    parts = parts[1:]
                if parts == ["advancedsearch.php"]:
                    text = q["q"][0].lower()
                    ids = [i for i, (m, _) in items.items() if text == "*:*" or text in (m.get("title", "") + str(m)).lower()]
                    at = (int(q["page"][0]) - 1) * int(q["rows"][0])
                    out = json.dumps({"response": {"numFound": len(ids), "docs": [
                        {"identifier": i, "title": items[i][0].get("title")} for i in ids[at:at + int(q["rows"][0])]]}}).encode()
                elif parts[0] == "metadata" and parts[1] in items:
                    m, files = items[parts[1]]
                    out = json.dumps({"metadata": m, "files": [
                        {"name": n, "source": "original", "size": str(len(d)), "sha1": hashlib.sha1(d).hexdigest()}
                        for n, d in files.items()]}).encode()
                elif parts[0] == "download" and parts[1] in items:
                    out = items[parts[1]][1].get("/".join(parts[2:]))
                h.send_response(200 if out is not None else 404)
                h.send_header("Content-Length", str(len(out or b"")))
                h.end_headers()
                h.wfile.write(out or b"")
        s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=s.serve_forever, daemon=True).start()
        self.addCleanup(s.server_close)
        self.addCleanup(s.shutdown)
        self.m.fetch = self.real_fetch
        self.m.OWN.write_text('{"games": []}')
        return f"http://127.0.0.1:{s.server_port}/lib"

    def real_games(self):
        """The real zrn-games looks through what was downloaded"""
        tool, p = TOOL.with_name("zrn-games"), self.tmp / "bin/zrn-games"
        p.write_text(f"""#!/bin/sh
export HOME='{self.tmp}' ZRN_GAMES_DIR='{self.m.GAMES}'
[ "$1" = add ] && case "$2" in *.exe) echo '{{"id": "win-1"}}'; exit;; esac
exec '{sys.executable}' -I '{tool}' "$@"
""")

    def test_server(self):
        a = self.server({
            "crate": ({"title": "Crate Game", "system": "PC"}, {"crate.zip": archive({"Crate/Crate.exe": b"MZ" * 99, "Crate/unins000.exe": b"MZ" * 999})}),
            "many": ({"title": "My PS2 Discs", "subject": ["ps2"]}, {"b/One.iso": b"1" * 9000, "Two & 3.iso": b"2" * 9000, "cover.jpg": b"x"}),
            "disc": ({"title": "Tracks", "system": "PlayStation"}, {"g.cue": b'FILE "g.bin" BINARY\n', "g.bin": bytes(5000)}),
            "gba": ({"title": "Other", "system": "gba"}, {"x.zip": archive({"x": b""})}),
            "what": ({"title": "Unclear"}, {"x.zip": archive({"x": b""})}),
            "up": ({"title": "Climber", "system": "windows"}, {"../../x.exe": b"MZ"})})
        self.real_games()
        self.assertIn("items found", self.run_("source-add", a + "/advancedsearch.php?q=")[0]["note"])
        self.assertEqual([s["url"] for s in self.run_("sources")], ["https://archive.org", a])
        got = {g["name"]: g for g in self.run_("find")}
        self.assertEqual({n: g["system"] for n, g in got.items()},
                         {"Crate Game": "windows", "One": "ps2", "Two & 3": "ps2", "Tracks": "ps1"})
        self.assertEqual([g["name"] for g in self.run_("find", "crate")], ["Crate Game"])
        self.assertEqual({g["name"] for g in self.run_("find", "--system", "ps2")}, {"One", "Two & 3"})
        self.assertIn("1 title is not shown", self.run_("find", "unclear")[-1]["trouble"])
        self.assertEqual({g["name"] for g in self.run_("find", "--system", "windows")}, {"Crate Game"})
        self.assertEqual(len(self.run_("random")), 4)
        self.assertEqual(self.run_("install", got["Crate Game"]["id"])[-1]["ok"], True)
        self.assertTrue((self.m.GAMES / "Windows/Crate Game/Crate/Crate.exe").is_file())
        self.assertEqual(json.loads((self.m.GAMES / "Windows/Crate Game/.zrn-store.json").read_text())["start"], "Crate/Crate.exe")
        self.assertTrue(self.run_("install", got["Two & 3"]["id"])[-1]["game"].startswith("ps2-"))
        self.assertTrue(self.run_("install", got["Tracks"]["id"])[-1]["game"].startswith("ps1-"))
        self.assertEqual({p.name for p in (self.m.GAMES / "PS1/Tracks").iterdir()}, {"g.cue", "g.bin", ".zrn-store.json"})
        self.assertEqual({g["name"] for g in self.run_("find") if g["game"]}, {"Crate Game", "Two & 3", "Tracks"})
        self.run_("source-remove", a)
        self.assertEqual(self.run_("find"), [])

    def test_addresses(self):
        f = self.m.address
        for x in ("their.own.url", "https://their.own.url/", "https://their.own.url/advancedsearch.php?q=x", "https://their.own.url/metadata/",
                  "https://their.own.url/download"):
            self.assertEqual(f(x), "https://their.own.url")
        self.assertEqual(f("https://a.b/x/list.json"), "https://a.b/x/list.json")
        for x in ("ftp://a.b", "https://", "https://me:pw@a.b"):
            with self.assertRaises(self.m.Problem):
                f(x)
        self.assertTrue(self.m.allowed("http://192.168.1.5:8080/x"))
        self.assertFalse(self.m.allowed("http://93.184.216.34/"))
        self.run_("source-remove", "https://archive.org")
        self.assertEqual(self.run_("sources"), [])
        self.assertIn("checked list", self.run_("source-add", "archive.org/advancedsearch.php")[0]["note"])
        self.assertEqual([s["own"] for s in self.run_("sources")], [True])

    def transmission(self, body):
        p = self.tmp / "bin/transmission-cli"
        p.write_text(f"""#!{sys.executable} -I
import os, subprocess, sys, time
a = sys.argv[1:]
to, script, link = a[a.index("-w") + 1], a[a.index("-f") + 1], a[-1]
def say(s): sys.stdout.write("\\r" + s); sys.stdout.flush()
{body}
""")
        p.chmod(0o755)

    def test_torrent(self):
        a = self.server({"t": ({"title": "Seeded", "system": "windows"}, {"t.torrent": b"d4:infoe"}),
                         "m": ({"title": "Magnetic", "system": "windows", "magnet": "magnet:?xt=urn:btih:" + "a" * 40}, {}),
                         "e": ({"title": "Evil", "system": "windows", "magnet": "magnet:?xt=--help"}, {})})
        self.real_games()
        self.run_("source-add", a)
        got = {g["name"]: g for g in self.run_("find")}
        self.assertEqual({g["torrent"] for g in got.values()}, {True})
        self.transmission("""
say("Progress: 12.5%, dl from 2 of 3 peers (1.5 MB/s), ul to 0 (0 kB/s) [0.00]"); time.sleep(.6)
os.makedirs(to + "/Game"); open(to + "/Game/Game.exe", "wb").write(b"MZ" * 50)
subprocess.run([script]); say("Seeding, uploading to 0 of 3 peer(s), 0 kB/s [0.00]"); time.sleep(60)""")
        for n in ("Seeded", "Magnetic"):
            rows = self.run_("install", got[n]["id"])
            self.assertEqual(rows[-1]["ok"], True)
            self.assertIn(f"{n}   12.5%   2 peers   1.5 MB/s", [r.get("text") for r in rows])
            self.assertTrue((self.m.GAMES / f"Windows/{n}/Game/Game.exe").is_file())
        self.assertEqual([p.name for p in self.m.GAMES.iterdir()], ["Windows"])
        with redirect_stdout(io.StringIO()), self.assertRaises(self.m.Problem) as e:
            self.m.main(["install", got["Evil"]["id"]])
        self.assertIn("magnet", str(e.exception))
        shutil.rmtree(self.m.GAMES)
        for body, why in (("sys.exit(1)", "could not be downloaded"), ("time.sleep(60)", "Nobody")):
            self.transmission(body)
            self.m.PATIENCE = 1
            with redirect_stdout(io.StringIO()), self.assertRaises(self.m.Problem) as e:
                self.m.main(["install", got["Magnetic"]["id"]])
            self.assertIn(why, str(e.exception))
            self.assertEqual(list(self.m.GAMES.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
