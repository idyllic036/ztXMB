#!/bin/bash
# Runs in the live ISO: adds the XMB package, assets and Proton to the image.
exec > >(tee /dev/ttyS0) 2>&1
set -euo pipefail
trap 'echo "ZRN-STAGE2-FAILED line $LINENO"; sleep 3; poweroff -f' ERR
BASE=http://10.0.2.2:8917; D=/dev/nvme0n1; R=/mnt
[ "$(tr -d ' ' < /sys/block/nvme0n1/device/serial)" = zrnimage ]
mount ${D}p2 $R; mount ${D}p1 $R/boot
get() { curl -fsS "$BASE/$1" -o "$2"; }
timedatectl set-ntp true; for i in {1..30}; do [ "$(timedatectl show -P NTPSynchronized)" = yes ] && break; sleep 1; done
W=$R/home/zerone/.zrn-build; rm -rf $W; mkdir -p $W
get packages-games.txt /tmp/pg.txt
get PKGBUILD $W/PKGBUILD; get zrn-xmb-src.tar.gz $W/zrn-xmb-src.tar.gz
arch-chroot $R chown -R zerone: /home/zerone/.zrn-build
echo "ZRN-STEP games"
cp $R/etc/pacman.d/mirrorlist /tmp/ml
echo "Server = $BASE/pkg" > $R/etc/pacman.d/mirrorlist
arch-chroot $R pacman -Syu --needed --noconfirm --noprogressbar $(grep -v '^#' /tmp/pg.txt)
cp /tmp/ml $R/etc/pacman.d/mirrorlist
echo "ZRN-STEP xmb"
arch-chroot $R runuser -u zerone -- bash -c 'cd ~/.zrn-build && makepkg -f --noconfirm'
arch-chroot $R bash -c 'pacman -U --noconfirm --noprogressbar /home/zerone/.zrn-build/zrn-xmb-*.pkg.tar.zst'
rm -rf $W
if get assets.tar.gz /tmp/a.tgz; then
  rm -rf $R/usr/share/zrn-xmb/assets; mkdir -p $R/usr/share/zrn-xmb/assets
  tar -xzf /tmp/a.tgz -C $R/usr/share/zrn-xmb/assets --no-same-owner
fi
get greetd.toml $R/etc/greetd/config.toml
arch-chroot $R systemctl enable greetd zrn-power
arch-chroot $R systemctl set-default graphical.target
echo "ZRN-STEP proton"
P=GE-Proton11-19
if [ ! -f $R/opt/zrn-proton/$P/proton ]; then
  mkdir -p $R/opt/zrn-proton $R/var/tmp/p
  get proton.tar.gz $R/var/tmp/p/p.tgz
  echo "84f8a906b3bf0597489050ddc709f205ba13668debeb412e26c921675b877f9f  $R/var/tmp/p/p.tgz" | sha256sum -c
  tar -xzf $R/var/tmp/p/p.tgz -C $R/opt/zrn-proton --no-same-owner; rm -rf $R/var/tmp/p
  ls $R/opt/zrn-proton
  [ -f $R/opt/zrn-proton/$P/proton ] || mv $R/opt/zrn-proton/GE-Proton* $R/opt/zrn-proton/$P
fi
echo "ZRN-STEP emulators"
if ! arch-chroot $R test -x /opt/zrn-emu/rpcs3/AppRun; then
  E=$R/var/tmp/emu; mkdir -p $E
  get emulators.lock $E/emulators.lock; get install-emulators.sh $E/install-emulators.sh
  for f in $(curl -fsS $BASE/emu/ | grep -oE 'href="[^"]+\.AppImage"' | cut -d'"' -f2); do get "emu/$f" "$E/$f"; done
  arch-chroot $R bash /var/tmp/emu/install-emulators.sh /var/tmp/emu
  arch-chroot $R bash /var/tmp/emu/install-emulators.sh --check || echo "ZRN-NOTE emulator check failed"
  rm -rf $E
fi
echo "ZRN-STEP home"
arch-chroot $R usermod -aG input zerone
arch-chroot $R runuser -u zerone -- bash -c 'mkdir -p ~/Games/{PS3,PS2,PS1,GameCube,Wii,Windows,BIOS}; xdg-user-dirs-update; zrn-proton status; zrn-games systems'
for s in ps1 ps2; do  # the user's own BIOS packs, if served
  if get bios-$s.zip $R/var/tmp/bios-$s.zip 2>/dev/null; then
    arch-chroot $R chown zerone: /var/tmp/bios-$s.zip
    arch-chroot $R runuser -u zerone -- zrn-games setup $s /var/tmp/bios-$s.zip || echo "ZRN-NOTE $s BIOS import failed"
  fi
  rm -f $R/var/tmp/bios-$s.zip
done
arch-chroot $R runuser -u zerone -- zrn-games bios || true
if get PS3UPDAT.PUP $R/home/zerone/Games/BIOS/PS3UPDAT.PUP; then arch-chroot $R chown zerone: /home/zerone/Games/BIOS/PS3UPDAT.PUP; fi
rm -rf $R/var/cache/pacman/pkg/*
df -h $R; fstrim -v $R; sync; umount -R $R
echo "ZRN-STAGE2-OK"; sleep 2; poweroff
