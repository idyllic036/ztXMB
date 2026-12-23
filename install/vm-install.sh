#!/bin/bash
# On the build machine: boots the Arch ISO in KVM and runs one script in it.
#   vm-install.sh ISO install-arch.sh   creates zrn-arch.img and installs Arch
#   vm-install.sh ISO stage2.sh         adds the XMB, its assets and Proton
set -euo pipefail
ISO=$1; RUN=${2:-install-arch.sh}; LOG=${RUN%.sh}.log; W=$(cd "$(dirname "$0")" && pwd); cd "$W"
mkdir -p iso serve
bsdtar -xf "$ISO" -C iso arch/boot/x86_64/vmlinuz-linux arch/boot/x86_64/initramfs-linux.img
UUID=$(bsdtar -tf "$ISO" | sed -n 's|^boot/\(.*\)\.uuid$|\1|p')
if [ "$RUN" = install-arch.sh ]; then rm -f zrn-arch.img; truncate -s 24G zrn-arch.img; fi
cp /usr/share/edk2/x64/OVMF_VARS.4m.fd vars.fd
cp "$RUN" *.txt serve/; 
# Local package set: this Arch machine's cache and databases (read only), plus
# pkgs-extra/ for what the cache lacks. Links only, nothing is copied.
rm -rf serve/pkg; mkdir serve/pkg
find /var/cache/pacman/pkg -maxdepth 1 -name '*.pkg.tar.zst*' -exec ln -s -t serve/pkg {} +
for r in core extra multilib; do ln -s /var/lib/pacman/sync/$r.db serve/pkg/; done
[ -d pkgs-extra ] && find "$W/pkgs-extra" -type f -exec ln -sf -t serve/pkg {} +
python3 -I -m http.server 8917 --bind 127.0.0.1 --directory serve >http.log 2>&1 & H=$!
trap 'kill $H' EXIT
qemu-system-x86_64 -name zrn-arch-install -machine q35,accel=kvm -cpu host -smp 3 -m 2560 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.4m.fd \
  -drive if=pflash,format=raw,file=vars.fd \
  -drive file="$ISO",media=cdrom,readonly=on \
  -drive file=zrn-arch.img,format=raw,if=none,id=d,discard=unmap,cache=writeback \
  -device nvme,serial=zrnimage,drive=d -nic user,model=virtio-net-pci \
  -kernel iso/arch/boot/x86_64/vmlinuz-linux -initrd iso/arch/boot/x86_64/initramfs-linux.img \
  -append "archisobasedir=arch archisosearchuuid=$UUID script=http://10.0.2.2:8917/$RUN console=tty1" \
  -display none -vga std -serial file:$LOG -no-reboot
tail -3 $LOG
