#!/bin/bash
# Runs as root inside the started ISO (test.py): a report, then a real game,
# then the installer on the empty second drive.
PS4='+ '; T=/run/t
as() { runuser -u xmb -- env -C /home/xmb XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus WAYLAND_DISPLAY="$W" DISPLAY="$X" "$@"; }
for _ in {1..60}; do st=$(systemctl is-system-running); [ "$st" = starting ] || break; sleep 1; done
for _ in {1..60}; do pgrep -x zrn-xmb-shell >/dev/null && break; sleep 1; done; sleep 12
W=$(basename "$(ls -d /run/user/1000/wayland-? 2>/dev/null | head -1)"); X=:0
echo "ZT state: $st, $(systemd-detect-virt), $(findmnt -no FSTYPE /) root, $(uname -r)"; systemctl --failed --no-legend --plain
systemd-analyze | head -1; free -m | sed -n 2p
echo "ZT processes"; pgrep -a 'zrn|greetd|pipewire|wireplumber|NetworkManager|bluetoothd'
echo "ZT menu log"; journalctl -b -t zrn-xmb --no-pager -o cat | tail -12
echo "ZT versions"; pacman -Q linux nvidia-open mesa zrn-xmb umu-launcher dolphin-emu ztxmb-assets zrn-emulators zrn-proton-ge
echo "ZT modules"; modinfo -F vermagic nvidia_drm amdgpu i915 iwlwifi rtw89_core mt7921e ath11k_pci btusb | sort | uniq -c
[ "${1:-live}" = installed ] && { echo "ZT disk"; findmnt -no SOURCE,FSTYPE / /boot; passwd -S xmb; ls /etc/sudoers.d; pacman -Qkq 2>/dev/null | head -3; echo "ZT END"; exit; }
echo "ZT network"; nmcli -t general status; curl -sI -m 10 https://archlinux.org | head -1
modprobe mac80211_hwsim radios=2; sleep 4; as nmcli -t -f DEVICE,TYPE,STATE device; as nmcli -f all device wifi list 2>&1 | head -3
as nmcli device wifi hotspot ifname wlan1 ssid ztTest password zttest1234 >/dev/null; sleep 3
as nmcli device wifi connect ztTest password zttest1234 ifname wlan0 2>&1 | tail -1; as nmcli connection delete ztTest >/dev/null 2>&1
systemctl is-active bluetooth; as bluetoothctl --timeout 3 list 2>&1 | tail -1
echo "ZT sound"; as wpctl status | sed -n 1,14p
echo "ZT games"; as zrn-games systems | cut -c1-200; as zrn-proton status; bash $T/install-emulators.sh --check 2>&1 | cut -c1-200
as timeout 60 dolphin-emu --version 2>&1 | tail -1
echo "ZT store"; as timeout 200 zrn-store install own:openttd 2>&1 | tail -2 | cut -c1-300; as zrn-games list | cut -c1-200
id=$(as zrn-games list | sed -n 's/.*"id": "\(win-[0-9a-f]*\)".*/\1/p' | head -1)
echo "ZT start $id"; as zrn-games run "$id" > /tmp/game.log 2>&1 &
for _ in {1..90}; do pgrep -fi 'openttd\.exe' >/dev/null && break; sleep 4; done; sleep 45
pgrep -afi 'openttd' | cut -c1-150 | tail -3; tail -5 /tmp/game.log | cut -c1-200; df -h / | tail -1
echo "ZT SHOT windows-game"; sleep 8; as zrn-games kill "$id"; sleep 4
echo "ZT installer"; printf '1\nERASE vda\nzttest\nzttest\n\n' | ZTXMB_NO_REBOOT=1 ztxmb-install 2>&1 | tr '\r' '\n' | grep -vE '^\[.* [0-9]?[0-9]%$'; tail -3 /run/ztxmb-mkinitcpio.log
echo "ZT SHOT end"; sleep 5; echo "ZT END"
