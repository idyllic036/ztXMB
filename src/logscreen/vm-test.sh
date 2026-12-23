#!/bin/bash
# vm-test.sh BUILD_DIR [WORK_DIR]: the log screen with real DRM leases.
#
# Boots a throwaway virtual machine (KVM, no root needed) that uses this
# machine's own /usr read-only and everything else from memory. Its virtio-gpu
# has two connectors: Virtual-1 stands in for the laptop's panel, Virtual-2 for
# the TV, which this script plugs in and out. Results: WORK_DIR/share/result,
# shots/*.png, guest.log. Needs qemu, zstd, cpio, python; Arch Linux.
#
# Keep in mind what it cannot show: NVIDIA's driver, a backlight, real panels.
set -euo pipefail
build=$(realpath "$1"); work=$(realpath -m "${2:-vmtest}")
rm -rf "$work"; mkdir -p "$work"/{share,shots,init,etc}
kernel=$(uname -r)

# --- initramfs: just enough to mount /usr and start systemd ------------------
cd "$work/init"
mkdir -p usr/bin usr/lib mod dev proc sys new
ln -s usr/bin bin; ln -s usr/bin sbin; ln -s usr/lib lib; ln -s usr/lib lib64
for p in bash mount insmod mkdir ln cp chroot switch_root cat; do
  cp -L "/usr/bin/$p" usr/bin/
  ldd "/usr/bin/$p" | grep -o '/[^ ]*' | while read -r l; do cp -Ln "$l" usr/lib/ 2>/dev/null || true; done
