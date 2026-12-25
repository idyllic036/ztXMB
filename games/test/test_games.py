#!/usr/bin/python3 -I
"""zrn-games against small made-up games and pretend emulators.

  test_games.py ZRN_GAMES [ZRN_PADMAP PROFILES]

Everything happens in a temporary home. The pretend emulators are scripts that
write down how they were started. No real game, emulator or keyboard is used;
with ZRN_PADMAP only its "match" command runs.
"""
import binascii, gzip, io, json, lzma, os, shutil, signal, socket, struct, subprocess, sys, tempfile, threading, time, unittest, zipfile, zlib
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

def deflate(d):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(d) + c.flush()


def cso(img, magic=b"CISO"):
    blocks = [img[i:i + 2048] for i in range(0, len(img), 2048)]
    out, index = b"", []
    at = 24 + 4 * (len(blocks) + 1)
    for i, b in enumerate(blocks):
        if magic == b"ZISO":  # LZ4: only literals, or zeros as a match with itself
            n = len(b) - 5
            p = b"\x1f\0\1\0" + b"\xff" * ((n - 20) // 255) + bytes([(n - 20) % 255]) + b"\x50" + b[-5:] \
                if not any(b) else b"\xf0" + b"\xff" * ((len(b) - 15) // 255) + bytes([(len(b) - 15) % 255]) + b
            plain = 0
        else:
            p = b if i % 3 == 0 else deflate(b)
            plain = (i % 3 == 0) << 31
        index.append(at + len(out) | plain)
        out += p
    index.append(at + len(out))
    return struct.pack("<4sIQIBBH", magic, 24, len(img), 2048, 1, 0, 0) + struct.pack(f"<{len(index)}I", *index) + out


def chd(img, cd=False):
    """A .chd as chdman makes it, with a simpler Huffman table: all codes have 4 bits"""
    how = [{"id": lzma.FILTER_LZMA1, "dict_size": 1 << 16, "lc": 3, "lp": 0, "pb": 2}]
    if cd:
        img = b"".join(img[i:i + 2352] + bytes(96) for i in range(0, len(img), 2352))
    size, unit = (19584, 2448) if cd else (4096, 2048)
    hunks = [img[i:i + size].ljust(size, b"\0") for i in range(0, len(img), size)]
    bits, out, seen, kinds = "", b"", {}, []
    sizes, full = "", b""  # full: the unpacked map, only for its checksum
    for i, h in enumerate(hunks):
        if h in seen:
            kinds.append(5)
            sizes += f"{seen[h]:020b}"
            full += bytes([5]) + size.to_bytes(3) + seen[h].to_bytes(6) + bytes(2)
            continue
        seen[h] = i
        kind = [1, 0, 4][i % 3]
        if kind == 4:
            p = h
        else:
            data = b"".join(h[j:j + 2352] for j in range(0, size, 2448)) if cd else h
            p = deflate(data) if kind == 0 else lzma.compress(data, lzma.FORMAT_RAW, filters=how)
            if cd:
                p = b"\0" + struct.pack(">H", len(p)) + p + deflate(bytes(96 * 8))
            sizes += f"{len(p):020b}"
        crc = binascii.crc_hqx(h, 0xffff)
        sizes += f"{crc:016b}"
        full += struct.pack(">B", kind) + len(p).to_bytes(3) + (124 + len(out)).to_bytes(6) + struct.pack(">H", crc)
        kinds.append(kind)
        out += p
    codes, i = "", 0
    while i < len(kinds):  # runs, as chdman packs them
        n = 1
        while i + n < len(kinds) and kinds[i + n] == kinds[i] and n < 200:
            n += 1
        codes += f"{kinds[i]:04b}"
        n -= 1
        i += 1
        if n >= 19:
            codes += f"{8:04b}{n - 19 >> 4:04b}{n - 19 & 15:04b}"
            i += n
        elif 3 <= n <= 18:
            codes += f"{7:04b}{n - 3:04b}"
            i += n
    bits = f"{4:04b}" * 16 + codes + sizes
    m = int(bits.ljust(-(-len(bits) // 8) * 8, "0"), 2).to_bytes(-(-len(bits) // 8))
    m = struct.pack(">I", len(m)) + (124).to_bytes(6) + struct.pack(">H", binascii.crc_hqx(full, 0xffff)) + bytes([20, 20, 20, 0]) + m
    tags = (b"cdzl", b"cdlz") if cd else (b"zlib", b"lzma")
    return struct.pack(">8sII4s4s4s4sQQQII", b"MComprHD", 124, 5, *tags, bytes(4), bytes(4), len(img),
                       124 + len(out), 0, size, unit).ljust(124, b"\0") + out + m


def ps1_bios(letter="A", version="3.0"):
    d = f"Sony Computer Entertainment Inc.\0System ROM Version {version} 12/16/97 {letter}\0".encode()
    return d.ljust(512 << 10, b"\0")


def ps2_bios(ver="0230AC20080220"):
    entry = lambda n, size: n.ljust(10, b"\0") + struct.pack("<HI", 0, size)
    d = b"\0" * 0x2700 + entry(b"RESET", 0x2700) + entry(b"ROMDIR", 80) + entry(b"EXTINFO", 20) + \
        entry(b"ROMVER", 15) + bytes(16)
    d += bytes(32)  # EXTINFO, padded
    d += ver.encode() + b"\n\0"
    return (d + b"9999ZC19990101").ljust(4 << 20, b"\0")  # something else that looks like a version


FAKE = r"""#!/usr/bin/python3 -I
import json, os, signal, sys, time
me = os.path.basename(os.path.dirname(sys.argv[0])) if sys.argv[0].endswith("AppRun") else os.path.basename(sys.argv[0])
log = open(os.environ["FAKE_LOG"], "a")
def say(**k): log.write(json.dumps(dict(k, emu=me)) + "\n"); log.flush()
def bios():
    a, h, c = sys.argv, os.environ["HOME"], os.path.join(os.environ["HOME"], ".config")
    f = {"pcsx2": (a[a.index("-datapath") + 1] if "-datapath" in a else c) + "/PCSX2/inis/PCSX2.ini",
         "duckstation": os.environ.get("XDG_CONFIG_HOME", h + "/.local/share") + "/duckstation/settings.ini"}
    global ini
    ini = f.get(me)
    keys = ("BIOS =", "PathNTSCU =", "PathPAL =", "PathNTSCJ =")
    return [l.split(" = ")[1] for k in keys for l in open(ini).read().split("\n") if l.startswith(k)] if ini and os.path.exists(ini) else None
say(bios=bios(), argv=sys.argv[1:], cwd=os.getcwd(), path_env=os.environ.get("ZRN_GAMES_DIR"))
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
        return ps1_bios() if system == "ps1" else ps2_bios()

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
        self.assertEqual(set(g["Iso Game"]), {"id", "name", "system", "path", "icon", "profile", "ready", "why", "region", "drive", "drive_id", "away"})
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

    # ---- BIOS and regions ----

    def ps2_disc(self, serial):
        return iso({"SYSTEM.CNF": f"BOOT2 = cdrom0:\\{serial};1\r\n".encode(), "X.BIN": bytes(range(256)) * 40})

    def many(self):
        """All regions; the worse one of a region comes first in the alphabet"""
        self.emulators()
        for name, data in {"a1.bin": ps1_bios("A", "2.2"), "b1.bin": ps1_bios("A"), "e1.bin": ps1_bios("E", "4.1"),
                           "j1.bin": ps1_bios("I"), "a2.bin": ps2_bios("0160AC20020207"),
                           "b2.bin": ps2_bios("0200AC20040614"), "c2.bin": ps2_bios("0220AD20060905"),
                           "e2.bin": ps2_bios("0160EC20011004"), "j2.bin": ps2_bios("0100JC20000117")}.items():
            self.put("BIOS/" + name, data)

    def used(self, gid, emu, **env):
        self.call("run", gid, **env)
        return next(r["bios"] for r in reversed(self.logged(emu)) if "bios" in r)

    def test_region_of_every_kind_of_image(self):
        self.many()
        usa, eur, jap = map(self.ps2_disc, ("SLUS_212.67", "SCES_535.57", "SLPM_660.01"))
        raw = lambda s: iso({"SYSTEM.CNF": f"BOOT = cdrom:\\{s};1\r\n".encode()}, raw=True)
        bare = bytearray(iso({"PSX.EXE": b"x"}, raw=True))  # no SYSTEM.CNF, only the licence text
        bare[4 * 2352 + 24:4 * 2352 + 24 + 71] = b"          Licensed  by          Sony Computer Entertainment Euro pe   ".ljust(71)
        files = {"PS2/a.iso": (usa, "usa"), "PS2/b.cso": (cso(eur), "europe"), "PS2/c.zso": (cso(jap, b"ZISO"), "japan"),
                 "PS2/d (USA, Canada) (En,Fr).chd": (b"broken", "usa"), "PS2/e (Germany).gz": (b"broken", "europe"),
                 "PS2/f.chd": (chd(eur), None), "PS2/g.gz": (gzip.compress(jap), None), "PS2/h.iso": (b"", None),
                 "PS1/i.bin": (raw("SLES_000.01"), "europe"), "PS1/k.bin": (bytes(bare), "europe"),
                 "PS1/l.chd": (chd(raw("SCPS_100.01"), cd=True), None), "PS1/m.pbp": (self.pbp(), "usa"),
                 "GameCube/n.iso": (nintendo(b"GOWP69", b"n", False), "europe"),
                 "Wii/o.iso": (nintendo(b"RSBJ01", b"o", True), "japan")}
        for name, (data, _) in files.items():
            self.put(name, data)
        self.put("PS1/p.cue", b'FILE "p1.bin" BINARY\n')
        self.put("PS1/p1.bin", raw("SLUS_000.02"))
        self.put("PS1/q.m3u", b"p.cue\n")
        self.ps3(title="r")
        g = {Path(v["path"]).name: v for v in self.list().values()}
        want = {Path(n).name: r for n, (_, r) in files.items()} | {"q.m3u": "usa", "Weird Folder": "usa"}
        self.assertEqual({n: v["region"] for n, v in g.items()}, want)
        # a packed image is only read at the start
        for n, b in {"a.iso": "b2", "b.cso": "e2", "c.zso": "j2", "f.chd": "e2", "g.gz": "j2", "h.iso": "b2",
                     "e (Germany).gz": "e2"}.items():
            self.assertEqual(self.used(g[n]["id"], "pcsx2"), [b + ".bin"], n)
        # DuckStation has a setting for each region and picks by itself
        self.assertEqual(self.used(g["l.chd"]["id"], "duckstation"), ["b1.bin", "e1.bin", "j1.bin"])
        self.assertEqual(list((self.home / ".cache/zrn-xmb").glob("start-*")), [])

    def test_bios_choice(self):
        self.many()
        got = self.journal()
        ini = self.home / ".config/PCSX2/inis/PCSX2.ini"
        self.put("PS2/u.iso", self.ps2_disc("SLUS_212.67"))
        self.put("PS2/e.iso", self.ps2_disc("SLES_535.57"))
        self.put("PS1/j.iso", iso({"SYSTEM.CNF": b"BOOT = cdrom:\\SLPS_000.01;1"}))
        g = {Path(v["path"]).name: v["id"] for v in self.list().values()}
        rows = {r["system"]: r for r in map(json.loads, self.call("bios").splitlines())}
        self.assertEqual(rows["ps2"]["setting"], "auto")
        self.assertEqual([(c["id"], c["available"]) for c in rows["ps1"]["choices"]],
                         [("auto", True), ("usa", True), ("europe", True), ("japan", True)])
        r = self.used(g["u.iso"], "pcsx2")
        self.assertEqual(r, ["b2.bin"])
        self.assertNotIn("-datapath", self.logged("pcsx2")[-1]["argv"])
        # what is changed during a European game is kept, but not its BIOS
        change = r"""
t = open(ini).read().replace("HideMouseCursor = true", "HideMouseCursor = false").replace("[UI]", "[UI]\nNew = 1")
os.unlink(ini); open(ini, "w").write(t + "[Extra]\nk = 1\nk = 2\n")
d = os.path.dirname(os.path.dirname(ini))
open(d + "/memcards/Mcd001.ps2", "w").write("save"); open(d + "/new.txt", "w").write("new"); open(d + "/inis/secrets.ini", "w").write("s")
"""
        self.assertEqual(self.used(g["e.iso"], "pcsx2", FAKE_EXEC=change), ["e2.bin"])
        text = ini.read_text()
        for part in ("BIOS = b2.bin\n", "HideMouseCursor = false\n", "New = 1\n", "[Extra]\nk = 1\nk = 2\n"):
            self.assertIn(part, text)
        self.assertEqual(text.count("Cross = "), 3)
        self.assertEqual((ini.parents[1] / "memcards/Mcd001.ps2").read_text(), "save")
        self.assertEqual((ini.parents[1] / "new.txt").read_text(), "new")
        self.assertEqual((ini.parent / "secrets.ini").read_text(), "s")
        self.assertEqual(list((self.home / ".cache/zrn-xmb").glob("start-*")), [])
        self.assertIn((5, "Disc from Europe, BIOS of Europe: e2.bin, version 1.60"), self.ended(got, "zrn-app-pcsx2"))
        # two at once, and a killed one whose changes are found later
        env = dict(self.env, FAKE_STAY="1", FAKE_EXEC='open(ini, "a").write("[Late]\\nz = 1\\n")')
        p = subprocess.Popen([str(TOOL), "run", g["e.iso"]], env=env)
        while not any("ready" in r for r in self.logged("pcsx2")):
            time.sleep(0.05)
        self.assertEqual(self.used(g["u.iso"], "pcsx2"), ["b2.bin"])
        self.assertEqual(len(list((self.home / ".cache/zrn-xmb").glob("start-*"))), 1)
        for pid in self.tree():
            os.kill(pid, signal.SIGKILL)
        p.wait()
        # the setting; also for a system whose emulator would choose by itself
        self.assertEqual(json.loads(self.call("bios", "ps2", "japan"))["setting"], "japan")
        self.call("bios", "ps1", "europe")
        self.assertEqual(self.used(g["u.iso"], "pcsx2"), ["j2.bin"])
        self.assertIn("[Late]\nz = 1\n", ini.read_text())
        self.assertEqual(self.used(g["j.iso"], "duckstation"), ["e1.bin"] * 3)
        self.call("bios", "ps2", "auto")
        (self.games / "BIOS/e2.bin").unlink()
        self.assertEqual(self.used(g["e.iso"], "pcsx2"), ["b2.bin"])
        time.sleep(0.2)
        self.assertTrue(any("There is no BIOS of Europe; using the one of USA" in t for _, t in got["zrn-app-pcsx2"]))
        # one the user named in the emulator stays, if it fits
        ini.write_text(ini.read_text().replace("BIOS = b2.bin", "BIOS = a2.bin"))
        self.assertEqual(self.used(g["u.iso"], "pcsx2"), ["a2.bin"])
        for bad in (("ps2",), ("ps2", "mars"), ("gc", "usa")):
            self.call("bios", *bad, ok=False)

    def test_bios_pack(self):
        self.emulators()
        z = self.tmp / "pack.zip"
        with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:
            f.writestr("pack/", b"")
            f.writestr("pack/My PS2 v1.BIN", ps2_bios("0160EC20011004"))
            for ext in ("NVM", "MEC", "ROM1", "EROM"):
                f.writestr("pack/My PS2 v1." + ext, ext.encode())
            f.writestr("pack/My PS2 v1.ROM2", b"ROM1")
            f.writestr("../../../evil.bin", ps2_bios("0100JC20000117"))
            f.writestr("/tmp/zrn-evil/../abs.nvm", b"x")
            f.writestr("rom1.bin", b"stray")
            f.writestr("bomb.bin", bytes(9 << 20))
            f.writestr("one.bin", ps1_bios())
        r = json.loads(self.call("setup", "ps2", z))
        self.assertEqual({(i["file"], i["region"]) for i in r["imported"]},
                         {("My_PS2_v1.bin", "europe"), ("evil.bin", "japan"), ("one.bin", "usa")})
        self.assertEqual(r["left_out"], ["My PS2 v1.ROM2", "abs.nvm", "rom1.bin"])
        self.assertEqual(sorted(p.name for p in (self.games / "BIOS").iterdir()),
                         ["My_PS2_v1.bin", "My_PS2_v1.erom", "My_PS2_v1.mec", "My_PS2_v1.nvm", "My_PS2_v1.rom1",
                          "evil.bin", "one.bin"])
        s = self.systems()
        self.assertTrue(s["ps1"]["ready"] and s["ps2"]["ready"])
        (self.games / "BIOS/My_PS2_v1.nvm").write_text("clock set")
        self.call("setup", "ps2", z)  # again: nothing twice, nothing lost
        self.assertEqual(len(list((self.games / "BIOS").iterdir())), 7)
        self.assertEqual((self.games / "BIOS/My_PS2_v1.nvm").read_text(), "clock set")
        d = self.tmp / "folder"
        d.mkdir()
        (d / "x.bin").write_bytes(ps1_bios("E"))
        self.assertEqual(json.loads(self.call("setup", "ps1", d))["bios"], "x.bin")
        self.assertIn("PlayStation.", self.call("setup", "ps2", d, ok=False))
        z.write_bytes(z.read_bytes()[:-3000] + bytes(3000))
        self.call("setup", "ps2", z, ok=False)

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
        self.assertEqual(json.loads(self.call("setup", "ps1", one))["version"], "3.0")
        self.assertEqual(json.loads(self.call("setup", "ps2", two))["version"], "2.30")
        self.assertTrue((self.games / "BIOS/my_bios.bin").is_file())
        self.assertIn("\nBIOS = p2.bin\n", (self.home / ".config/PCSX2/inis/PCSX2.ini").read_text())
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
    unittest.main(argv=sys.argv[:1] + sys.argv[4:], warnings="ignore")
