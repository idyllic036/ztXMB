#!/usr/bin/python3 -I
"""zrn-games against small made-up games and pretend emulators.

  test_games.py ZRN_GAMES [ZRN_PADMAP PROFILES]

Everything happens in a temporary home. The pretend emulators are scripts that
write down how they were started. No real game, emulator or keyboard is used;
with ZRN_PADMAP only its "match" command runs.
"""
import json, os, shutil, signal, socket, struct, subprocess, sys, tempfile, threading, time, unittest, zlib
from pathlib import Path

TOOL = Path(sys.argv[1]).resolve()
PADMAP = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
PROFILES = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
PNG = b"\x89PNG\r\n\x1a\n" + b"\0" * 32


def sfo(**kv):
    keys, values, index = b"", b"", b""
    for k, v in sorted(kv.items()):
        v = v.encode() + b"\0"
        index += struct.pack("<HHIII", len(keys), 0x0204, len(v), len(v), len(values))
        keys += k.encode() + b"\0"
        values += v
    ko = 20 + len(index)
    return b"\0PSF" + struct.pack("<4I", 0x101, ko, ko + len(keys), len(kv)) + index + keys + values


def iso(files, raw=False):
    """A tiny ISO 9660 image; files: {"DIR/NAME": bytes}"""
    dirs, sectors, nxt = {"": 20}, {}, 30
    for name in files:
        d = name.rpartition("/")[0]
        if d and d not in dirs:
            dirs[d] = 20 + len(dirs)

    def record(name, lba, size, is_dir):
        n = len(name)
        body = struct.pack("<BBI", 0, 0, lba)[1:] + struct.pack(">I", lba) + struct.pack("<I", size) + \
            struct.pack(">I", size) + b"\0" * 7 + bytes([2 if is_dir else 0, 0, 0]) + \
            struct.pack("<H", 1) + struct.pack(">H", 1) + bytes([n]) + name + (b"" if n % 2 else b"\0")
        return bytes([len(body) + 1]) + body
    places = {}
    for name, data in files.items():
        places[name] = nxt
        for i in range(0, max(len(data), 1), 2048):
            sectors[nxt] = data[i:i + 2048]
            nxt += 1
    for d, lba in dirs.items():
        out = record(b"\0", lba, 2048, True) + record(b"\1", 20, 2048, True)
        if d == "":
            out += b"".join(record(s.encode(), l, 2048, True) for s, l in dirs.items() if s)
        for name, data in files.items():
            if name.rpartition("/")[0] == d:
                out += record((name.rpartition("/")[2] + ";1").encode(), places[name], len(data), False)
        sectors[lba] = out
    pvd = bytearray(2048)
    pvd[0:6] = b"\x01CD001"
    root = record(b"\0", 20, 2048, True)
    pvd[156:156 + len(root)] = root
    sectors[16] = bytes(pvd)
    img = b""
    for i in range(nxt):
        s = sectors.get(i, b"").ljust(2048, b"\0")
        img += b"\0" * 24 + s + b"\0" * 280 if raw else s
    return img


def nintendo(gid, title, wii):
    h = bytearray(0x440)
    h[0:6] = gid
    h[0x18:0x20] = b"\x5d\x1c\x9e\xa3\0\0\0\0" if wii else b"\0\0\0\0\xc2\x33\x9f\x3d"
    h[0x20:0x20 + len(title)] = title
    return bytes(h)


FIRMWARE = json.loads(subprocess.check_output([sys.executable, "-I", "-c", """
import importlib.machinery, importlib.util, json, sys
sys.dont_write_bytecode = True
l = importlib.machinery.SourceFileLoader("g", sys.argv[1])
m = importlib.util.module_from_spec(importlib.util.spec_from_loader("g", l)); l.exec_module(m)
print(json.dumps(m.FIRMWARE))""", str(TOOL)]))

