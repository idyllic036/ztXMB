#!/usr/bin/env python3
"""zrn-xmb-shell inside zrn-xmb-comp, headless.

  run_tests.py COMP_BUILD_DIR SHELL_BINARY ASSETS WORK_DIR

Everything runs in WORK_DIR with its own XDG_RUNTIME_DIR and config; the shell
gets --dry-run, so it cannot change anything on the machine.
"""
import os, signal, shutil, subprocess, sys, threading, time

build, shell, assets, work = (os.path.abspath(a) for a in sys.argv[1:5])
shutil.rmtree(work, ignore_errors=True)
for d in ("run", "bin", "home", "config/zrn-xmb"):
    os.makedirs(f"{work}/{d}", mode=0o700)
fails = 0


def check(ok, what):
    global fails
    fails += not ok
    print(("  ok   " if ok else "  FAIL ") + what, flush=True)


# No sound server in this runtime dir, no session bus, no real tools for games.
for name in ("dbus-update-activation-environment", "zrn-padmap"):
    with open(f"{work}/bin/{name}", "w") as f:
        f.write(f'#!/bin/sh\necho "{name} $@" >> {work}/calls\n')
    os.chmod(f.name, 0o755)
fifo = work + "/fifo"
os.mkfifo(fifo)
env = {k: v for k, v in os.environ.items() if k not in
       ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "WAYLAND_SOCKET")}
env.update(XDG_RUNTIME_DIR=work + "/run", WLR_BACKENDS="headless", WLR_LIBINPUT_NO_DEVICES="1",
           WLR_HEADLESS_OUTPUTS="0", XDG_CONFIG_HOME=work + "/config", ZRN_XMB_COMP_TEST=fifo,
           HOME=work + "/home", ZRN_STUB=work, XDG_CACHE_HOME=work + "/cache",
           PATH=f"{work}/bin:{os.path.dirname(os.path.abspath(__file__))}/stub:" + env["PATH"], ASAN_OPTIONS="detect_leaks=0")
