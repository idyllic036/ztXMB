#!/usr/bin/env python3
"""Drives, the search for games and the file manager, offscreen, with the
stand-ins in test/stub.

  test_files.py SHELL_BINARY ASSETS WORK_DIR [PART...]

Everything happens in WORK_DIR. Each part takes a few seconds to a minute."""
import json, os, shutil, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
shell, assets, work = (os.path.abspath(a) for a in sys.argv[1:4])
want = sys.argv[4:]
fails = 0


def check(ok, what, seen=""):
    global fails
    fails += not ok
    print(("  ok   " if ok else "  FAIL ") + what + (f"\n         {seen}" if not ok else ""), flush=True)


class Box:
    """A home folder, a drive and what the stand-ins say."""

    def __init__(self, name):
        self.dir = f"{work}/{name}"
        shutil.rmtree(self.dir, ignore_errors=True)
        self.home, self.usb = self.dir + "/stub/home", self.dir + "/stub/media/STICK"
        for d in ("config/zrn-xmb", "run", "out", "stub/home/Docs", "stub/home/Empty", "stub/media/STICK/Photos"):
            os.makedirs(f"{self.dir}/{d}", mode=0o700)
        self.write("home/b.txt", "text")
        self.write("home/game.iso", "g" * 5000)
        self.write("media/STICK/Photos/p.jpg", "p")
        self.stub = self.dir + "/stub"

    def write(self, name, text):
        with open(f"{self.dir}/stub/{name}", "wb") as f:
            f.write(text.encode() if isinstance(text, str) else text)

    def drive(self, **k):
        d = dict(id="u1", name="STICK", path=self.usb, fs="exfat", size=64e9, free=12e9, readonly=False, why=None)
        return dict(d, **k)

    def drives(self, *d):
        self.write("drives.new", json.dumps(d))
        os.rename(self.stub + "/drives.new", self.stub + "/drives.json")

    def games(self, *rows):
        out = [dict(dict(event="game", path=f"{self.usb}/g{i}", name=f"Game {i}", system="ps2", size=1, sure=True,
                         why=None, added=False, new=True), **r) for i, r in enumerate(rows)]
        self.write("scan", "".join(json.dumps(r) + "\n" for r in out + [dict(event="done", games=len(out),
                                                                             left_out=0)]))

    def calls(self):
        try:
            return open(self.stub + "/calls", "rb").read().decode(errors="surrogateescape")
        except OSError:
            return ""

    def run(self, script, then=(), args=()):
        """The lines of "state"; after line N, then[N] is called while the script goes on."""
        env = dict(os.environ, PATH=here + "/stub:" + os.environ["PATH"], HOME=self.home, ZRN_STUB=self.stub,
                   XDG_CONFIG_HOME=self.dir + "/config", XDG_RUNTIME_DIR=self.dir + "/run",
                   XDG_CACHE_HOME=work + "/cache", ZRN_STUB_STATE="/dev/null")
        for k in ("XDG_PICTURES_DIR", "XDG_MUSIC_DIR", "XDG_VIDEOS_DIR", "DBUS_SESSION_BUS_ADDRESS"):
            env.pop(k, None)
        self.err = open(self.dir + "/log", "a+")
        p = subprocess.Popen([shell, "--run-tools", "--render-frames", "0", "--out", self.dir + "/out", "--size",
                              "640x360", "--assets", assets, "--time", "2026-12-23 20:00", "--script", script, *args],
                             env=env, stdout=subprocess.PIPE, stderr=self.err, text=True, errors="surrogateescape")
        lines = []
        for line in p.stdout:
            if line.startswith("state"):
                lines.append(line.rstrip("\n"))
                if len(lines) <= len(then) and then[len(lines) - 1]:
                    then[len(lines) - 1]()
        code = p.wait()
        log = open(self.dir + "/log", errors="replace").read()
        bad = [l for l in log.splitlines() if "runtime error" in l or "Sanitizer" in l or "CRITICAL" in l]
        check(code == 0 and not bad, f"the shell ends well ({os.path.basename(self.dir)})", f"code {code} {bad[:3]}")
        return lines + [""] * 20


UP = "up,up,up,up,up,up,up,up,"
START = "sleep:700,wait1500,"
FILES = START + UP + "down,enter,wait500,"                      # File Manager
HOME = FILES + "enter,wait600,"                                 # Docs, Empty, b.txt, game.iso


def pick(n):
    return "menu,wait300," + "down," * n + "wait100,"


COPY, MOVE, RENAME, DELETE, COPIES, DELETES, FOLDER, SORT, INFO = range(9)


