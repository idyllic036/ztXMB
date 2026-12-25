#!/usr/bin/python3 -I
"""Finding games on a drive, and the file manager's work. Made-up files in a temporary folder.

  test_find.py            uses the programs and the index of this source tree
"""
import json, os, random, shutil, signal, struct, subprocess, sys, tempfile, time, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.argv, args = [sys.argv[0], str(ROOT / "games/zrn-games")], sys.argv[1:]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_games as T

# What lies about on a Windows drive
TOOLS = """7z 7zFM WinRAR Rar UnRAR notepad++ vlc chrome firefox msedge opera brave Code devenv python pythonw pip git
bash sh node npm java javaw javac ffmpeg ffprobe ffplay obs64 obs32 Discord Update Spotify Teams Zoom Skype Telegram
WhatsApp qbittorrent utorrent BitTorrent rufus etcher putty puttygen pscp WinSCP filezilla HWiNFO64 cpuz gpuz MSIAfterburner
RTSS CrystalDiskInfo64 CrystalDiskMark aida64 prime95 furmark 3dmark cinebench blender gimp-2.10 inkscape krita photoshop
Illustrator Premiere AfterFX Audition audacity Reaper FL64 ableton excel winword powerpnt outlook onenote acrobat AcroRd32
SumatraPDF calibre everything TeamViewer AnyDesk mstsc VirtualBox vmware vmplayer docker kubectl terraform cmake ninja gcc
g++ clang ld make gdb nasm rustc cargo go dotnet nuget msbuild cl link sqlite3 mysql mysqld postgres psql mongod redis-server
nginx httpd php ruby perl lua R Rscript octave matlab maple mathematica autocad acad SketchUp Fusion360 cura PrusaSlicer
arduino processing eclipse idea64 pycharm64 clion64 rider64 studio64 sublime_text atom handbrake makemkv mkvtoolnix-gui
steam EpicGamesLauncher Origin EADesktop upc GalaxyClient Battle.net RiotClientServices unins000 setup install Setup64
vcredist_x64 vc_redist.x64 dxwebsetup DXSETUP CrashReporter helper updater driver nvcplui RadeonSoftware
explorer cmd powershell regedit taskmgr calc mspaint wordpad svchost rundll32 adb fastboot scrcpy Odin3 iTunes
KeePass Bitwarden 1Password Signal Slack Notion Obsidian Evernote Dropbox OneDrive GoogleDriveFS WinDirStat TreeSizeFree
ccleaner malwarebytes mbam avast avg Procmon procexp Autoruns wireshark nmap hashcat john ghidraRun x64dbg ida64 ollydbg
cheatengine-x86_64 ImgBurn PowerISO UltraISO daemon Nero cdburnerxp foobar2000 winamp AIMP mpc-hc64 PotPlayerMini64
kodi plex stremio paint.net PaintDotNet ShareX lightshot greenshot irfanview i_view64 XnView FastStone faststone""".split()
# Not in the program's own list of tools: these must be stopped by the rules alone
OTHERS = """terraform chrome steam Bandicam camtasia fraps dxtory Snagit xsplit voicemeeter equalizerapo thaiphoon occt memtest
speccy recuva defraggler partitionwizard acronis macrium aomei easeus diskgenius ventoy balena rainmeter fences wallpaper32
wallpaper64 lively translucenttb powertoys autohotkey autoit3 launchy keypirinha flow wox listary fluxe lightbulb twinkle
mirage paradox oracle toad dbeaver heidisql postman insomnia fiddler charles burp zap metasploit nessus maltego tor i2p
freenet nordvpn protonvpn mullvad wireguard openvpn hamachi zerotier radmin parsec moonlight sunshine rainway
blackbox horizon monitor phantom spectre titan genesis nova pulse echo orbit eden apex nexus zenith quest""".split()
PC = {  # folder: (files, the name in the index, sure)
    "Grand Theft Auto V Enhanced": (["PlayGTAV.exe", "GTA5_Enhanced.exe", "unins000.exe", "BattlEye/BEService_x64.exe",
                                     "_Redist/dxwebsetup.exe"], "PlayGTAV.exe", "Grand Theft Auto V Enhanced", True),
    "Program Files (x86)/Steam/steamapps/common/Hades": (["x86/Hades.exe", "x64/Hades.exe", "steam_api.dll"],
                                                          "x86/Hades.exe", "Hades", True),
    "Games/Celeste": (["Celeste.exe", "steam_api.dll"], "Celeste.exe", "Celeste", True),
    "Games/renamed by me": (["Cuphead.exe", "UnityPlayer.dll", "UnityCrashHandler64.exe"], "Cuphead.exe", "Cuphead", True),
    "Games/My First Game": (["MyFirstGame.exe", "UnityPlayer.dll"], "MyFirstGame.exe", "My First Game", False),
}