env.setdefault("WLR_RENDERER", "gles2")
sound = None
if shutil.which("pipewire"):      # private, without devices: nothing can be heard
    sound = subprocess.Popen(["pipewire"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.7)
log = open(work + "/comp.log", "w+")
args = f"{shell} --dry-run --no-boot --assets {assets}"
comp = subprocess.Popen([build + "/src/comp/zrn-xmb-comp", "-d", "-c", "/dev/null", "-s", args],
                        env=env, stderr=log, stdin=subprocess.DEVNULL)


def text():
    return open(work + "/comp.log", errors="replace").read()


def until(f, t=10):
    end = time.time() + t
    while time.time() < end:
        if f():
            return True
        time.sleep(0.05)
    return False


def hook(line, wait=0.4):
    with open(fifo, "w") as f:
        f.write(line + "\n")
    time.sleep(wait)


class Client:
    def __init__(self):
        self.p = subprocess.Popen([build + "/src/comp/zrn-xmb-comp-testclient"], env=env, text=True,
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.lines, self.n = [], 0
        threading.Thread(target=lambda: [self.lines.append(l.strip()) for l in self.p.stdout], daemon=True).start()
        self.do()

    def do(self, *cmds, settle=0.1):
        mark = len(self.lines)
        self.n += 1
        self.p.stdin.write("".join(c + "\n" for c in cmds))
        self.p.stdin.flush()
        time.sleep(settle)
        self.p.stdin.write(f"sync {self.n}\n")
        self.p.stdin.flush()
        if not until(lambda: f"synced {self.n}" in self.lines[mark:]):
            check(False, f"client answers after {cmds}")
        return self.lines[mark:]

    def tap(self, *codes, settle=0.1):
        return self.do(*[f"key {c} 1" for c in codes], *[f"key {c} 0" for c in codes], settle=settle)

    def shot(self, name, output):
        path = f"{work}/{name}.ppm"
        if not until(lambda: "shot ok" in self.do(f"shot {path} {output} 0", settle=0.3), 5):
            check(False, f"screenshot {name}")
        data = open(path, "rb").read()
        w, h = map(int, data.split(b"\n", 3)[1].split())
        return w, h, data.split(b"\n", 3)[3]


def share(shot, rgb, slack=6):
    """Part of the picture that has exactly this colour."""
    w, h, px = shot
    pts = range(0, w * h, 997)
    return sum(all(abs(px[i * 3 + k] - rgb[k]) <= slack for k in range(3)) for i in pts) / len(pts)


def differs(a, b):
    return sum(x != y for x, y in zip(a[2][::301], b[2][::301])) > 20


def icons(shot, left=0, top=.21, right=1, bottom=.31):
    """The bright points in the row of categories, above the wave, or elsewhere."""
    w, h, px = shot
    return {(x, y) for y in range(int(h * top), int(h * bottom), 3) for x in range(int(w * left), int(w * right), 3)
            if min(px[(y * w + x) * 3:(y * w + x) * 3 + 3]) > 110}


def shell_pid():
    out = subprocess.run(["pgrep", "-f", "-x", args], capture_output=True, text=True).stdout.split()
    return int(out[0]) if out else 0


def cpu(pid):
    f = open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()
    return int(f[11]) + int(f[12])


SUPER, ENTER, ESC, RIGHT, UP, DOWN = 125, 28, 1, 106, 103, 108
APP = (0x20, 0xC0, 0x40)
try:
    until(lambda: "running on" in text(), 20)
    env["WAYLAND_DISPLAY"] = text().split("running on ")[1].split()[0]
    pid = until(shell_pid) and shell_pid()
    check(bool(pid), "shell starts with no output at all")
    hook("add TV-1 1920 1080", 2.5)
    c = Client()
    c.tap(42, settle=0.3)                    # the test keyboard appears with its first key, which is lost
    home = c.shot("home", "TV-1")
    check(home[:2] == (1920, 1080) and len(set(home[2][::999])) > 20, "home is drawn at 1920x1080")
    if sound:
        dump = subprocess.run(["pw-dump"], env=env, capture_output=True, text=True).stdout
        check('"XMB"' in dump, "sound stream is connected to (a private) PipeWire")
    c.tap(RIGHT, settle=0.8)
    time.sleep(1.5)                          # let everything come to rest
    before = c.shot("home2", "TV-1")
    check(len(icons(home) ^ icons(before)) > 200, "keyboard reaches the menu")

    mark = len(c.lines)
    c.do("win app 20c040 0 0 0", settle=1.5)
    for code in (105, 105, DOWN):            # left: for the app, not for the menu
        c.tap(code, settle=0.3)
    got = sum("key" in l for l in c.lines[mark:])
    c.do("destroy app", settle=1.5)
    moved = len(icons(before) ^ icons(c.shot("home3", "TV-1")))
    check(got and moved < 200, f"keys go to the app and do not move the menu ({got} events, {moved} points differ)")

    c.do("win app 20c040 0 0 0", settle=1.5)
    check(share(c.shot("app", "TV-1"), APP) > 0.98, "app covers the screen, menu hidden")
    a = cpu(pid); time.sleep(3); used = cpu(pid) - a
    check(used <= 1, f"menu uses no CPU behind the app ({used} ticks in 3 s)")

    c.tap(SUPER, settle=1.2)
    over = c.shot("over", "TV-1")
    check(share(over, APP) < 0.05 and share(home, APP) < 0.01, "Super: menu over the app")
    tint = lambda p: sum(p[2][1::3]) / sum(p[2][0::3])   # green to red
    check(tint(over) > 1.5 * tint(home), f"the app shines through ({tint(home):.2f} -> {tint(over):.2f})")
    check("dry-run: zrn-padmap pause" in text(), "zrn-padmap pause is called")
    c.tap(SUPER, settle=1.2)
    check(share(c.shot("back", "TV-1"), APP) > 0.98, "Super again: back to the app")
    check("dry-run: zrn-padmap resume" in text(), "zrn-padmap resume is called")
    c.tap(SUPER, settle=1.0)
    c.tap(ESC, settle=1.2)
    check(share(c.shot("back2", "TV-1"), APP) > 0.98, "circle: back to the app")

    c.tap(SUPER, settle=1.0)
    c.tap(DOWN, settle=0.6)
    c.tap(ENTER, settle=0.8)                 # Quit Game
    c.shot("quit", "TV-1")
    mark = len(c.lines)
    c.tap(105, settle=0.4)                   # left: Yes
    c.tap(ENTER, settle=0.8)
    check(any("close" in l for l in c.lines[mark:]), "Quit Game asks the app to close")
    c.do("destroy app", settle=1.5)
    check(share(c.shot("closed", "TV-1"), APP) < 0.01, "app closed: home again")

    hook("remove TV-1", 1.0)
    check(shell_pid() == pid, "shell survives without an output")
    hook("add TV-2 1366 768", 2.5)
    s = c.shot("tv2", "TV-2")
    check(s[:2] == (1366, 768) and len(set(s[2][::999])) > 20, "home is drawn at 1366x768 on the new output")
    c.do("win app 20c040 0 0 0", settle=1.5)
    c.tap(SUPER, settle=1.0)
    hook("add TV-3 1920 1080", 0.5)
    hook("remove TV-2", 2.0)
    check(share(c.shot("moved", "TV-3"), APP) < 0.05, "open menu moves to the other output")
    c.tap(SUPER, settle=1.2)
    check(share(c.shot("moved2", "TV-3"), APP) > 0.98, "and closes there")
    for i in range(6):                       # like quick VT switches
        hook("remove TV-3", 0.1)
        hook("add TV-3 1920 1080", 0.15)
    time.sleep(1.5)
    check(shell_pid() == pid, "same shell process after six quick output changes")
    check(share(c.shot("again", "TV-3"), APP) > 0.98, "app still in front")
    c.p.kill()
    until(lambda: False, 1.5)
    c = Client()
    s = c.shot("end", "TV-3")
    check(share(s, APP) < 0.01 and len(set(s[2][::999])) > 20, "app died: home again")

    c.tap(DOWN, settle=0.6)
    c.tap(ENTER, settle=1.2)                 # into the first folder
    parent = lambda name: icons(c.shot(name, "TV-3"), .07, .42, .14, .51)
    before = parent("folder")
    c.do("win app 20c040 0 0 0", settle=1.5)
    c.tap(SUPER, settle=1.5)
    after = parent("folder-over")
    same = len(before & after) / max(1, len(before | after))
    check(len(before) > 50 and same > 0.7, f"the open folder stays the parent over an app ({same:.2f} the same)")

    c.do("destroy app", settle=1.5)
    c.tap(ESC, settle=0.6)
    c.tap(*[UP] * 10, DOWN, settle=0.8)
    c.tap(ENTER, settle=0.8)                 # File Manager
    c.tap(ENTER, settle=1.0)                 # the home folder, which is empty
    c.tap(127, settle=0.6)                   # Menu: only Create New Folder
    c.tap(ENTER, settle=0.8)
    c.shot("typing", "TV-3")
    c.tap(*[14] * 14, settle=0.3)            # Backspace
    c.do("key 42 1", "key 30 1", "key 30 0", "key 42 0")
    c.tap(48, 57, 12, 2, settle=0.5)         # b, space, -, 1
    c.shot("typed", "TV-3")
    c.tap(ENTER, settle=0.8)
    said = [l for l in text().splitlines() if "dry-run: zrn-files" in l]
    check(said == [f"dry-run: zrn-files mkdir {work}/home Ab -1"], f"a name typed on the keyboard {said}")
finally:
    comp.send_signal(signal.SIGTERM)
    if sound:
        sound.terminate()
        sound.wait(5)
    try:
        code = comp.wait(10)
    except subprocess.TimeoutExpired:
        comp.kill()
        code = "hang"
    check(code == 0, f"compositor ends (code {code})")
    check(until(lambda: not shell_pid(), 3), "shell ends with it")
    bad = [l for l in text().splitlines() if "runtime error" in l or "AddressSanitizer" in l or "GL error" in l]
    check(not bad, f"no sanitizer reports {bad[:2]}")
print(f"{fails} failed")
sys.exit(fails != 0)