def drives():
    b = Box("drives")
    b.drives(b.drive(), b.drive(id="u2", name="100% %s <b>%1", path=None, why="It cannot be read."))
    s = b.run(START + UP + "down,down,wait300,state,down,wait300,state,enter,wait500,state,back,wait300,up,"
              + pick(2) + "enter,wait500,state,back,wait300," + pick(1) + "enter,sleep:600,wait300,state,"
              "left,wait500," + UP + "state")
    check("item=USB Device (STICK)" in s[0], "a drive is in the Game column", s[0])
    check("item=USB Device (100% %s <b>%1) (It cannot be read.)" in s[1],
          "one that is not mounted says why, and its name is only text", s[1])
    check("dialog=The drive cannot be read. Check it" in s[2], "cross tries to mount it and shows the reason", s[2])
    check("dialog=USB Device (STICK)" in s[3], "Information", s[3])
    check("message=The USB device can now be removed." in s[4] and "zrn-drives eject u1" in b.calls(),
          "Remove Device", s[4])
    check("(100% %s <b>%1)" in s[5] and "cat:video" in s[5], "drives are in the Video column too", s[5])
    check("watch ends with its stdin" in b.calls(), "the watcher ends with the shell")

    b = Box("busy")
    b.drives(b.drive())
    b.write("busy", "")
    s = b.run(START + UP + "down,down," + pick(1) + "enter,sleep:600,wait300,state")
    check("dialog=The drive is in use." in s[0], "a drive in use says so", s[0])

    b = Box("die")
    b.drives(b.drive())
    s = b.run(START + UP + "down,down,state,sleep:600,state,sleep:1500,state", [lambda: b.write("die", ""),
                                                                              lambda: b.drives()])
    check("STICK" in s[0] and "STICK" in s[1], "the list stays when the watcher dies", s[1])
    check("STICK" not in s[2] and b.calls().count("zrn-drives watch") == 2, "and it is started again", s[2])


def gone():
    b = Box("gone")
    b.drives(b.drive())
    s = b.run(START + UP + "down,down,enter,wait600,down,state,sleep:500,wait500,state,back,wait400,state,sleep:500,"
              "wait300,state", [b.drives, None, lambda: b.drives(b.drive())])
    check("/STICK item=" in s[0], "browsing the drive", s[0])
    check("column=cat:game" in s[1] and "dialog=There is no USB" in s[1], "it goes away: back in the column", s[1])
    check("STICK" not in s[2], "no item is left", s[2])
    b = Box("gone2")
    b.drives(b.drive())
    s = b.run(FILES + "down,enter,wait600,enter,wait600,state," + pick(FOLDER) + "enter,wait500,state,sleep:500,"
              "wait500,state", [None, b.drives])
    check("Photos item=p.jpg" in s[0] and "text=New Folder 1" in s[1], "entering a name on the drive", s[1])
    check("column=files:root" in s[2], "it goes away: back to the first column of the file manager", s[2])
    b = Box("gone3")
    b.drives(b.drive())
    b.write("scan-slow", "9")
    s = b.run(START + UP + "down,down,menu,wait300,enter,sleep:500,state,sleep:600,wait300,state", [b.drives])
    check("progress=" in s[0] and "progress=" not in s[1] and "scan ended early" in b.calls(),
          "it goes away during a search: the search ends", s[1])


def scan():
    b = Box("scan")
    b.drives(b.drive())
    b.games(dict(name="Zed"), dict(name="Unsure \"q\" \\ é", sure=False, why="It has the name of a game."),
            dict(name="Declined", new=False), dict(name="Old", new=False, added=True))
    s = b.run("nosync,sleep:700,state,wait6000,sleep:600,state,down,wait100,state,enter,wait300,state,right,enter,"
              "sleep:500,wait300,state", args=("--boot",))
    check("list=" not in s[0], "nothing opens before the menu is there", s[0])
    check("message=2 new games were found on USB Device (STICK)." in s[1], "message about new games", s[1])
    check("list=Select the games to add." in s[1] and "marked=2/4" in s[1], "the list opens: 2 of 4 ticked", s[1])
    check("row=Zed" in s[2] and "marked=1/4" in s[3], "cross removes the tick", s[3])
    chosen = [json.loads(l) for l in open(b.stub + "/chosen")] if os.path.exists(b.stub + "/chosen") else []
    check([(c["name"], c["add"]) for c in chosen] == [("Unsure \"q\" \\ é", False), ("Zed", False),
                                                      ("Declined", False), ("Old", True)],
          "OK sends every row", str(chosen))
    check("list=" not in s[4] and "dialog=" not in s[4], "and closes", s[4])

    b = Box("cancel")
    b.drives(b.drive())
    b.games(dict())
    s = b.run("sleep:700,wait1500,sleep:300,enter,wait200,back,wait500,state")
    check("list=" not in s[0] and not os.path.exists(b.stub + "/chosen"), "circle: nothing is changed", s[0])

    for name, words in (("app", "app:Game,wait500,"), ("panel", "down,menu,wait300,"), ("folder", "enter,wait500,")):
        b = Box("not-" + name)
        other = b.drive(id="u0", name="OTHER", path=None)
        b.drives(other)
        s = b.run("sleep:300,wait1500," + UP + "down," + words + "state,sleep:900,wait200,state",
                  [lambda: (b.games(dict()), b.drives(other, b.drive()))])
        check("message=A new game" in s[1] and "list=" not in s[1], f"only a message when there is a(n) {name}", s[1])

    b = Box("nonew")
    b.drives(b.drive())
    b.games(dict(new=False))
    s = b.run(START + "state")
    check("list=" not in s[0] and "message=" not in s[0], "nothing new: nothing is said", s[0])