FAKE = r"""#!/usr/bin/python3 -I
import json, os, signal, sys, time
me = os.path.basename(os.path.dirname(sys.argv[0])) if sys.argv[0].endswith("AppRun") else os.path.basename(sys.argv[0])
log = open(os.environ["FAKE_LOG"], "a")
def say(**k): log.write(json.dumps(dict(k, emu=me)) + "\n"); log.flush()
say(argv=sys.argv[1:], cwd=os.getcwd(), path_env=os.environ.get("ZRN_GAMES_DIR"))
if "--installfw" in sys.argv:  # like RPCS3 0.0.44: unpacks, logs, aborts
    d = os.environ["XDG_CONFIG_HOME"] + "/rpcs3/dev_flash/"
    pup = open(sys.argv[-1], "rb").read()
    files = json.loads(os.environ["FAKE_FIRMWARE"])
    for f in files[:-1] if b"BROKEN" in pup else files:
        os.makedirs(os.path.dirname(d + f), exist_ok=True)
        open(d + f, "w").write("release:04.9200:\nbuild:0,0:x\n")
    if b"SLOW" in pup: say(ready=1); time.sleep(60)
    os.makedirs(os.environ["XDG_CACHE_HOME"] + "/rpcs3", exist_ok=True)
    with open(os.environ["XDG_CACHE_HOME"] + "/rpcs3/RPCS3.log", "w") as f:
        if b"BROKEN" not in pup: f.write("GUI: Successfully installed PS3 firmware version 4.92.\n")
    os.abort()
if me == "zrn-proton":
    if sys.argv[1] == "status": print(json.dumps({"umu": True, "proton": "GE"})); sys.exit()
    if sys.argv[1] == "list":
        e = os.path.join(os.environ["ZRN_GAMES_DIR"], "NFS Most Wanted/speed.exe")
        if os.path.exists(e): print(json.dumps({"name": "NFS Most Wanted", "exe": e, "icon": None, "prefix": "x"}))
        sys.exit()
    if sys.argv[1] in ("add", "remove", "kill"): sys.exit()
exec(os.environ.get("FAKE_EXEC", ""))
if os.environ.get("FAKE_STAY"):
    if os.environ.get("FAKE_DETACH") and os.fork() == 0:  # a helper that hides and does not listen
        os.setsid()
        if os.fork(): os._exit(0)
        signal.signal(signal.SIGTERM, signal.SIG_IGN); time.sleep(300); os._exit(0)
    def term(*_): say(term=1); time.sleep(0.3); sys.exit(0)
    signal.signal(signal.SIGTERM, term)
    say(ready=1)
    while True: time.sleep(0.05)
sys.exit(int(os.environ.get("FAKE_EXIT", "0")))
"""


