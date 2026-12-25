#!/usr/bin/python3
"""test.py ISO OUT install|live: in QEMU (KVM, UEFI) either goes through the setup on
an empty drive and starts that, or tries the live system and starts it once in BIOS mode."""
import base64, json, os, re, socket, subprocess, sys, tarfile, threading, time
iso, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
here = os.path.dirname(os.path.abspath(__file__)); os.makedirs(out, exist_ok=True); os.chdir(out)
with tarfile.open("t.tar", "w") as t:
    t.add(here + "/check.sh", "check.sh")
    for f in ("install-emulators.sh", "emulators.lock"):
        t.add(f"{here}/../../games/{f}", f)
OVMF = "/usr/share/edk2/x64/OVMF_"
subprocess.run(["cp", OVMF + "VARS.4m.fd", "vars.fd"], check=True)
subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", "disk.qcow2", "40G"], check=True)


def start(name, args, limit, keys=(), mode=None, mem="9G", size="1366x768", boot=None, script=()):
    x, y = size.split("x"); b64 = lambda s: base64.b64encode(s.encode()).decode()
    cred = lambda n, s: ["-smbios", f"type=11,value=io.systemd.credential.binary:{n}={b64(s)}"]
    unit = f"[Unit]\nAfter=multi-user.target\n[Service]\nType=exec\nExecStart=/bin/bash -c 'mkdir -p /run/t; tar xf /dev/disk/by-id/virtio-zttest -C /run/t; exec bash /run/t/check.sh {mode}'\nStandardOutput=tty\nStandardError=tty\nTTYPath=/dev/ttyS0\n"
    cmd = ["qemu-system-x86_64", "-machine", "q35,accel=kvm", "-cpu", "host", "-smp", "2" if mode else "1", "-m", mem,
           "-vga", "none", "-device", f"virtio-gpu-pci,xres={x},yres={y}", "-display", "none", "-nic", "user,model=virtio-net-pci",
           "-device", "qemu-xhci", *([] if mode == "setup" else ["-device", "usb-kbd"]),  # that one sleeps after 2 s and loses a key; setup: PS/2
           "-audiodev", "none,id=a", "-device", "intel-hda", "-device", "hda-duplex,audiodev=a",
           "-serial", f"file:{name}.log", "-qmp", f"unix:{name}.sock,server,nowait", *args]
    if mode:
        cmd += cred("systemd.extra-unit.zttest.service", unit) + cred("systemd.unit-dropin.multi-user.target", "[Unit]\nWants=zttest.service\n")
        cmd += ["-drive", "file=t.tar,if=none,id=t,format=raw,readonly=on", "-device", "virtio-blk-pci,drive=t,serial=zttest"]
    q = subprocess.Popen(cmd); time.sleep(2)
    s = socket.socket(socket.AF_UNIX); s.connect(f"{name}.sock"); f = s.makefile("rw")
    def do(c, **a):
        f.write(json.dumps({"execute": c, "arguments": a}) + "\n"); f.flush()
        while "event" in (r := json.loads(f.readline())): pass
        return r
    f.readline(); do("qmp_capabilities"); t0 = time.time(); seen = set(); keys = list(keys)
    shot = lambda n: do("screendump", filename=f"{out}/{name}-{n}.png", format="png")
    ok, late, menu = not mode, 0, 0
    while time.time() - t0 < limit and q.poll() is None:
        time.sleep(1); now = time.time() - t0
        log = open(f"{name}.log", errors="replace").read()
        if now - late >= 15 and now < 100: shot(f"{int(now):03d}"); late = now
        for n in re.findall(r"ZT SHOT (\S+)", log):
            if n not in seen: seen.add(n); shot(n)
        if boot and "Install ztXMB on a drive" in log:  # the start menu is there: its number, then Enter
            time.sleep(0.5)
            for k in (boot, "ret"): do("send-key", keys=[{"type": "qcode", "data": k}]); time.sleep(0.7)
            boot = None
        if script and "ZT KEYS" in log:
            for i, k in enumerate(script):
                do("send-key", keys=[{"type": "qcode", "data": k}])
                time.sleep(0.25 if len(k) == 1 else 2.5)
                if len(k) > 1: shot(f"step{i:02d}-{k}")
            script = ()
        if keys and "ZT MENU" in log and not menu: menu = now
        while keys and menu and now >= menu + keys[0][0]:
            _, k = keys.pop(0); do("send-key", keys=[{"type": "qcode", "data": k}]); time.sleep(1.5); shot(f"key{len(keys):02d}-{k}")
        if "ZT END" in log: ok = "ZT FAILED" not in log and "NOT STARTED" not in log; break
    code = q.poll()
    if code is None: do("quit"); q.wait()
    else: ok = False; print(f"{name}: the virtual computer ended by itself, {code} (-9: out of memory)")
    print(f"{name}: {'finished' if ok else 'TIMEOUT'} after {int(time.time() - t0)} s", flush=True)
    return ok


def uefi(v): return ["-drive", f"if=pflash,format=raw,readonly=on,file={OVMF}CODE.4m.fd", "-drive", f"if=pflash,format=raw,file={v}"]
target = ["-drive", "file=disk.qcow2,if=none,id=d,discard=unmap", "-device", "virtio-blk-pci,drive=d,bootindex=2"]
cd = ["-drive", f"file={iso},media=cdrom,readonly=on,if=none,id=c", "-device", "ide-cd,drive=c,bootindex=1"]
res = {}


def both(**jobs):
    ts = [threading.Thread(target=lambda n=n, j=j: res.update({n: j()})) for n, j in jobs.items()]
    [t.start() for t in ts]; [t.join() for t in ts]


subprocess.run(["cp", "vars.fd", "vars2.fd"], check=True)
password = list("zttest"); part = sys.argv[3]
if part == "install":  # the setup on an empty drive, then that drive
    both(setup=lambda: start("setup", uefi("vars.fd") + target + cd, 1300, mode="setup", mem="4G", boot="2", script=[
        "ret", "down", "ret", *password, "home", "ret", *password, "ret", *password, "ret", "ret", "left", "ret"]))
    if res.get("setup"):
        both(installed=lambda: start("installed", uefi("vars.fd") + target, 240, mode="installed", mem="4G"))
else:
    both(bios=lambda: start("bios", cd, 80, mem="3G"),
         live=lambda: start("live", uefi("vars2.fd") + cd, 1100, mode="live", mem="6G",
                            keys=[(1, "left"), (3, "down"), (5, "down"), (9, "right")]))
for n in ("setup", "installed", "bios", "live"):
    if os.path.exists(n + ".log"): print(f"===== {n}\n" + open(n + ".log", errors="replace").read().replace("\r", ""))
subprocess.run("rm -f t.tar vars.fd vars2.fd disk.qcow2 *.sock", shell=True); print(res)
sys.exit(not (res and all(res.values())))