done
n=10
for m in 9pnet_virtio 9p; do
  modprobe -S "$kernel" --show-depends $m | grep ^insmod | cut -d' ' -f2 | while read -r f; do
    b=$(basename "${f%.zst}"); ls mod/*-"$b" >/dev/null 2>&1 && continue
    case $f in *.zst) zstd -dq "$f" -o "mod/$m-$b";; *) cp "$f" "mod/$m-$b";; esac
    echo "$m-$b" >> mod/order
  done
done
cat > init <<'E'
#!/bin/bash
mount -t devtmpfs dev /dev; mount -t proc proc /proc; mount -t sysfs sys /sys
while read -r m; do insmod "/mod/$m"; done < /mod/order
o=trans=virtio,version=9p2000.L,msize=512000
mount -t tmpfs -o size=700m,mode=755 root /new
mkdir -p /new/{usr,etc,var,run,tmp,proc,sys,dev,root,home,share}
for l in bin sbin lib lib64; do t=$l; [ $l = sbin ] && t=bin; [ $l = lib64 ] && t=lib; ln -s usr/$t /new/$l; done
mount -t 9p -o $o,ro,cache=loose usr /new/usr
mount -t 9p -o $o share /new/share
cp -r /new/share/etc /new/
chroot /new /usr/bin/systemd-sysusers
chroot /new /usr/bin/useradd -m -u 1000 -s /bin/bash -G systemd-journal tester
exec switch_root /new /usr/lib/systemd/systemd
E
chmod +x init
find . | cpio -o -H newc --quiet | zstd -q > ../initrd

# --- the guest's /etc, and what it runs ---------------------------------------
cd "$work/share"
mkdir -p etc/systemd/system/multi-user.target.wants bin
cp -r /etc/{pam.d,security,fonts,nsswitch.conf,ld.so.cache,ld.so.conf,login.defs} etc/ 2>/dev/null || true
echo 0123456789abcdef0123456789abcdef > etc/machine-id
echo vmtest > etc/hostname
mkdir etc/systemd/journald.conf.d
printf '[Journal]\nRateLimitIntervalSec=0\n' > etc/systemd/journald.conf.d/t.conf
cp "$build"/src/comp/zrn-xmb-comp{,-testclient} "$build"/src/logscreen/zrn-xmb-log bin/
cat > etc/systemd/system/session.service <<'E'
[Service]
User=tester
PAMName=login
TTYPath=/dev/tty1
StandardInput=tty
StandardOutput=journal
SyslogIdentifier=zrn-xmb
Environment=PATH=/share/bin:/usr/bin ZRN_XMB_TEST_INTERNAL=Virtual-1 WLR_RENDERER=pixman
Environment=XDG_SESSION_TYPE=wayland ASAN_OPTIONS=detect_leaks=0
ExecStart=/share/bin/zrn-xmb-comp -d -s /share/bin/shell
E
cat > etc/systemd/system/vmtest.service <<'E'
[Unit]
After=systemd-logind.service systemd-udev-settle.service
Wants=systemd-udev-settle.service
[Service]
Type=exec
ExecStart=/bin/bash /share/guest.sh
StandardOutput=file:/share/guest.log
StandardError=file:/share/guest.log
E
ln -s ../vmtest.service etc/systemd/system/multi-user.target.wants/
cat > bin/shell <<'E'
#!/bin/sh
{ echo "win a ff2040a0 0 0 0"; sleep 100000; } | zrn-xmb-comp-testclient
E
chmod +x bin/shell
echo "ONLY_SWAPPED=${ONLY_SWAPPED:-}" > guest.sh
cat >> guest.sh <<'E'
cd /share; : > result
check() { local r=$1; shift; [ "$r" = 0 ] && echo "ok   $*" >> result || echo "FAIL $*" >> result; }
n=0
host() { n=$((n+1)); echo "$*" > req.tmp; mv req.tmp "req.$n"; until [ -e "ack.$n" ]; do sleep 0.05; done; }
jl() { journalctl -b --no-pager -o cat -t zrn-xmb; }
# within SECONDS CMD...
within() { local e=$(( $(date +%s%N) / 1000000 + $1 * 1000 )); shift; until "$@"; do [ $(( $(date +%s%N) / 1000000 )) -lt $e ] || return 1; sleep 0.05; done; }
logpid() { pgrep -x zrn-xmb-log; }
running() { [ "$(pgrep -xc zrn-xmb-log)" = 1 ] && [ -e /run/user/1000/zrn-xmb-log.state ]; }
gone() { ! pgrep -x zrn-xmb-log > /dev/null; }
# since MARK PATTERN: in the session's log after the last "mark"
mark() { m=$(jl | wc -l); }
since() { jl | tail -n +$((m+1)) | grep -E "$1" > /dev/null; }
active() { grep -c 'active=1' /sys/kernel/debug/dri/0/state; }   # lit CRTCs
fbs() { cat /sys/kernel/debug/dri/0/framebuffer | grep -c ^framebuffer; }
say() { systemd-cat -t "$1" -p "$2" printf '%s\n' "$3"; }
ticks() { awk '{print $14+$15}' "/proc/$(logpid)/stat"; }
conf() { mkdir -p /home/tester/.config/zrn-xmb; printf '%s\n' "$@" > /home/tester/.config/zrn-xmb/new; mv /home/tester/.config/zrn-xmb/new /home/tester/.config/zrn-xmb/logscreen.conf; chown -R tester: /home/tester/.config; }

journalctl -b -f --no-pager -o short-monotonic > journal.txt &
modprobe virtio-gpu; within 10 test -e /dev/dri/card0
mark
first() {
systemctl start session.service
within 20 since 'Virtual-1: .*in use'; check $? "one display: the menu is on the panel"
sleep 1; ! pgrep -x zrn-xmb-log > /dev/null; check $? "and there is no log screen"
host shot 0 menu-on-panel

mark; host plug 1 1366 768
within 5 since 'Virtual-2: .*in use'; check $? "TV plugged in: it gets the menu"
within 5 running; check $? "the log program runs on a lease"
within 5 since 'atomic|legacy'; check $? "and has lit the panel ($(jl | grep -E 'zrn-xmb-log: Virtual' | tail -1))"
[ "$(active)" = 2 ]; check $? "both are lit"
say zrn-app-nfsmw info "fsync: up and running."
say zrn-app-rpcs3 err $'\e[1;31mE\e[0m sys_fs: open failed, long enough to be wrapped: /dev_hdd0/game/NPUB30457/USRDIR/config.bin 0x80010006 CELL_ENOENT'
say kernel-like warning "a system message at warning"
say kernel-like info "MUST NOT APPEAR"
sleep 0.5; host shot 0 log; host shot 1 tv

sleep 1; t=$(ticks); sleep 10; t=$(( $(ticks) - t )); [ $t -le 1 ]; check $? "no work while nothing is logged ($t ticks in 10 s)"
grep -E 'VmHWM|RssAnon|voluntary' "/proc/$(logpid)/status"; ps -o ni,cls,cmd -p "$(logpid)"; ionice -p "$(logpid)"

# A burst: 100000 lines as fast as journald takes them.
t=$(ticks); s=$(date +%s%N)
seq -f "burst line %.0f" 100000 | systemd-cat -t zrn-app-burst
s=$(( ($(date +%s%N) - s) / 1000000 ))
echo "burst: $(( $(ticks) - t )) ticks of 10 ms CPU in $s ms"
sleep 0.5; host shot 0 burst; sleep 2
say zrn-app-after info "after the burst"; sleep 1.5; host shot 0 after-burst
running; check $? "still running after a burst"
grep -E 'VmHWM|RssAnon' "/proc/$(logpid)/status"
head -c 3000000 /dev/urandom | systemd-cat -t zrn-app-noise; sleep 2
running; check $? "and after 3 MB of random bytes"; host shot 0 noise
i=0; while [ $i -lt 40 ]; do say zrn-app-calm info "calm line $i"; i=$((i+1)); done

# Settings.
conf "enabled = false"; within 3 [ "$(active)" = 1 ] || sleep 1
[ "$(active)" = 1 ]; check $? "enabled=false: panel off, TV on"
running; check $? "program and lease stay"
conf "enabled = true" "detail = detailed"; sleep 1
[ "$(active)" = 2 ]; check $? "enabled=true: panel on again"
say zrn-app-calm debug "a debug line, visible with detail"; sleep 0.5; host shot 0 detailed

# TV goes and comes, five times.
for i in 1 2 3 4 5; do
  mark; host plug 1 0 0
  within 5 since 'Virtual-1: .*in use' || echo "round $i: panel not used"
  gone || echo "round $i: program still there"
  [ $i = 1 ] && { sleep 0.5; host shot 0 menu-back; }
  mark; host plug 1 1366 768
  within 5 running || echo "round $i: no log"
  within 5 since 'zrn-xmb-log: Virtual-1' || echo "round $i: not lit"
done > rounds
[ ! -s rounds ]; check $? "TV out and in five times $(cat rounds)"
[ "$(active)" = 2 ]; check $? "both are lit again"; host shot 1 tv2; host shot 0 log2

# The TV changes its mode: a hotplug event while the lease exists.
mark; p=$(logpid); host plug 1 1280 720; sleep 2
running && [ "$(logpid)" = "$p" ]; check $? "hotplug event during the lease: the log goes on"
host shot 0 log-after-event
mark; host plug 1 0 0; within 5 since 'Virtual-1: .*in use'; check $? "and the panel can still be taken back"
host plug 1 1366 768; within 5 running

# Crash.
mark; f=$(fbs); kill -9 "$(logpid)"; sleep 0.4
[ "$(active)" = 1 ]; check $? "crash: the panel goes off, TV stays on"
within 6 running; check $? "restarted"; sleep 0.5
[ "$(fbs)" -le "$f" ]; check $? "no buffers are left over ($f, now $(fbs))"

# Suspend, as far as a rehearsal goes: programs are frozen for 5 s, then logind
# announces that the machine is awake.
mark; echo freezer > /sys/power/pm_test; systemctl suspend; within 20 since 'zrn-xmb-log: Virtual-1'
check $? "after a rehearsed suspend the panel is set up again"
echo none > /sys/power/pm_test; sleep 1; [ "$(active)" = 2 ] && running; check $? "and both are lit"

# Another VT and back: from outside, then through the compositor.
mark; chvt 3; sleep 2; gone; check $? "VT switch: program ends"
host shot 0 vt3
chvt 1; within 8 running; check $? "back: log again"; within 5 since 'zrn-xmb-log: Virtual-1'
[ "$(active)" = 2 ]; check $? "both are lit after the VT switch"
host shot 1 tv-after-vt; host shot 0 log-after-vt
host key ctrl-alt-f3
vt3() { [ "$(cat /sys/class/tty/tty0/active)" = tty3 ]; }
within 10 vt3 && gone; check $? "Ctrl+Alt+F3: program ends, then the VT switches"
chvt 1; within 8 running; check $? "back again"
host key ctrl-alt-f1; sleep 1; within 6 running; check $? "Ctrl+Alt+F1 on VT 1: the log comes back"

# The program hangs.
mark; kill -STOP "$(logpid)"; s=$(date +%s%N); host plug 1 0 0
within 6 since 'Virtual-1: .*in use'; check $? "program hangs: panel is used after $(( ($(date +%s%N) - s) / 1000000 )) ms"
within 3 gone; check $? "and the program is killed"
host plug 1 1366 768; within 8 running; check $? "log again"

# A brightness that could not be put back; there is no backlight here, so all
# this shows is that logind understands the call.
echo "nosuch 5" > /run/user/1000/zrn-xmb-log.backlight; chown tester: /run/user/1000/zrn-xmb-log.backlight
mark; host plug 1 0 0; within 5 since 'cannot set the backlight nosuch'
jl | grep 'cannot set' | tail -1; rm -f /run/user/1000/zrn-xmb-log.backlight
host plug 1 1366 768; within 5 running

# The compositor dies: nobody may keep the panel.
kill -9 "$(pgrep -x zrn-xmb-comp)"; within 3 gone; check $? "compositor killed: the log program goes, too"
sleep 1; systemctl reset-failed session.service

# Without the right to read system messages.
gpasswd -d tester systemd-journal > /dev/null
systemctl start session.service; within 10 running; check $? "new session"
sleep 3; host shot 0 restricted
s=$(date +%s%N); systemctl stop session.service
echo "stop took $(( ($(date +%s%N) - s) / 1000000 )) ms"
gone; check $? "end of the session"
[ ! -e /run/user/1000/zrn-xmb-log.state ]; check $? "no state file is left"
jl | grep -E 'runtime error|Sanitizer|Assertion' ; ! jl | grep -Eq 'runtime error|Sanitizer|Assertion'; check $? "no sanitizer reports"
}

[ -n "$ONLY_SWAPPED" ] || first

# The other way round, so that the panel has the second CRTC, and the first is
# free when the TV goes. A program that hangs leaves the second one running.
sed -i s/INTERNAL=Virtual-1/INTERNAL=Virtual-2/ /etc/systemd/system/session.service
systemctl daemon-reload; gpasswd -a tester systemd-journal > /dev/null
mark; host plug 1 1366 768; systemctl start session.service
within 10 since 'zrn-xmb-log: Virtual-2'; check $? "swapped, TV there from the start: log on Virtual-2"
! since 'Virtual-2: .*in use'; check $? "and the compositor never used the panel"
[ "$(active)" = 2 ]; check $? "both are lit"; host shot 1 swapped-log; host shot 0 swapped-tv
mark; kill -STOP "$(logpid)"
# QEMU's first head cannot be unplugged. A change of the other one makes the
# event that lets the compositor look.
echo off > /sys/class/drm/card0-Virtual-1/status; host plug 1 1280 720
within 6 since 'Virtual-2: .*in use'; check $? "program hangs, TV goes: panel is used"
within 3 [ "$(active)" = 1 ]; [ "$(active)" = 1 ]; check $? "and is the only one lit"
mark; echo detect > /sys/class/drm/card0-Virtual-1/status; host plug 1 1366 768; within 8 since 'zrn-xmb-log: Virtual-2'; check $? "TV back: log again"
systemctl stop session.service
jl | grep -E 'runtime error|Sanitizer|Assertion'; ! jl | grep -Eq 'runtime error|Sanitizer|Assertion'; check $? "still no sanitizer reports"
echo END >> result; host quit
E

# --- run ------------------------------------------------------------------------
cd "$work"
acc=kvm; [ -w /dev/kvm ] || acc=tcg
timeout "${LIMIT:-300}" nice qemu-system-x86_64 -name zrn-log-vm -machine q35,accel=$acc -cpu max \
  -smp 2 -m 1536 -kernel "/usr/lib/modules/$kernel/vmlinuz" -initrd initrd \
  -append "console=ttyS0 quiet systemd.show_status=0 systemd.mask=systemd-networkd.service" \
  -virtfs local,path=/usr,mount_tag=usr,security_model=none,readonly=on,multidevs=remap \
  -virtfs "local,path=$work/share,mount_tag=share,security_model=none" \
  -vga none -device virtio-gpu-pci,id=gpu,max_outputs=2,xres=1920,yres=1080 \
  -device virtio-keyboard-pci -display none -vnc "unix:$work/vnc0.sock,display=gpu,head=0" -vnc "unix:$work/vnc1.sock,display=gpu,head=1" \
  -qmp "unix:$work/qmp.sock,server,nowait" -serial "file:$work/serial.log" -nic none -no-reboot &
qemu=$!
trap 'kill $qemu 2>/dev/null || true' EXIT
python3 -I - "$work" $qemu <<'P' || true
import json, os, socket, struct, sys, time
work, qemu = sys.argv[1], int(sys.argv[2])
os.chdir(work)
def connect(path):
    for _ in range(100):
        try:
            s = socket.socket(socket.AF_UNIX); s.connect(path); return s
        except OSError:
            time.sleep(0.1)
    raise SystemExit("qemu did not start")
q = connect("qmp.sock").makefile("rw")
def qmp(cmd, **args):
    q.write(json.dumps({"execute": cmd, "arguments": args}) + "\n"); q.flush()
    while True:
        r = json.loads(q.readline())
        if "event" not in r:
            return r
q.readline(); qmp("qmp_capabilities")
# A VNC client that asks for a size: that is how a virtio-gpu head is plugged in.
def vnc(path):
    v = connect(path)
    def get(n):
        b = b""
        while len(b) < n:
            b += v.recv(n - len(b)) or sys.exit("vnc closed")
        return b
    get(12); v.sendall(b"RFB 003.008\n"); v.sendall(b"\1") if 1 in get(get(1)[0]) else sys.exit("vnc auth")
    get(4); v.sendall(b"\1"); get(20); get(struct.unpack(">I", get(4))[0])
    v.sendall(struct.pack(">BxHii", 2, 2, 0, -308))
    return v
heads = [vnc("vnc0.sock"), vnc("vnc1.sock")]
def size(head, w, h):
    heads[head].sendall(struct.pack(">BxHHBxIHHHHI", 251, w, h, 1, 0, 0, 0, w, h, 0))
def run(a):
    if a[0] == "plug": size(int(a[1]), int(a[2]), int(a[3])) # 0 0: unplugged
    elif a[0] == "shot":
        r = qmp("screendump", filename=f"{work}/shots/{a[2]}.png", device="gpu", head=int(a[1]), format="png")
        if "error" in r: print("shot", a[2], r["error"]["desc"])
    elif a[0] == "key":
        qmp("send-key", keys=[{"type": "qcode", "data": k} for k in a[1].split("-")])
    elif a[0] == "quit": qmp("quit")
n = 1
while os.path.exists(f"/proc/{qemu}"):
    if os.path.exists(f"share/req.{n}"):
        a = open(f"share/req.{n}").read().split()
        try:
            run(a)
        finally:
            open(f"share/ack.{n}", "w").close()
        n += 1
        if a[0] == "quit": break
    time.sleep(0.03)
P
wait $qemu || true
echo "--- $work/share/guest.log"; cat share/guest.log 2>/dev/null || tail -30 serial.log
echo "--- $work/share/result"; cat share/result 2>/dev/null
grep -q ^END share/result && ! grep -q ^FAIL share/result
