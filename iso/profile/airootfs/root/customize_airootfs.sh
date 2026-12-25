#!/bin/bash
# Runs once inside the new system while the ISO is made.
set -euo pipefail
locale-gen >/dev/null
ln -sf /usr/share/zoneinfo/UTC /etc/localtime
useradd -m -G wheel,video,input,render,audio -s /bin/bash xmb
passwd -d xmb >/dev/null
visudo -cq
runuser -u xmb -- bash -c 'mkdir -p ~/Games/{PS3,PS2,PS1,GameCube,Wii,Windows,BIOS}; xdg-user-dirs-update'
systemctl set-default graphical.target
systemctl enable greetd NetworkManager bluetooth systemd-timesyncd zrn-power ztxmb-install nvidia-suspend nvidia-resume nvidia-hibernate
systemctl mask systemd-firstboot.service
# mkarchiso empties /boot; the installer needs these
install -Dm644 -t /usr/share/ztxmb /boot/*-ucode.img
