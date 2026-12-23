import importlib.machinery, importlib.util, json, os, stat, subprocess, sys, tempfile, time
here = os.path.dirname(os.path.abspath(__file__)); exe = os.path.join(here, "zrn-power")
sys.dont_write_bytecode = True
l = importlib.machinery.SourceFileLoader("zp", exe); z = importlib.util.module_from_spec(importlib.util.spec_from_loader("zp", l)); l.exec_module(z)

W = 1.7e9
def play(g, ev, end=0):
    t = 0
    for at, on in ev:
        while t < at: t += 1; g.tick(t, g.online is not False, W + t)
        g.tick(t, on, W + t)
    while t < end: t += 1; g.tick(t, g.online is not False, W + t)
    return g
drop = lambda t: [(t, False), (t + 2, True)]
def eq(name, got, want):
    print("ok  " if got == want else "FAIL", name, got); assert got == want
eq("one drop does nothing", play(z.Guard(), drop(10), 60).level, 0)
eq("two drops step down", play(z.Guard(), drop(10) + drop(40), 60).level, 1)
eq("two far apart do not", play(z.Guard(), drop(10) + drop(400), 420).level, 0)
eq("each further drop, one step", play(z.Guard(), drop(10) + drop(40) + drop(60) + drop(80), 100).level, 3)
eq("flapping never passes the last step", play(z.Guard(), sum((drop(10 * i) for i in range(1, 60)), []), 700).level, z.LAST)
eq("real unplug is ignored", play(z.Guard(), [(10, False), (300, True), (320, False), (900, True)], 950).level, 0)
g = play(z.Guard(), drop(10) + drop(40) + [(100, False), (500, True)], 510)
eq("unplug after a trip keeps the step", (g.level, list(g.failed)), (1, [0]))
eq("learned step holds", play(z.Guard(3, {0: W, 1: W, 2: W}), [], 5000).level, 3)
eq("goes up to the learned step only", play(z.Guard(5, {1: W, 4: W - z.RETRY}), [], 9000).level, 2)
eq("a week later it recovers", play(z.Guard(2, {0: W - z.RETRY, 1: W - z.RETRY}), [], 3000).level, 0)
g = z.Guard(4, {1: W}); g.forget(); eq("forget", (g.level, g.failed), (0, {}))

d = tempfile.mkdtemp(); w = lambda p, v: (os.makedirs(os.path.dirname(f"{d}/{p}"), exist_ok=True), open(f"{d}/{p}", "w").write(v))
for i in range(2):
    for k, v in (("cpuinfo_max_freq", "4550000"), ("cpuinfo_min_freq", "400000"), ("scaling_max_freq", "4550000")): w(f"sys/devices/system/cpu/cpufreq/policy{i}/{k}", v)
w("sys/class/power_supply/ACAD/type", "Mains"); w("sys/class/power_supply/ACAD/online", "1")
w("smi", f'#!/bin/sh\ncase "$1" in --query*) echo 2100;; *) echo "$@" >> {d}/smi.log;; esac\n'); os.chmod(f"{d}/smi", 0o755)
env = dict(os.environ, ZRN_POWER_SOCK=f"/tmp/zp{os.getpid()}.s", ZRN_POWER_STATE=f"{d}/st/state.json", ZRN_POWER_SYS=f"{d}/sys", ZRN_POWER_SMI=f"{d}/smi")
start = lambda: subprocess.Popen([sys.executable, "-I", exe, "daemon"], env=env)
cli = lambda *a: json.loads(subprocess.run([sys.executable, "-I", exe, *a], env=env, capture_output=True, text=True).stdout)
cpu = lambda: int(open(f"{d}/sys/devices/system/cpu/cpufreq/policy1/scaling_max_freq").read())
def ac(v): w("sys/class/power_supply/ACAD/online", v); time.sleep(.6)
p = start(); time.sleep(1.2)
try:
    eq("starts unlimited", (cli("status")["level"], cpu()), (0, 4550000))
    for v in "0101": ac(v)
    s = cli("status"); eq("daemon steps down", (s["level"], s["drops"], cpu(), s["gpu"]["limit"]), (1, 2, 4004000, 1848))
    cli("set", "cpu", "2500"); s = cli("set", "gpu", "900"); eq("manual", (s["mode"], cpu(), s["gpu"]["limit"]), ("manual", 2500000, 900))
    eq("CPU clamped to the minimum it allows", cli("set", "cpu", "100")["cpu"]["limit"], 400)
    cli("mode", "off"); eq("off removes limits", cpu(), 4550000)
    eq("bad input", cli("set", "cpu", "1;id"), {"error": "unknown command"})
    cli("mode", "auto"); p.terminate(); p.wait(5); eq("limits lifted on stop", cpu(), 4550000)
    p = start(); time.sleep(1.2); eq("learned step survives a restart", (cli("status")["level"], cpu()), (1, 4004000))
    print(open(f"{d}/smi.log").read().split("\n"))
finally:
    p.terminate(); p.wait(5)
print("ALL OK")