class Games(unittest.TestCase):
    maxDiff = None

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="zrn-games-test."))
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        self.home, self.games = self.tmp / "home", self.tmp / "home/Games"
        self.bin, self.emu, self.log = self.tmp / "bin", self.tmp / "emu", self.tmp / "log"
        for d in (self.home, self.bin, self.emu, self.tmp / "run"):
            d.mkdir(parents=True)
        self.env = {"HOME": str(self.home), "PATH": str(self.bin), "LANG": "C.UTF-8",
                    "XDG_RUNTIME_DIR": str(self.tmp / "run"), "ZRN_EMU_ROOT": str(self.emu),
                    "FAKE_LOG": str(self.log), "ZRN_JOURNAL": "/nonexistent", "FAKE_FIRMWARE": json.dumps(FIRMWARE)}
        # Never the machine's own programs, whatever is installed there.
        for n in ("gamemoderun", "zrn-padmap"):
            self.script(n, '#!/bin/sh\nexit 1\n' if n == "zrn-padmap" else '#!/bin/sh\nexec "$@"\n')
        if PADMAP:
            self.env["ZRN_PADMAP_DATA"] = str(PROFILES)
            # "run" is a stand-in: it must not touch keyboards here.
            self.script("zrn-padmap", f"""#!/usr/bin/python3 -I
import json, os, sys
a = sys.argv[1:]
if a[0] == "match": os.execv({str(PADMAP)!r}, ["zrn-padmap"] + a)
with open(os.environ["FAKE_LOG"], "a") as f: f.write(json.dumps({{"emu": "zrn-padmap", "argv": a}}) + "\\n")
if a[0] == "run":
    c = a[a.index("--") + 1:]
    os.execvp(c[0], c)
""")

    def script(self, name, text):
        p = self.bin / name
        p.write_text(text)
        p.chmod(0o755)

    def emulators(self):
        for n in ("rpcs3", "pcsx2", "duckstation"):
            p = self.emu / n / "AppRun"
            p.parent.mkdir(exist_ok=True)
            p.write_text(FAKE)
            p.chmod(0o755)
        for n in ("dolphin-emu", "zrn-proton"):
            self.script(n, FAKE)

    def put(self, name, data):
        p = self.games / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        return p

    def call(self, *a, ok=True, **env):
        r = subprocess.run([str(TOOL), *map(os.fspath, a)], env=dict(self.env, **env), capture_output=True, timeout=60)
        if ok:
            self.assertEqual(r.returncode, 0, r.stderr.decode())
            self.assertEqual(r.stderr.decode(), "")
        else:
            self.assertNotEqual(r.returncode, 0)
            self.assertNotIn(b"Traceback", r.stderr)
        return r.stdout.decode()

    def list(self):
        return {g["name"]: g for g in map(json.loads, self.call("list").splitlines())}

    def systems(self):
        return {s["system"]: s for s in map(json.loads, self.call("systems").splitlines())}

    def logged(self, emu=None):
        rows = [json.loads(l) for l in self.log.read_text().splitlines()] if self.log.exists() else []
        return [r for r in rows if emu in (None, r["emu"])]

    def ps3(self, name="Weird Folder", title="NEED FOR SPEED™: Most Wanted", **kv):
        base = f"PS3/{name}/PS3_GAME/"
        kv = {"TITLE": title, "TITLE_ID": "BLUS00000", "CATEGORY": "DG", **kv}
        self.put(base + "PARAM.SFO", sfo(**kv))
        self.put(base + "ICON0.PNG", PNG)
        return self.put(base + "USRDIR/EBOOT.BIN", b"SCE\0").parents[2]

    def bios(self, system):
        if system == "ps1":
            d = b"Sony Computer Entertainment Inc.\0System ROM Version 4.1 12/16/97 A\0"
            return d.ljust(512 << 10, b"\0")
        d = b"\0" * 0x2700 + b"RESET\0\0\0\0\0" + b"\0" * 6 + b"ROMDIR\0\0\0\0" + b"\0" * 6 + b"ROMVER\0\0\0\0" + \
            b"\0" * 6 + b"0230EC20080220\n"
        return d.ljust(4 << 20, b"\0")

    # ---- finding ----

    def test_empty(self):
        self.assertEqual(self.call("list"), "")
        s = self.systems()
        self.assertEqual(list(s), ["ps3", "ps2", "ps1", "gc", "wii", "windows"])
        for v in s.values():
            self.assertFalse(v["installed"] or v["ready"])
            self.assertIn("not installed", v["why"])
        self.assertEqual(s["gc"]["folder"], str(self.games / "GameCube"))

    def test_titles(self):
        self.emulators()
        res = self.emu / "pcsx2/usr/bin/resources"
        res.mkdir(parents=True)
        (res / "GameIndex.yaml").write_text(
            '# list\nSLUS-21266:\n  name: "Other"\nSLUS-21267:\n  name-sort: "x"\n  name: "Need for Speed - Most Wanted"\n  region: "NTSC-U"\nSLUS-21268:\n  name: "Next"\n')
        res = self.emu / "duckstation/usr/bin/resources"
        res.mkdir(parents=True)
        (res / "gamedb.yaml").write_text('SCUS-94163:\n  name: "Two Discs (Disc 1)"\nSCUS-94164:\n  name: "Two Discs (Disc 2)"\n')
        cnf = b"BOOT2 = cdrom0:\\SLUS_212.67;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n"
        self.ps3()
        self.put("PS3/disc.iso", iso({"PS3_GAME/PARAM.SFO": sfo(TITLE="Iso Game", TITLE_ID="BLES00001"),
                                      "PS3_GAME/ICON0.PNG": PNG}))
        self.put("PS2/a/nfsmw.iso", iso({"SYSTEM.CNF": cnf}))
        self.put("PS2/Unknown_Game (Europe) (En,Fr) [!].iso", iso({"SYSTEM.CNF": cnf.replace(b"212.67", b"999.99")}))
        self.put("PS2/Packed Game (USA).chd", b"MComprHD" + b"\0" * 100)
        psx = iso({"SYSTEM.CNF": b"BOOT = cdrom:\\SCUS_941.63;1\r\n"}, raw=True)
        self.put("PS1/Two Discs (Disc 1).bin", psx)
        self.put("PS1/Two Discs (Disc 1).cue", b'FILE "Two Discs (Disc 1).bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n')
        self.put("PS1/Two Discs (Disc 2).bin", psx.replace(b"941.63", b"941.64"))
        self.put("PS1/Two Discs (Disc 2).cue", b'FILE "Two Discs (Disc 2).bin" BINARY\r\n')
        self.put("PS1/Pocket/EBOOT.PBP", self.pbp())
        self.put("GameCube/x.iso", nintendo(b"GOWE69", b"Need for Speed Most Wanted", False))
        self.put("GameCube/y.rvz", b"RVZ\x01".ljust(0x48, b"\0") + struct.pack(">4I", 1, 5, 5, 131072) +
                 nintendo(b"GMSE01", b"Super Test", False)[:128] + b"\0" * 100)
        self.put("GameCube/wii in the wrong folder.wbfs",
                 b"WBFS\0\0\0\0\x09".ljust(512, b"\0") + nintendo(b"RMGE01", b"Wii Test", True))
        self.put("Wii/z.ciso", b"CISO".ljust(0x8000, b"\0") + nintendo(b"RSBE01", b"Ciso Test", True))
        z = zlib.compress(nintendo(b"GZLE01", b"Gcz Test", False))
        self.put("Wii/g.gcz", b"\x01\xc0\x0b\xb1" + struct.pack("<IQQII", 0, len(z), 0x440, 16384, 1) +
                 struct.pack("<Q", 0) + b"\0\0\0\0" + z)
        self.put("Windows/NFS Most Wanted/speed.exe", b"MZ")
        self.put("PS2/readme.txt", b"no game")
        self.put("PS2/.hidden.iso", b"")
        g = self.list()
        want = {"NEED FOR SPEED™: Most Wanted": "ps3", "Iso Game": "ps3", "Need for Speed - Most Wanted": "ps2",
                "Unknown Game": "ps2", "Packed Game": "ps2", "Two Discs (Disc 1)": "ps1", "Two Discs (Disc 2)": "ps1",
                "Pbp Game": "ps1", "Need for Speed Most Wanted": "gc", "Super Test": "gc", "Wii Test": "wii",
                "Ciso Test": "wii", "Gcz Test": "gc", "NFS Most Wanted": "windows"}
        self.assertEqual({k: v["system"] for k, v in g.items()}, want)
        self.assertEqual(set(g["Iso Game"]), {"id", "name", "system", "path", "icon", "profile", "ready", "why"})
        self.assertEqual(Path(g["NEED FOR SPEED™: Most Wanted"]["icon"]).name, "ICON0.PNG")
        for n in ("Iso Game", "Pbp Game"):
            self.assertEqual(Path(g[n]["icon"]).read_bytes()[:8], PNG[:8])
        self.assertTrue(g["Super Test"]["ready"])
        self.assertIn("system software", g["Iso Game"]["why"])
        self.assertIn("your own console", g["Packed Game"]["why"])
        if PADMAP:
            for n in ("NEED FOR SPEED™: Most Wanted", "Need for Speed - Most Wanted", "Need for Speed Most Wanted",
                      "NFS Most Wanted"):
                self.assertEqual(g[n]["profile"], "nfs-mw", n)
            self.assertEqual(g["Super Test"]["profile"], "gamepad")
        self.assertEqual(self.list(), g)  # the same from the cache

    def pbp(self):
        a = sfo(TITLE="Pbp Game", DISC_ID="SLUS00594")
        off = [40, 40 + len(a)] + [40 + len(a) + len(PNG)] * 6
        return b"\0PBP" + struct.pack("<I8I", 0x10000, *off) + a + PNG

    def test_installed_ps3_games(self):
        for cat, title in (("HG", "From The Store"), ("GD", "Only Data")):
            d = self.home / ".config/rpcs3/dev_hdd0/game" / f"NPUB0000{len(title)}"
            (d / "USRDIR").mkdir(parents=True)
            (d / "PARAM.SFO").write_bytes(sfo(TITLE=title, CATEGORY=cat))
            (d / "USRDIR/EBOOT.BIN").write_bytes(b"x")
        self.assertEqual(list(self.list()), ["From The Store"])

    def test_hostile_files(self):
        good = iso({"SYSTEM.CNF": b"BOOT2 = cdrom0:\\SLUS_212.67;1"})
        import random
        rnd = random.Random(1)
        for i in range(60):  # damaged in every place
            b = bytearray(good)
            for _ in range(200):
                b[rnd.randrange(16 * 2048, len(b))] = rnd.randrange(256)
            self.put(f"PS2/bad{i}.iso", bytes(b))
        full = {"rvz": b"RVZ\x01" + b"\xff" * 200, "gcz": b"\x01\xc0\x0b\xb1" + b"\xff" * 200, "ciso": b"CISO",
                "wbfs": b"WBFS\0\0\0\0\xff", "iso": b"", "gcm": b"\xff" * 300}
        for ext, d in full.items():
            self.put(f"GameCube/bad.{ext}", d)
        self.ps3("Broken", title="x")
        (self.games / "PS3/Broken/PS3_GAME/PARAM.SFO").write_bytes(b"\0PSF" + b"\xff" * 40)
        self.put("PS1/up.cue", b'FILE "../../../../etc/passwd" BINARY\nFILE "\0x" BINARY\n')
        self.put("PS1/self.m3u", b"self.m3u\n")
        self.put("PS1/$(touch hacked);'\"`id`\n\x1b[31m.iso", b"")
        raw = os.fsencode(self.games) + b"/PS1/bad\xff\xfename.iso"
        open(raw, "wb").close()
        os.symlink(self.games, self.games / "PS1/loop")
        os.symlink("/nonexistent", self.games / "PS1/dangling.iso")
        g = self.list()
        self.assertIn("Broken", g)
        for name in g:
            self.assertTrue(name.isprintable() and name)
        self.assertFalse(any("hacked" in p.name and not p.name.endswith(".iso") for p in self.tmp.rglob("*")))
        bad = next(v for v in g.values() if "name.iso" in v["path"])
        self.emulators()
        (self.games / "BIOS").mkdir()
        (self.games / "BIOS/a.bin").write_bytes(self.bios("ps1"))
        self.call("run", bad["id"])
        self.assertTrue(self.logged("duckstation")[-1]["argv"][-1].endswith("name.iso"))
        self.call("remove", bad["id"])
        self.assertNotIn(bad["name"], self.list())

    def test_cache_follows_changes(self):
        d = self.ps3(title="Before")
        self.assertIn("Before", self.list())
        time.sleep(0.02)
        (d / "PS3_GAME/PARAM.SFO").write_bytes(sfo(TITLE="After it changed"))
        self.assertIn("After it changed", self.list())
        cache = self.home / ".cache/zrn-xmb/games-cache.json"
        for junk in ("", "[]", '{"x":1}', json.dumps({str(d): 5}), json.dumps({str(d): {"stamp": 1, "info": 2}})):
            cache.write_text(junk)
            self.assertIn("After it changed", self.list())

    def test_many_games_are_fast(self):
        for i in range(400):
            self.put(f"GameCube/{i}.iso", nintendo(b"GTST%02d" % (i % 100), b"Game %d" % i, False))
        self.list()
        t = time.time()
        self.assertEqual(len(self.list()), 400)
        self.assertLess(time.time() - t, 3)

    # ---- add and remove ----

    def test_add_remove(self):
        self.emulators()
        other = self.tmp / "elsewhere"
        other.mkdir()
        p = other / "disc.iso"
        p.write_bytes(nintendo(b"GOWE69", b"Added Game", False))
        gid = json.loads(self.call("add", p))["id"]
        self.assertEqual(self.list()["Added Game"]["id"], gid)
        self.call("add", p, "My Name")
        self.assertEqual(self.list()["My Name"]["id"], gid)
        self.call("remove", gid)
        self.assertEqual(self.list(), {})
        d = self.ps3(title="In Folder")
        gid = self.list()["In Folder"]["id"]
        self.call("remove", gid)
        self.assertEqual(self.list(), {})
        self.assertTrue(d.is_dir())  # the game itself stays
        self.assertEqual(json.loads(self.call("add", d, "Back Again"))["id"], gid)
        self.assertIn("Back Again", self.list())
        (other / "x.exe").write_bytes(b"MZ")
        self.assertEqual(json.loads(self.call("add", other / "x.exe"))["system"], "windows")
        self.assertEqual(self.logged("zrn-proton")[-1]["argv"], ["add", str(other / "x.exe")])
        (other / "notes.txt").write_text("hi")
        self.assertIn("not a game", self.call("add", other / "notes.txt", ok=False))
        self.call("add", other / "missing.iso", ok=False)
        self.call("remove", "ps3-000000000000", ok=False)
        (self.home / ".local/share/zrn-xmb/emu-games.json").write_text('{"added": 5, "hidden": [1, {}]}')
        self.list()
        self.call("add", p)

    # ---- running ----

    def ready(self):
        self.emulators()
        self.put("BIOS/scph.bin", self.bios("ps1"))
        self.put("BIOS/ps2.bin", self.bios("ps2"))
        pup = self.put("PS3UPDAT.PUP", b"SCEUF\0\0\0" + b"\0" * 100)
        self.assertEqual(json.loads(self.call("setup", "ps3", pup))["firmware"], "4.92")

    def test_run(self):
        self.ready()
        self.assertTrue(all(s["ready"] for s in self.systems().values()), self.systems())
        ps3 = self.ps3(name="-dash first", title="A")
        ps2 = self.put("PS2/-b.iso", iso({}))
        ps1 = self.put("PS1/c $(id).iso", iso({}))
        gc = self.put("GameCube/d.iso", nintendo(b"GOWE69", b"Need for Speed Most Wanted", False))
        wii = self.put("Wii/e.iso", nintendo(b"RSBE01", b"E", True))
        exe = self.put("Windows/NFS Most Wanted/speed.exe", b"MZ")
        g = {v["system"]: v for v in self.list().values()}
        want = {"ps3": ("rpcs3", ["--no-gui", "--fullscreen", str(ps3)]),
                "ps2": ("pcsx2", ["-batch", "-nogui", "-fullscreen", "-fastboot", "--", str(ps2)]),
                "ps1": ("duckstation", ["-batch", "-nogui", "-fullscreen", "-fastboot", "--", str(ps1)]),
                "gc": ("dolphin-emu", ["-b", "-e", str(gc)]), "wii": ("dolphin-emu", ["-b", "-e", str(wii)]),
                "windows": ("zrn-proton", ["run", str(exe)])}
        for s, (emu, argv) in want.items():
            self.call("run", g[s]["id"])
            self.assertEqual(self.logged(emu)[-1]["argv"], argv)
            if PADMAP:
                pad = self.logged("zrn-padmap")[-1]["argv"]
                self.assertEqual(pad[:5], ["run", "--system", s, g[s]["profile"], "--"])
        r = subprocess.run([str(TOOL), "run", g["gc"]["id"]], env=dict(self.env, FAKE_EXIT="3"))
        self.assertEqual(r.returncode, 3)
        self.assertEqual(list((self.tmp / "run/zrn-games").iterdir()), [])

    def test_not_ready(self):
        self.ps3(title="A")
        gid = self.list()["A"]["id"]
        self.assertIn("RPCS3 is not installed", self.call("run", gid, ok=False))
        self.emulators()
        self.assertIn("system software", self.call("run", gid, ok=False))
        self.assertEqual(self.logged("rpcs3"), [])
        for bad in ("x", "../../etc-000000000000", "ps3-00000000000g", "", "-h"):
            self.call("run", bad, ok=False)
            self.call("kill", bad, ok=False)

    def start(self, gid):
        p = subprocess.Popen([str(TOOL), "run", gid], env=dict(self.env, FAKE_STAY="1"))
        for _ in range(200):
            if any("ready" in r for r in self.logged()):
                return p
            time.sleep(0.05)
        p.kill()
        self.fail("did not start")

    def test_kill(self):
        self.ready()
        self.put("GameCube/d.iso", nintendo(b"GOWE69", b"D", False))
        gid = self.list()["D"]["id"]
        self.call("kill", gid, ok=False)
        p = self.start(gid)
        self.assertIn("already running", self.call("run", gid, ok=False))
        self.call("kill", gid)
        self.assertEqual(p.wait(10), 0)
        self.assertEqual(len([r for r in self.logged("dolphin-emu") if "term" in r]), 1)  # asked exactly once
        self.log.unlink()
        p = self.start(gid)
        p.send_signal(signal.SIGTERM)
        self.assertEqual(p.wait(10), 0)
        self.assertEqual(len([r for r in self.logged("dolphin-emu") if "term" in r]), 1)
        # a stale file with somebody else's process number does no harm
        f = self.tmp / "run/zrn-games" / f"{gid}.pid"
        f.write_text(f"{os.getpid()} 12345\n")
        self.call("kill", gid, ok=False)

    def tree(self):
        """Everything that still runs out of this test's folder"""
        out = []
        for p in os.listdir("/proc"):
            if p.isdigit():
                try:
                    if str(self.tmp).encode() in Path(f"/proc/{p}/environ").read_bytes() and \
                            Path(f"/proc/{p}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z":
                        out.append(int(p))
                except OSError:
                    pass
        return out

    def test_nothing_is_left(self):
        self.ready()
        self.put("GameCube/d.iso", nintendo(b"GOWE69", b"D", False))
        gid = self.list()["D"]["id"]
        for what in (("open", "ps3"), ("run", gid)):
            for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP, signal.SIGKILL):
                if sig in (signal.SIGINT, signal.SIGHUP) and what[1] != "ps3":  # 8 s each
                    continue
                self.log.unlink(missing_ok=True)
                p = subprocess.Popen([str(TOOL), *what], start_new_session=True,
                                     env=dict(self.env, FAKE_STAY="1", FAKE_DETACH="1"))
                for _ in range(200):
                    if any("ready" in r for r in self.logged()):
                        break
                    time.sleep(0.05)
                self.assertGreaterEqual(len(self.tree()), 4)  # tool, guard, emulator, helper
                p.send_signal(sig)
                p.wait(20)
                for _ in range(240):
                    if not self.tree():
                        break
                    time.sleep(0.05)
                self.assertEqual(self.tree(), [], (what, sig))
                self.assertEqual(len([r for r in self.logged() if "term" in r]), 1, (what, sig))

    # ---- the journal ----

    def journal(self):
        """A pretend journald: {identifier: [(level, line)]}"""
        srv = socket.socket(socket.AF_UNIX)
        path = str(self.tmp / "journal")
        srv.bind(path)
        srv.listen()
        got = {}

        def client(c):
            f = c.makefile("rb")
            head = [f.readline().decode().strip() for _ in range(7)]
            rows = got.setdefault(head[0], [])
            for line in f:
                rows.append((int(line[1:2]), line[3:-1].decode()))

        def accept():
            while True:
                try:
                    c = srv.accept()[0]
                except OSError:
                    return
                threading.Thread(target=client, args=(c,), daemon=True).start()
        threading.Thread(target=accept, daemon=True).start()
        self.addCleanup(srv.close)
        self.env["ZRN_JOURNAL"] = path
        return got

    def ended(self, got, app):
        for _ in range(100):
            rows = got.get(app, [])
            if rows and rows[-1][1].startswith("Ended"):
                return rows
            time.sleep(0.02)
        self.fail(got)

    def test_journal(self):
        self.ready()
        got = self.journal()
        self.put("GameCube/d.iso", nintendo(b"GOWE69", b"D Game", False))
        self.ps3(title="P Game")
        self.put("Windows/NFS Most Wanted/speed.exe", b"MZ")
        g = {v["system"]: v for v in self.list().values()}
        say = r"""print("one", flush=True); print("\x1b[31mtwo\x1b[0m\x07", file=sys.stderr, flush=True); sys.stdout.write("no end")"""
        r = subprocess.run([str(TOOL), "run", g["gc"]["id"]], env=dict(self.env, FAKE_EXEC=say, FAKE_EXIT="3"),
                           capture_output=True)
        self.assertEqual((r.returncode, r.stdout), (3, b""))
        self.assertEqual(self.ended(got, "zrn-app-dolphin"),
                         [(5, "D Game"), (6, "one"), (6, "two"), (6, "no end"), (5, "Ended (3).")])
        self.assertIn("Logger.Options.Verbosity=3", self.logged("dolphin-emu")[-1]["argv"])
        # RPCS3 only writes a file; its notices are left out
        log = self.home / ".cache/rpcs3/RPCS3.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text("·E 0:00:01.000001 old line\n" * 50)
        code = r"""
f = open(os.environ["HOME"] + "/.cache/rpcs3/RPCS3.log", "wb")
f.write("RPCS3 v0\n·! 0:00:00.000017 SYS: quiet\n  more quiet\n·E 0:00:01.000017 {PPU} bad\n  more bad\n".encode()); f.flush()
time.sleep(0.6); f.write("·S 0:00:02.000017 done\n·W 0:00".encode()); f.flush()"""
        self.call("run", g["ps3"]["id"], FAKE_EXEC=code)
        self.assertEqual(self.ended(got, "zrn-app-rpcs3"),
                         [(5, "P Game"), (6, "RPCS3 v0"), (3, "·E 0:00:01.000017 {PPU} bad"), (3, "more bad"),
                          (6, "·S 0:00:02.000017 done"), (5, "Ended.")])
        # detailed
        conf = self.home / ".config/zrn-xmb/logscreen.conf"
        conf.parent.mkdir(parents=True, exist_ok=True)
        code = r"""
say(proton_log=os.environ.get("PROTON_LOG"), umu=os.environ.get("UMU_LOG"))
if os.environ.get("PROTON_LOG_DIR"): open(os.environ["PROTON_LOG_DIR"] + "/steam-1.log", "w").write("wine line\n")"""
        self.call("run", g["windows"]["id"], FAKE_EXEC=code)
        self.assertEqual([r["umu"] for r in self.logged("zrn-proton") if "umu" in r][-1:], [None])
        self.ended(got, "zrn-app-proton")
        conf.write_text("enabled = true\ndetail = detailed\n")
        self.call("run", g["windows"]["id"], FAKE_EXEC=code)
        self.assertIn({"proton_log": "1", "umu": "debug", "emu": "zrn-proton"}, self.logged("zrn-proton"))
        time.sleep(0.2)
        self.assertIn((6, "wine line"), self.ended(got, "zrn-app-proton"))
        self.assertEqual(list((self.home / ".cache/zrn-xmb").glob("log-*")), [])

    def test_floods_do_not_hold_a_game_up(self):
        self.ready()
        got = self.journal()
        code = r"""
b, t = b"a flood of lines\n" * 4000, time.time()
for _ in range(200): os.write(1, b)
say(took=time.time() - t)"""
        self.call("open", "gc", FAKE_EXEC=code)
        rows = self.ended(got, "zrn-app-dolphin")
        self.assertLess(len(rows), 500)
        left = sum(int(r[1][1:].split()[0]) for r in rows if "left out" in r[1])
        self.assertGreater(left, 100000)
        took = [r["took"] for r in self.logged("dolphin-emu") if "took" in r][0]
        print(f"[flood: 800000 lines in {took:.2f} s]", end="", flush=True)
        self.assertLess(took, 5)

    # ---- setting up ----

    def test_firmware_is_all_or_nothing(self):
        self.emulators()
        flash = self.home / ".config/rpcs3/dev_flash"
        pup = self.tmp / "x.PUP"
        ready = lambda: self.systems()["ps3"]["ready"]
        for f in FIRMWARE[:-1]:  # half a firmware, from somewhere else
            (flash / f).parent.mkdir(parents=True, exist_ok=True)
            (flash / f).write_text("release:04.9000:\n")
        self.assertFalse(ready())
        pup.write_bytes(b"SCEUF\0\0\0BROKEN")
        self.call("setup", "ps3", pup, ok=False)
        self.assertFalse(ready())
        pup.write_bytes(b"SCEUF\0\0\0SLOW")
        p = subprocess.Popen([str(TOOL), "setup", "ps3", str(pup)], env=self.env, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL)
        while not any("ready" in r for r in self.logged("rpcs3")):
            time.sleep(0.05)
        self.assertFalse(ready())
        self.assertIn("Another", self.call("setup", "ps3", pup, ok=False))
        p.kill()
        p.wait()
        while self.tree():
            time.sleep(0.05)
        self.assertFalse(ready())
        pup.write_bytes(b"SCEUF\0\0\0")
        self.assertEqual(json.loads(self.call("setup", "ps3", pup))["firmware"], "4.92")
        self.assertTrue(ready())
        self.assertEqual([x.name for x in flash.parent.glob(".zrn-setup-*")], [])
        pup.write_bytes(b"SCEUF\0\0\0BROKEN")  # a failed update keeps the old one
        self.call("setup", "ps3", pup, ok=False)
        self.assertTrue(ready())

    def test_setup(self):
        self.emulators()
        pup = self.tmp / "PS3UPDAT.PUP"
        pup.write_bytes(b"SCEUF\0\0\0BROKEN")
        self.assertIn("damaged", self.call("setup", "ps3", pup, ok=False))
        pup.write_bytes(b"nonsense")
        self.assertIn("neither", self.call("setup", "ps3", pup, ok=False))
        one, two = self.tmp / "my bios.bin", self.tmp / "p2.rom0"
        one.write_bytes(self.bios("ps1"))
        two.write_bytes(self.bios("ps2"))
        self.call("setup", "ps2")  # settings from before there was a BIOS
        self.assertIn("BIOS of a PlayStation 2", self.call("setup", "ps1", two, ok=False))
        self.assertIn("not a BIOS", self.call("setup", "ps1", pup, ok=False))
        self.assertEqual(json.loads(self.call("setup", "ps1", one))["version"], "4.1 12/16/97 A")
        self.assertEqual(json.loads(self.call("setup", "ps2", two))["version"], "0230EC20080220")
        self.assertTrue((self.games / "BIOS/my_bios.bin").is_file())
        self.assertIn("\nBIOS = p2.rom0\n", (self.home / ".config/PCSX2/inis/PCSX2.ini").read_text())
        s = self.systems()
        self.assertTrue(s["ps1"]["ready"] and s["ps2"]["ready"])
        self.call("setup", "gc", one, ok=False)
        self.call("setup", "nes", ok=False)
        self.call("open", "windows", ok=False)
        self.call("open", "ps3")
        self.assertEqual(self.logged("rpcs3")[-1]["argv"], [])

    def test_settings_files(self):
        self.emulators()
        for s in ("ps3", "ps2", "ps1", "gc"):
            self.call("setup", s)
        c = self.home / ".config"
        ini = (c / "PCSX2/inis/PCSX2.ini").read_text()
        for t in ("Renderer = 14", "SetupWizardIncomplete = false", f"RecursivePaths = {self.games}/PS2",
                  "Cross = SDL-0/FaceSouth\nCross = SDL-1/FaceSouth", "LUp = SDL-0/-LeftY"):
            self.assertIn(t, ini)
        duck = (self.home / ".local/share/duckstation/settings.ini").read_text()
        self.assertIn("Cross = SDL-0/A\n", duck)
        self.assertIn(f"SearchDirectory = {self.games}/BIOS", duck)
        pad = c / "dolphin-emu/GCPadNew.ini"
        self.assertIn("Buttons/A = `SDL/0/Xbox 360 Controller:Button S`", pad.read_text())
        rp = c / "rpcs3/input_configs/global/Default.yml"
        self.assertIn('Player 1 Input:\n  Handler: SDL\n  Device: "Xbox 360 Controller 1"', rp.read_text())
        # Our pad files are renewed; anything the user touched is not.
        user = {c / "PCSX2/inis/PCSX2.ini": "mine", pad: "mine too", c / "rpcs3/config.yml": "a: b"}
        for p, t in user.items():
            p.write_text(t)
        for s in ("ps3", "ps2", "ps1", "gc"):
            self.call("setup", s)
        for p, t in user.items():
            self.assertEqual(p.read_text(), t)
        self.assertEqual(sorted(p.name for p in self.home.rglob(".zrn-*")), [])

    def test_usage(self):
        for a in ((), ("list", "x"), ("run",), ("nope",), ("setup",)):
            r = subprocess.run([str(TOOL), *a], env=self.env, capture_output=True)
            self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1], warnings="ignore")