def put(path, data=b"MZ" + b"\0" * 100):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


class Base(unittest.TestCase):
    def setUp(self):
        self.home = Path(os.path.realpath(tempfile.mkdtemp(prefix="zrn-find-")))
        self.addCleanup(shutil.rmtree, self.home, True)
        self.media = self.home / "media"
        self.drive = self.media / "STICK"
        self.drive.mkdir(parents=True)
        (self.home / "bin").mkdir()
        os.symlink(ROOT / "install/zrn-proton", self.home / "bin/zrn-proton")
        self.env = {"HOME": str(self.home / "me"), "PATH": f"{self.home}/bin:/usr/bin:/bin:/usr/local/bin",
                    "ZRN_MEDIA_DIR": str(self.media), "ZRN_GAME_INDEX": str(ROOT / "games/pc-games.tsv.gz"),
                    "XDG_RUNTIME_DIR": str(self.home)}
        (self.home / "me").mkdir()

    def tool(self, name, *a, stdin=None, code=0):
        r = subprocess.run([sys.executable, "-I", str(ROOT / "games" / name), *map(os.fspath, a)], env=self.env, input=stdin,
                           capture_output=True, timeout=60)
        self.assertEqual(r.returncode, code, r.stdout[-600:] + r.stderr[-900:])
        out = []
        for line in r.stdout.splitlines():
            try:
                out.append(json.loads(line))
            except ValueError:
                pass
        return out

    def scan(self, top=None):
        out = self.tool("zrn-games", "scan", top or self.drive)
        self.assertEqual(out[-1]["event"], "done")
        return {str(Path(g["path"]).relative_to(self.media)): g for g in out if g["event"] == "game"}, out[-1]


