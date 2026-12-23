#!/bin/bash
# Runs inside the booted system during vm-boot.sh; prints a report.
echo "ZRN-CHECK begin"
for i in {1..40}; do st=$(systemctl is-system-running); [ "$st" = starting ] || break; sleep 1; done; echo "state: $st"
systemctl --failed --no-legend --plain
echo "-- root"; findmnt -no SOURCE,SIZE,FSTYPE /; lsblk -bno NAME,SIZE /dev/nvme0n1; sfdisk --verify /dev/nvme0n1 2>&1 | tail -2
echo "-- versions"; uname -r; pacman -Q linux nvidia-open wlroots0.20 zrn-xmb umu-launcher dolphin-emu 2>&1
echo "-- nvidia module fits the kernel"; modinfo -F vermagic nvidia_drm; modinfo -F version nvidia_drm
echo "-- drivers for the real laptop"
for id in pci:v000010DEd000025A2sv00001043sd00003908bc03sc00i00 pci:v000010ECd00008168sv00001043sd0000208Fbc02sc00i00 \
  pci:v00001022d000015E3sv00001043sd00003BF0bc04sc03i00 pci:v000010DEd00002291sv00001043sd00003908bc04sc03i00 \
  pci:v00001E4Bd00001202sv00001E4Bsd00001202bc01sc08i02 pci:v00001022d0000161Dsv00001043sd0000201Fbc0Csc03i30 \
  pci:v00001022d0000790Bsv00001043sd00001F23bc0Csc05i00; do echo "$id -> $(modprobe -R "$id" 2>/dev/null | paste -sd,)"; done
echo "-- account"; id zerone; passwd -S zerone | cut -d" " -f1,2; passwd -S root | cut -d" " -f1,2; loginctl list-sessions --no-legend
echo "-- xmb"; pgrep -a 'zrn|greetd'; journalctl -b -t zrn-xmb --no-pager -o cat | tail -40
runuser -u zerone -- env XDG_RUNTIME_DIR=/run/user/1000 sh -c 'wpctl status | head -12; command -v zrn-proton zrn-games zrn-padmap zrn-power; zrn-proton status; [ -x /usr/bin/zrn-games ] && zrn-games systems; zrn-power status' 2>&1
echo "-- timing"; systemd-analyze; systemd-analyze blame --no-pager | head -8; journalctl -b --no-pager -o short-monotonic | grep -E "greetd|session opened|zrn-xmb" | head -5
echo "-- errors"; journalctl -b -p err --no-pager -o short | tail -25
echo "ZRN-CHECK end"
