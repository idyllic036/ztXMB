#!/bin/bash
# Unattended Arch install. Runs inside the Arch live ISO in a VM.
# Expects http://10.0.2.2:$PORT/{packages.txt,secret.env}; refuses any disk
# that is not the VM's own.
exec > >(tee /dev/ttyS0) 2>&1
set -euo pipefail
trap 'echo "ZRN-INSTALL-FAILED line $LINENO"; sleep 3; poweroff -f' ERR
BASE=http://10.0.2.2:8917
D=/dev/nvme0n1
[ "$(cat /sys/block/nvme0n1/device/serial | tr -d ' ')" = zrnimage ] || { echo "wrong disk"; false; }
systemd-detect-virt -q
curl -fsS $BASE/packages.txt -o /tmp/packages.txt
curl -fsS $BASE/secret.env -o /tmp/secret.env; . /tmp/secret.env   # NAME HASH HOST ZONE

echo "ZRN-STEP partition"
sfdisk "$D" <<P
label: gpt
size=1GiB, type=uefi, name=ZRN-ESP
type=4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709, name=ZRN-ROOT
P
udevadm settle
mkfs.fat -F32 -n ZRNESP ${D}p1 >/dev/null
mkfs.ext4 -qL zrnroot ${D}p2
mount ${D}p2 /mnt; mount --mkdir -o umask=0077 ${D}p1 /mnt/boot

echo "ZRN-STEP packages"
timedatectl set-ntp true; until [ "$(timedatectl show -P NTPSynchronized)" = yes ]; do sleep 1; done
sed -i 's/^#\?ParallelDownloads.*/ParallelDownloads = 4\\nDisableDownloadTimeout/; /^#\[multilib\]/,/^#Include/ s/^#//' /etc/pacman.conf
echo 'CacheServer = http://10.0.2.2:8917/pkg
Server = https://geo.mirror.pkgbuild.com/$repo/os/$arch
Server = https://fastly.mirror.pkgbuild.com/$repo/os/$arch' > /etc/pacman.d/mirrorlist
systemctl start pacman-init.service
pacman -Sy --noconfirm --noprogressbar archlinux-keyring
# Finished downloads stay in the target's cache, so a retry only fetches the rest.
for try in 1 2 3 4 5 6 7 8; do
  pacstrap -K /mnt $(grep -v '^#' /tmp/packages.txt) --noprogressbar && break
  echo "ZRN-RETRY $try"; [ $try -lt 8 ]; sleep 10
done

echo "ZRN-STEP configure"
R=/mnt
echo "UUID=$(blkid -s UUID -o value ${D}p2) / ext4 rw,relatime,x-systemd.growfs 0 1
UUID=$(blkid -s UUID -o value ${D}p1) /boot vfat rw,umask=0077 0 2" > $R/etc/fstab
sed -i '/^#\[multilib\]/,/^#Include/ s/^#//' $R/etc/pacman.conf
sed -i "/^CacheServer/d" $R/etc/pacman.d/mirrorlist
echo "$HOST" > $R/etc/hostname
printf '127.0.0.1 localhost\n::1 localhost\n127.0.1.1 %s\n' "$HOST" > $R/etc/hosts
echo 'en_US.UTF-8 UTF-8' > $R/etc/locale.gen; echo 'LANG=en_US.UTF-8' > $R/etc/locale.conf
echo 'KEYMAP=us' > $R/etc/vconsole.conf
ln -sf "/usr/share/zoneinfo/$ZONE" $R/etc/localtime

# Every storage/GPU driver goes in: this image is built in a VM, so
# "autodetect" would leave out what the laptop needs.
mkdir -p $R/etc/mkinitcpio.conf.d; cat > $R/etc/mkinitcpio.conf.d/zrn.conf <<C
MODULES=(nvme ahci nvidia nvidia_modeset nvidia_uvm nvidia_drm)
HOOKS=(base systemd microcode modconf keyboard sd-vconsole block filesystems fsck)
C
echo 'options nvidia_drm modeset=1 fbdev=1
options nvidia NVreg_PreserveVideoMemoryAllocations=1 NVreg_TemporaryFilePath=/var/tmp' > $R/etc/modprobe.d/zrn-nvidia.conf
echo 'blacklist nouveau' > $R/etc/modprobe.d/zrn-nouveau.conf

# Grow the root partition to fill the real disk on first boot.
mkdir -p $R/etc/repart.d
printf '[Partition]\nType=esp\n' > $R/etc/repart.d/10-esp.conf
printf '[Partition]\nType=root-x86-64\n' > $R/etc/repart.d/50-root.conf


arch-chroot $R /bin/bash -euo pipefail <<C
locale-gen >/dev/null
useradd -m -G wheel,video,input,render,audio,seat -s /bin/bash "$NAME"
usermod -p '$HASH' "$NAME"
passwd -l root >/dev/null
echo '%wheel ALL=(ALL:ALL) ALL' > /etc/sudoers.d/10-wheel; chmod 440 /etc/sudoers.d/10-wheel; visudo -cq
mkinitcpio -P
bootctl --no-variables install
systemctl enable NetworkManager bluetooth systemd-timesyncd power-profiles-daemon acpid fstrim.timer systemd-boot-update nvidia-suspend nvidia-resume nvidia-hibernate nvidia-powerd
C
U=$(blkid -s UUID -o value ${D}p2)
printf 'default arch.conf\ntimeout 3\neditor no\n' > $R/boot/loader/loader.conf
printf 'title Arch Linux (XMB)\nlinux /vmlinuz-linux\ninitrd /initramfs-linux.img\noptions root=UUID=%s rw quiet loglevel=3\n' $U > $R/boot/loader/entries/arch.conf
printf 'title Arch Linux (text console)\nlinux /vmlinuz-linux\ninitrd /initramfs-linux.img\noptions root=UUID=%s rw systemd.unit=multi-user.target\n' $U > $R/boot/loader/entries/arch-text.conf

echo "ZRN-STEP verify"
arch-chroot $R pacman -Qkq 2>&1 | head -5 || true
arch-chroot $R pacman -Q linux nvidia-open wlroots0.20 asusctl
ls -la $R/boot $R/boot/EFI/BOOT
lsinitcpio $R/boot/initramfs-linux.img | grep -E 'nvidia-drm|nvme.ko|ext4.ko' || true
df -h $R $R/boot
rm -rf $R/var/cache/pacman/pkg/*
fstrim -v $R; sync; umount -R $R
echo "ZRN-INSTALL-OK"; sleep 2; poweroff
