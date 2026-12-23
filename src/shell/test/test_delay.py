#!/usr/bin/env python3
"""The wait before the start-up sequence, inside zrn-xmb-comp, headless.

  test_delay.py COMP_BUILD_DIR SHELL_BINARY ASSETS WORK_DIR"""
import os, re, shutil, signal, subprocess, sys, time

build, shell, assets, work = (os.path.abspath(a) for a in sys.argv[1:5])
fails = 0


def run(name, steps, want, conf=None):
    """steps: seconds to wait, or a line for the compositor. want: least and most seconds of black."""
    global fails
    w = f"{work}/{name}"
    shutil.rmtree(w, ignore_errors=True)
    os.makedirs(w + "/run", mode=0o700)
    os.makedirs(w + "/config/zrn-xmb")
    os.mkfifo(w + "/fifo")
    if conf is not None:
        with open(w + "/config/zrn-xmb/shell.conf", "w") as f:
            f.write(f"[shell]\nboot_delay={conf}\n")
    env = {k: v for k, v in os.environ.items() if k not in
           ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "WAYLAND_SOCKET")}
    env.update(XDG_RUNTIME_DIR=w + "/run", WLR_BACKENDS="headless", WLR_LIBINPUT_NO_DEVICES="1",
               WLR_HEADLESS_OUTPUTS="0", XDG_CONFIG_HOME=w + "/config", ZRN_XMB_COMP_TEST=w + "/fifo",
               XDG_CACHE_HOME=work + "/cache", ASAN_OPTIONS="detect_leaks=0",
               PATH=os.path.dirname(os.path.abspath(__file__)) + "/stub:" + env["PATH"], ZRN_STUB=w)
    env.setdefault("WLR_RENDERER", "gles2")
    sound = shutil.which("pipewire") and subprocess.Popen(["pipewire"], env=env, stdout=subprocess.DEVNULL,
                                                          stderr=subprocess.DEVNULL)
    time.sleep(0.7)
    log = open(w + "/log", "w")
    comp = subprocess.Popen([build + "/src/comp/zrn-xmb-comp", "-d", "-c", "/dev/null", "-s",
                             f"{shell} --dry-run --boot --assets {assets}"], env=env, stderr=log,
                            stdin=subprocess.DEVNULL)
    text = lambda: open(w + "/log", errors="replace").read()
    awake = None
    try:
        time.sleep(2)
        for s in steps:
            if isinstance(s, str):
                with open(w + "/fifo", "w") as f:
                    f.write(s + "\n")
            else:
                time.sleep(s)
                if sound and awake is None and s > 2.4 and "began" not in text():
                    dump = subprocess.run(["pw-dump"], env=env, capture_output=True, text=True).stdout
                    awake = '"XMB"' in dump
        m = re.search(r"start-up: began after ([\d.]+) s of black", text())
        got = float(m[1]) if m else None
    finally:
        comp.send_signal(signal.SIGTERM)
        comp.wait(10)
        if sound:
            sound.terminate()
            sound.wait(5)
    ok = got is None if want is None else got is not None and want[0] <= got <= want[1]
    bad = [l for l in text().splitlines() if "runtime error" in l or "AddressSanitizer" in l]
    ok = ok and not bad
    fails += not ok
    print(("  ok   " if ok else "  FAIL ") + f"{name}: {got} s, wanted {want} {bad[:2]}", flush=True)
    if awake is not None:
        fails += not awake
        print(("  ok   " if awake else "  FAIL ") + "the sound stream is there during the wait", flush=True)



run("hdmi", ["add HDMI-A-1 1366 768", 8], (3, 3.4))
run("panel", ["add eDP-1 1366 768", 5], None)
run("set", ["add eDP-1 1366 768", 5], (1, 1.4), conf=1)
run("off", ["add HDMI-A-1 1366 768", 5], None, conf=0)
run("again", ["add HDMI-A-1 1366 768", 2.5, "remove HDMI-A-1", 1.5, "add HDMI-A-1 1366 768", 2], None)
run("again2", ["add HDMI-A-1 1366 768", 2.5, "remove HDMI-A-1", 1.5, "add HDMI-A-1 1366 768", 6], (3, 3.4))
print(f"{fails} failed")
sys.exit(fails != 0)