def ask():
    b = Box("ask")
    b.drives(b.drive())
    b.write("scan-slow", "1")
    b.games(*[dict(name=f"Game {i:03}", new=False, added=i % 2 == 0) for i in range(600)])
    s = b.run("sleep:300,wait1500," + UP + "down,down,menu,wait300,state,enter,sleep:500,state,sleep:1200,wait300,"
              "state,right,up,up,enter,wait100,state,down,enter,wait100,state,left," + "pagedown," * 60 + "wait500,state,"
              "shot:many")
    check("panel=Search for Games" in s[0], "Triangle: Search for Games", s[0])
    check("folders searched" in s[1] and "progress=" in s[1], "progress", s[1])
    check("marked=300/600" in s[2], "600 rows", s[2])
    check("marked=600/600" in s[3] and "marked=0/600" in s[4], "Select All, Clear All", s[4])
    check("row=Game 599" in s[5], "the end of the list can be reached", s[5])
    b = Box("ask-cancel")
    b.drives(b.drive())
    b.write("scan-slow", "9")
    s = b.run("sleep:300,wait1500," + UP + "down,down,menu,wait300,enter,sleep:400,back,sleep:300,wait300,state")
    check("progress=" not in s[0] and "scan ended early" in b.calls(), "circle ends the search", s[0])


def files():
    b = Box("files")
    b.drives(b.drive())
    b.write("home/bad\udcff.txt".encode("utf-8", "surrogateescape").decode("latin1"), "x")
    os.rename(b.home.encode() + "/bad\u00ff.txt".encode(), b.home.encode() + b"/bad\xff $(touch x);'.txt")
    b.write("home/.secret", "x")
    s = b.run(FILES + "state,enter,wait600,state,down,down,state,down,state,down,state,enter,wait400,state")
    check("item=Home Folder" in s[0], "File Manager: home folder and drives", s[0])
    check("item=Docs" in s[1] and "item=b.txt" in s[2] and "item=bad" in s[3], "folders first, then files", s[3])
    check("item=game.iso" in s[4] and "5.0\u00a0kB" in s[4], "size of a file", s[4])
    check("dialog=Do you want to add this title" in s[5], "cross on what looks like a game", s[5])

    s = b.run(HOME + "down,down,down," + pick(RENAME) + "state,enter,wait400,state," + "square," * 30 +
              "type:new%s <b>.txt,wait100,state,start,sleep:400,wait400,state")
    check("panel=Rename" in s[0] and "text=bad" in s[1], "Rename a name that is not valid text", s[1])
    check("item=new%s <b>.txt" in s[3] and os.path.exists(b.home + "/new%s <b>.txt"), "it has the new name, and the "
          "cursor is on it", s[3])
    check(not os.path.exists(b.home + "/x") and not os.path.exists("x"), "nothing went through a shell")

    s = b.run(HOME + "down,down," + pick(RENAME) + "enter,wait400,square,square,square,square,square,square,"
              "type:Docs,start,sleep:400,wait400,state")
    check("dialog=This name exists already." in s[0], "a name that exists is refused with the reason", s[0])

    s = b.run(HOME + "down,enter,wait500,state," + pick(0) + "state,enter,wait400,start,sleep:400,wait400,state")
    check("There are no titles" in s[0] and "panel=Create New Folder of Create New Folder" in s[1],
          "an empty folder offers Create New Folder", s[1])
    check("item=New Folder 1" in s[2] and os.path.isdir(b.home + "/Empty/New Folder 1"), "Create New Folder", s[2])

    s = b.run(HOME + pick(INFO) + "state,enter,wait400,state")
    check("panel=Information" in s[0] and "dialog=Docs" in s[1], "Information", s[1])


