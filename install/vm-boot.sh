#!/bin/bash
# vm-boot.sh [SECONDS] [WxH]: boots a throwaway overlay of zrn-arch.img, grown
# to the real SSD's size, through its own boot loader. Writes run-$TAG/{shots/*.png,boot.log}.
set -euo pipefail
T=${1:-70}; R=${2:-1366x768}; V=$(cd "$(dirname "$0")" && pwd); mkdir -p "$V/run-${TAG:-boot}"; cd "$V/run-${TAG:-boot}"; mkdir -p shots; rm -f shots/*.png shots/*.ppm test.qcow2 qmp.sock boot.log
qemu-img create -q -f qcow2 -F raw -b "${IMG:-$V/zrn-arch.img}" test.qcow2 128035676160
cp /usr/share/edk2/x64/OVMF_VARS.4m.fd vars-test.fd
unit=$(printf "[Unit]\nAfter=multi-user.target graphical.target sound.target\n[Service]\nType=exec\nExecStartPre=/usr/bin/sleep ${WAIT:-12}\nExecStart=/bin/bash /run/credentials/@system/zrncheck\nStandardOutput=tty\nStandardError=tty\nTTYPath=/dev/ttyS0\n" | base64 -w0)
drop=$(printf '[Unit]\nWants=zrncheck.service\n' | base64 -w0)
{ printf 'io.systemd.credential.binary:zrncheck='; cat "$V/vm-check.sh" > check.tmp; [ -z "${GAMES:-}" ] || sed -i "/ZRN-CHECK end/d" check.tmp; [ -z "${GAMES:-}" ] || { cat "$V/vm-check-games.sh"; echo 'echo "ZRN-CHECK end"'; } >> check.tmp; base64 -w0 check.tmp; } > smb.check
G=${GPU:-virtio-gpu-pci}; DISP=${DISP:-none}
qemu-system-x86_64 -name zrn-arch-boot -machine q35,accel=kvm -cpu host -smp 3 -m ${MEM:-2560} \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.4m.fd \
  -drive if=pflash,format=raw,file=vars-test.fd \
  -drive file=test.qcow2,format=qcow2,if=none,id=d -device nvme,serial=zrnimage,drive=d \
  -nic user,model=virtio-net-pci -vga none -device $G,xres=${R%x*},yres=${R#*x} -display $DISP \
  -device qemu-xhci -device usb-kbd -audiodev none,id=a -device intel-hda -device hda-duplex,audiodev=a \
  -smbios type=11,path=smb.check \
  -smbios "type=11,value=io.systemd.credential.binary:systemd.extra-unit.zrncheck.service=$unit" \
  -smbios "type=11,value=io.systemd.credential.binary:systemd.unit-dropin.graphical.target=$drop" \
  -smbios "type=11,value=io.systemd.credential:tmpfiles.extra=f+ /etc/environment 0644 root root - WLR_RENDERER_ALLOW_SOFTWARE=1" \
  -serial file:boot.log -qmp unix:qmp.sock,server,nowait -no-reboot & Q=$!
trap 'kill $Q 2>/dev/null; rm -f test.qcow2' EXIT
python3 -I - "$T" <<'P'
import socket,json,sys,time,os
T=int(sys.argv[1]); time.sleep(1); s=socket.socket(socket.AF_UNIX); s.connect('qmp.sock'); f=s.makefile('rw')
def cmd(c,**a):
    f.write(json.dumps({'execute':c,'arguments':a})+'\n'); f.flush()
    while 'event' in (r:=json.loads(f.readline())): pass
    return r
f.readline(); cmd('qmp_capabilities'); t0=time.time()
def shot(n): cmd('screendump',filename=os.path.abspath(f'shots/{n}.png'),format='png')
KEYS=[(k.split(':')+['0.7'])[:2] for k in os.environ.get('KEYS','').split()]
done=False
while time.time()-t0<T:
    n=int(time.time()-t0); shot(f'{n:03d}'); time.sleep(3)
    if b'ZRN-CHECK end' in open('boot.log','rb').read(): done=True; break
for i,(k,w) in enumerate(KEYS):
    cmd('send-key',keys=[{'type':'qcode','data':q} for q in k.split('+')]); time.sleep(float(w)); shot(f'key{i:02d}-{k}')
print('check finished' if done else 'TIMEOUT waiting for the check'); cmd('quit')
P
