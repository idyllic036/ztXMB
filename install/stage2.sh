#!/bin/bash
# Runs in the live ISO: adds the XMB package, assets and Proton to the image.
exec > >(tee /dev/ttyS0) 2>&1
set -euo pipefail
trap 'echo "ZRN-STAGE2-FAILED line $LINENO"; sleep 3; poweroff -f' ERR
BASE=http://10.0.2.2:8917; D=/dev/nvme0n1; R=/mnt
[ "$(tr -d ' ' < /sys/block/nvme0n1/device/serial)" = zrnimage ]
mount ${D}p2 $R; mount ${D}p1 $R/boot
get() { curl -fsS "$BASE/$1" -o "$2"; }
timedatectl set-ntp true; until [ "$(timedatectl show -P NTPSynchronized)" = yes ]; do sleep 1; done
W=$R/home/zerone/.zrn-build; rm -rf $W; mkdir -p $W
get packages-games.txt /tmp/pg.txt
get PKGBUILD $W/PKGBUILD; get zrn-xmb-src.tar.gz $W/zrn-xmb-src.tar.gz
arch-chroot $R chown -R zerone: /home/zerone/.zrn-build
echo "ZRN-STEP games"
cp $R/etc/pacman.d/mirrorlist /tmp/ml
sed -i '1i CacheServer = http://10.0.2.2:8917/pkg' $R/etc/pacman.d/mirrorlist
for try in 1 2 3 4 5 6 7 8; do
arch-chroot $R pacman -Syu --disable-download-timeout --needed --noconfirm --noprogressbar $(grep -v '^#' /tmp/pg.txt) && break
echo "ZRN-RETRY $try"; [ $try -lt 8 ]; sleep 10
done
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
arch-chroot $R systemctl enable greetd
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
arch-chroot $R runuser -u zerone -- bash -c 'mkdir -p ~/Games; xdg-user-dirs-update; zrn-proton status'
rm -rf $R/var/cache/pacman/pkg/*
df -h $R; fstrim -v $R; sync; umount -R $R
echo "ZRN-STAGE2-OK"; sleep 2; poweroff