class Find(Base):
    def test_windows_games_among_tools(self):
        rnd = random.Random(1)
        for i, t in enumerate(TOOLS + OTHERS):
            for d in (f"Program Files/{t}", f"Tools/{rnd.choice('abcdef')}/{i}", "Downloads"):
                put(self.drive / d / f"{t}.exe")
        for d, (files, *_) in PC.items():
            for f in files:
                put(self.drive / d / f)
        for junk in ("Windows/System32/game.exe", "$RECYCLE.BIN/S-1/Celeste.exe", "ProgramData/x/Hades.exe"):
            put(self.drive / junk)
        t = time.monotonic()
        found, done = self.scan()
        took = time.monotonic() - t
        for d, (_, program, name, sure) in PC.items():
            g = found.pop(f"STICK/{d}/{program}", None)
            self.assertIsNotNone(g, (d, list(found)))
            self.assertEqual((g["name"], g["system"], g["sure"], g["new"], g["added"]), (name, "windows", sure, True, False))
        print(f"\n  {done['left_out']} programs left out in {took:.1f} s; wrongly listed:",
              [(k, v["name"], v["sure"]) for k, v in found.items()], file=sys.stderr)
        self.assertEqual([k for k, v in found.items() if v["sure"]], [], "ticked, but not a game")
        self.assertLessEqual(len(found), (len(TOOLS) + len(OTHERS)) * 3 // 25)

    def test_discs(self):
        d = self.drive
        put(d / "linux.iso", T.iso({"ARCH/X86_64/AIROOTFS.SFS": b"x", "BOOT/GRUB/GRUB.CFG": b"y"}))
        put(d / "windows11.iso", T.iso({"SETUP.EXE": b"MZ", "SOURCES/INSTALL.WIM": b"x"}))
        put(d / "firmware.bin", os.urandom(4096))
        put(d / "backup.img", os.urandom(1 << 20))
        put(d / "roms/gt4.iso", T.iso({"SYSTEM.CNF": b"BOOT2 = cdrom0:\\SCES_517.19;1\r\n"}))
        put(d / "roms/ps1.bin", T.iso({"SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_005.94;1\r\n"}, raw=True))
        put(d / "roms/ps1.cue", b'FILE "ps1.bin" BINARY\n  TRACK 01 MODE2/2352\n')
        put(d / "roms/nfs.iso", T.nintendo(b"GOWE69", b"NFS MW", False) + b"\0" * 4096)
        ps3 = d / "PS3 stuff/BLES01234/PS3_GAME"
        put(ps3 / "PARAM.SFO", T.sfo(TITLE="Some Game", TITLE_ID="BLES01234", CATEGORY="DG"))
        put(ps3 / "USRDIR/EBOOT.BIN")
        found, done = self.scan()
        self.assertEqual({k: v["system"] for k, v in found.items()},
                         {"STICK/roms/gt4.iso": "ps2", "STICK/roms/ps1.cue": "ps1", "STICK/roms/nfs.iso": "gc",
                          "STICK/PS3 stuff/BLES01234": "ps3"})
        self.assertTrue(all(v["sure"] for v in found.values()))
        self.assertEqual(done["left_out"], 4)

    def test_choose_and_unplug(self):
        for d in ("Games/Celeste", "Games/Hades"):
            put(self.drive / d / ("Celeste.exe" if "Cel" in d else "x86/Hades.exe"))
        put(self.drive / "gt4.iso", T.iso({"SYSTEM.CNF": b"BOOT2 = cdrom0:\\SCES_517.19;1\r\n"}))
        found, _ = self.scan()
        self.assertEqual(len(found), 3)
        lines = "".join(json.dumps({"path": g["path"], "name": g["name"], "add": "Hades" not in k}) + "\n"
                        for k, g in found.items()).encode()
        self.assertEqual(self.tool("zrn-games", "choose", stdin=lines), [{"ok": True, "added": 2, "removed": 0}])
        found, _ = self.scan()
        self.assertEqual([g["new"] for g in found.values()], [False] * 3)
        self.assertEqual(sorted(k for k, g in found.items() if g["added"]),
                         ["STICK/Games/Celeste/Celeste.exe", "STICK/gt4.iso"])
        # The test folder is no mount point, so its drive counts as not connected.
        games = self.tool("zrn-games", "list")
        self.assertEqual({g["name"] for g in games if g["drive"] == "STICK"} >= {"Celeste"}, True)
        shutil.move(self.drive, self.home / "away")
        games = {g["path"].rpartition("/")[2]: g for g in self.tool("zrn-games", "list")}
        self.assertEqual(set(games), {"Celeste.exe", "gt4.iso"})
        for g in games.values():
            self.assertEqual((g["ready"], g["why"]), (False, "Connect the drive STICK."))
        out = self.tool("zrn-games", "run", games["gt4.iso"]["id"], code=1)
        shutil.move(self.home / "away", self.drive)
        lines = json.dumps({"path": str(self.drive / "gt4.iso"), "name": "x", "add": False}).encode()
        self.assertEqual(self.tool("zrn-games", "choose", stdin=lines), [{"ok": True, "added": 0, "removed": 1}])
        self.assertEqual({g["name"] for g in self.tool("zrn-games", "list")}, {"Celeste"})
        for bad in (b"nonsense\n", b'{"path": 1, "add": true}\n', b'{"path": "../x", "add": true}\n'):
            self.tool("zrn-games", "choose", stdin=bad, code=1)

    def mounted(self, *drives):
        """What lsblk says: (folder, id, label)"""
        rows = [{"mountpoints": [None], "vendor": "ACME ", "model": "Disk", "children": [
            {"mountpoints": [str(self.media / f)], "partuuid": u, "uuid": "x", "label": label}]} for f, u, label in drives]
        (self.home / "lsblk.json").write_text(json.dumps({"blockdevices": rows}))
        stub = self.home / "bin/lsblk"
        stub.write_text(f"#!/bin/sh\ncat '{self.home}/lsblk.json'\n")
        stub.chmod(0o755)

    def test_drive_is_known_by_its_id(self):
        def games():
            return {g["name"]: g for g in self.tool("zrn-games", "list")}

        def add(sure=True):
            lines = "".join(json.dumps({"path": g["path"], "name": g["name"], "add": True}) + "\n"
                            for g in self.scan()[0].values()).encode()
            return self.tool("zrn-games", "choose", stdin=lines)[0]["added"]

        def programs(gid):
            return {p["name"]: p for p in self.tool("zrn-games", "programs", gid)}

        put(self.drive / "Celeste/Celeste.exe")
        put(self.drive / "Celeste/Other.exe")
        put(self.drive / "Celeste/steam_api.dll")
        put(self.drive / "gt4.iso", T.iso({"SYSTEM.CNF": b"BOOT2 = cdrom0:\\SCES_517.19;1\r\n"}))
        self.mounted(("STICK", "id-1", "STICK"))
        self.assertEqual(add(), 2)
        first = games()
        self.assertEqual({(g["ready"] or not g["away"], g["drive"], g["drive_id"]) for g in first.values()},
                         {(True, "STICK", "id-1")})
        ids = {n: g["id"] for n, g in first.items()}
        win = ids["Celeste"]
        other = str(self.drive / "Celeste/Other.exe")
        self.tool("zrn-games", "program", win, other)
        # Renamed: the same games, settings and ids at the new place
        shutil.move(self.drive, self.media / "GAMES")
        self.mounted(("GAMES", "id-1", "GAMES"))
        now = games()
        self.assertEqual({n: g["id"] for n, g in now.items()}, ids)
        self.assertEqual({(g["away"], g["drive"]) for g in now.values()}, {(False, "GAMES")})
        self.assertEqual(now["Celeste"]["path"], str(self.media / "GAMES/Celeste/Celeste.exe"))
        self.assertEqual({n for n, p in programs(win).items() if p["chosen"]}, {"Other.exe"})
        self.assertEqual({p["path"].split("/")[-3] for p in programs(win).values()}, {"GAMES"})
        self.drive = self.media / "GAMES"
        self.assertEqual({(g["added"], g["new"]) for g in self.scan()[0].values()}, {(True, False)})
        # Another drive that has the old name now, with a game at the same place
        put(self.media / "STICK/Celeste/Celeste.exe")
        put(self.media / "STICK/Celeste/steam_api.dll")
        self.drive = self.media / "STICK"
        self.mounted(("STICK", "id-2", "STICK"))
        self.assertEqual({(g["away"], g["why"]) for g in games().values()}, {(True, "Connect the drive GAMES.")})
        self.assertEqual({(g["added"], g["new"]) for g in self.scan()[0].values()}, {(False, True)})
        self.assertEqual(add(), 1)
        rows = [g for g in self.tool("zrn-games", "list") if g["name"] == "Celeste"]
        self.assertEqual({(g["id"] == win, g["away"], g["drive_id"]) for g in rows}, {(True, True, "id-1"), (False, False, "id-2")})
        self.assertEqual(rows[0]["id"] != rows[1]["id"], True)
        # Both at once
        self.mounted(("STICK", "id-2", "STICK"), ("GAMES", "id-1", "GAMES"))
        self.assertEqual({g["away"] for g in self.tool("zrn-games", "list")}, {False})
        # No name: the maker's instead of a long number
        shutil.move(self.media / "GAMES", self.media / "3f0424af-7c40")
        self.mounted(("3f0424af-7c40", "id-1", None))
        self.assertEqual({g["drive"] for g in games().values() if g["drive_id"] == "id-1"}, {"ACME Disk"})

    def test_older_list_learns_the_id(self):
        put(self.drive / "Celeste/Celeste.exe")
        self.tool("zrn-games", "add", self.drive / "Celeste/Celeste.exe", "Celeste")
        self.assertEqual([g["drive_id"] for g in self.tool("zrn-games", "list")], [None])
        old = self.tool("zrn-games", "list")[0]["id"]
        self.mounted(("STICK", "id-1", "STICK"))
        self.tool("zrn-games", "list")
        shutil.move(self.drive, self.media / "NEW")
        self.mounted(("NEW", "id-1", "NEW"))
        g = self.tool("zrn-games", "list")[0]
        self.assertEqual((g["id"], g["drive"], g["away"]), (old, "NEW", False))

    def test_hostile(self):
        d = self.drive
        put(d / "Hades/$(touch pwned);x/Hades.exe")
        put(d / "Portal 2/portal2.exe\n{\"event\":\"done\"}.exe")
        os.symlink("/", d / "root")
        os.symlink("..", d / "up")
        try:
            put(Path(os.fsdecode(bytes(d) + b"/Celeste/\xff/Celeste.exe")))
        except OSError:
            pass  # macOS
        deep = d
        for _ in range(40):
            deep = deep / "d"
        put(deep / "Celeste.exe")
        self.scan()
        self.assertFalse((self.home / "pwned").exists())
        self.tool("zrn-games", "scan", self.home / "nothing", code=1)

    def test_no_index(self):
        self.env["ZRN_GAME_INDEX"] = "/nonexistent"
        put(self.drive / "Some Game/SomeGame.exe")
        put(self.drive / "Some Game/UnityPlayer.dll")
        found, _ = self.scan()
        self.assertEqual([g["sure"] for g in found.values()], [False])


class Files(Base):
    def f(self, *a, code=0):
        return self.tool("zrn-files", *a, code=code)[-1]

    def setUp(self):
        super().setUp()
        self.me = self.home / "me"
        put(self.me / "a.txt", b"one")
        put(self.me / "dir/sub/b.bin", os.urandom(5 << 20))
        os.symlink("sub/b.bin", self.me / "dir/link")

    def test_copy_move(self):
        self.assertTrue(self.f("copy", self.drive, self.me / "a.txt", self.me / "dir")["ok"])
        self.assertEqual((self.drive / "dir/sub/b.bin").read_bytes(), (self.me / "dir/sub/b.bin").read_bytes())
        self.assertEqual(os.readlink(self.drive / "dir/link"), "sub/b.bin")
        self.f("copy", self.drive, self.me / "a.txt")
        self.f("copy", self.drive, self.drive / "a (2).txt")
        self.assertEqual((self.drive / "a (3).txt").read_bytes(), b"one")
        self.f("move", self.drive / "dir", self.me / "a.txt")
        self.assertFalse((self.me / "a.txt").exists())
        self.assertEqual((self.drive / "dir/a.txt").read_bytes(), b"one")
        self.f("move", self.drive / "dir", self.drive / "dir/a.txt")  # already there
        self.assertTrue((self.drive / "dir/a.txt").exists())

    def test_refusals(self):
        outside = self.home / "outside"
        put(outside / "x")
        os.symlink(outside, self.me / "door")
        for a in (("delete", self.me), ("delete", self.drive), ("delete", self.media), ("delete", "/etc/hosts"),
                  ("delete", outside / "x"), ("delete", self.me / "door/x"), ("copy", outside, self.me / "a.txt"),
                  ("copy", self.me / "door", self.me / "a.txt"), ("copy", self.me / "dir/sub", self.me / "dir"),
                  ("move", self.me / "dir", self.me / "dir"), ("rename", self.me / "a.txt", "../b"),
                  ("rename", self.me / "a.txt", "dir"), ("mkdir", self.me, ".."), ("delete", self.me / "a.txt/.."),
                  ("delete", self.me / "nothing")):
            r = self.f(*a, code=1)
            self.assertFalse(r["ok"], a)
            self.assertTrue(r["why"].endswith("."), r)
        self.f("delete", self.me / "door")  # the link, not what it leads to
        self.assertTrue((outside / "x").exists())
        self.assertTrue((self.me / "dir/sub/b.bin").exists() and (self.me / "a.txt").exists())

    def test_delete_rename_mkdir(self):
        os.symlink("/etc", self.me / "dir/etc")
        self.f("delete", self.me / "dir")
        self.assertFalse((self.me / "dir").exists())
        self.assertTrue(Path("/etc/hosts").exists())
        self.assertTrue(self.f("rename", self.me / "a.txt", "ä b.txt")["path"].endswith("ä b.txt"))
        self.f("mkdir", self.me, "New Folder")
        self.assertTrue(self.f("mkdir", self.me, "New Folder")["path"].endswith("New Folder (2)"))

    def test_cancel(self):
        big = self.me / "big"
        with open(big, "wb") as f:
            for _ in range(60):
                f.write(os.urandom(1 << 20) * 10)
        p = subprocess.Popen([sys.executable, "-I", str(ROOT / "games/zrn-files"), "copy", str(self.drive), str(big)],
                             env=self.env, stdout=subprocess.PIPE)
        first = json.loads(p.stdout.readline())
        p.send_signal(signal.SIGTERM)
        last = json.loads(p.stdout.read().splitlines()[-1])
        self.assertEqual((first["event"], first["total"], last["ok"]), ("progress", 600 << 20, False))
        self.assertEqual(p.wait(), 1)
        self.assertEqual(list(self.drive.iterdir()), [])
        self.assertTrue(big.exists())


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], *args])