def copy():
    b = Box("copy")
    b.drives(b.drive())
    b.write("slow", "1.2")
    s = b.run(HOME + "down,down," + pick(COPY) + "enter,wait500,state,down,enter,wait600,state,enter,sleep:500,state,"
              "sleep:1500,wait300,state,enter,wait500,state")
    check("column=files:dest" in s[0] and "item=Copy Here" in s[1], "a destination is chosen", s[1])
    check("progress=0." in s[2] and " b.txt" in s[2], "progress", s[2])
    check("dialog=Copy completed." in s[3] and os.path.exists(b.usb + "/b.txt"), "copied", s[3])
    check("stub/home item=b.txt" in s[4], "back at the file", s[4])

    s = b.run(HOME + "down,down," + pick(COPY) + "enter,wait500,enter,wait600,down,enter,wait500,enter,sleep:400,"
              "back,wait300,state,left,enter,sleep:400,wait500,state")
    check("dialog=Do you want to cancel" in s[0], "circle asks whether to cancel", s[0])
    check("dialog=" not in s[1] and "progress=" not in s[1] and "zrn-files cancelled" in b.calls()
          and not os.path.exists(b.home + "/Docs/b.txt"), "cancelled", s[1])

    b.write("slow", "0")
    b.write("full", "")
    s = b.run(HOME + "down,down," + pick(COPY) + "enter,wait500,down,enter,wait600,enter,sleep:400,wait300,state")
    check("There is not enough free space." in s[0], "a failure shows the reason", s[0])
    os.unlink(b.stub + "/full")

    s = b.run(HOME + "down,down," + pick(MOVE) + "enter,wait500,enter,wait600,state,enter,wait500,state,enter,"
              "sleep:400,wait300,enter,wait500,state")
    check("Here" not in s[0], "moving to the same folder is not offered", s[0])
    check("item=Move Here" in s[1] and "stub/home item=" in s[2] and "b.txt" not in s[2]
          and os.path.exists(b.home + "/Docs/b.txt"), "moved, and gone from its folder", s[2])

    b = Box("readonly")
    b.drives(b.drive(readonly=True, why="It is write-protected."))
    s = b.run(FILES + "down,enter,wait600,menu,wait300,state,back,back,wait400,up,enter,wait600," + pick(COPY)
              + "enter,wait500,down,state")
    check("of Copy|Copy Multiple|Sort By|Information" in s[0], "a read-only drive offers only Copy", s[0])
    check("item=Home Folder" in s[1], "and is no destination", s[1])


def multi():
    b = Box("multi")
    s = b.run(HOME + "down,down," + pick(COPIES) + "enter,wait500,state,right,down,down,enter,wait200,state,left,"
              "enter,down,enter,wait200,state,right,down,down,enter,wait500,state,enter,wait600,down,enter,wait500,"
              "enter,sleep:500,wait300,state")
    check("row=b.txt marked=0/4" in s[0], "Copy Multiple: the cursor is on the file", s[0])
    check("list=" in s[1], "OK needs at least one", s[1])
    check("marked=2/4" in s[2] and "column=files:dest" in s[3], "two are ticked", s[3])
    check(sorted(os.listdir(b.home + "/Docs")) == ["b.txt", "game.iso"], "both are copied", s[4])
    s = b.run(HOME + "down,down," + pick(DELETE) + "enter,wait400,state,enter,sleep:300,wait300,state")
    check("cannot be restored" in s[0] and os.path.exists(b.home + "/b.txt"), "Delete asks; the cursor is on No", s[0])
    s = b.run(HOME + "down,down," + pick(DELETES) + "enter,wait400,enter,down,enter,right,down,down,enter,wait400,"
              "state,left,enter,sleep:400,wait300,state,enter,wait500,state")
    check("2 files" in s[0] or "selected" in s[0].lower(), "Delete Multiple asks", s[0])
    check("dialog=Delete completed." in s[1] and sorted(os.listdir(b.home)) == ["Docs", "Empty"], "deleted", s[1])
    check("item=Empty" in s[2], "the cursor is on what is left", s[2])


def boot():
    b = Box("boot")
    s = b.run("nosync,wait300,shot:a", args=("--boot",))
    with open(b.dir + "/config/zrn-xmb/shell.conf", "w") as f:
        f.write("[shell]\nboot_delay=2\n")
    b.run("nosync,wait1900,shot:b,wait1000,shot:c", args=("--boot",))
    from hashlib import md5
    size = {n: os.path.getsize(f"{b.dir}/out/{n}.png") for n in "abc"}
    check(size["b"] < size["a"] and size["b"] < size["c"], "boot_delay=2: black for 2 s, then it begins", str(size))
    check("began after 2.0" in open(b.dir + "/log").read(), "and the log says so")
    s = b.run("sleep:300,wait1500,left,left,left,left,left,wait300," + UP + "state")
    check("cat:" in s[0], "without start-up nothing waits", s[0])


for f in (drives, gone, scan, ask, files, copy, multi, boot):
    if not want or f.__name__ in want:
        print(f.__name__, flush=True)
        f()
print(f"{fails} failed")
sys.exit(fails != 0)
