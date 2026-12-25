#!/bin/bash
# Runs as root inside the started system (test.py): a report, then for
# live: network and a real game; setup: the installation; installed: its result.
PS4='+ '; T=/run/t
U=$(id -nu 1000)
as() { runuser -u "$U" -- env -C "/home/$U" XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus WAYLAND_DISPLAY="$W" DISPLAY="$X" "$@"; }
for _ in {1..60}; do st=$(systemctl is-system-running); [ "$st" = starting ] || break; sleep 1; done
for _ in {1..60}; do pgrep -x zrn-xmb-shell >/dev/null && break; sleep 1; done; sleep 12; echo "ZT MENU"
W=$(basename "$(ls -d /run/user/1000/wayland-? 2>/dev/null | head -1)"); X=:0
echo "ZT state: $st, $(systemd-detect-virt), $(findmnt -no FSTYPE /) root, $(uname -r)"; systemctl --failed --no-legend --plain
systemd-analyze | head -1; free -m | sed -n 2p
echo "ZT processes"; pgrep -a 'zrn|greetd|pipewire|wireplumber|NetworkManager|bluetoothd'
echo "ZT graphics"; journalctl -b -u ztxmb-gpu --no-pager -o cat | tail -3; modinfo -F filename nouveau; ls /usr/share/vulkan/icd.d; ls /usr/lib/firmware/nvidia | head -40 | tr "\n" " "; echo
echo "ZT menu log"; journalctl -b -t zrn-xmb --no-pager -o cat | tail -12
echo "ZT versions"; pacman -Q linux nvidia-open mesa zrn-xmb umu-launcher dolphin-emu ztxmb-assets zrn-emulators zrn-proton-ge
echo "ZT modules"; modinfo -F vermagic nvidia_drm amdgpu i915 iwlwifi rtw89_core mt7921e ath11k_pci btusb | sort | uniq -c
if [ "$1" = installed ]; then
    echo "ZT disk"; findmnt -no SOURCE,FSTYPE / /boot; getent passwd 1000; passwd -S "$U"; ls /etc/sudoers.d /home; pacman -Qkq 2>/dev/null | head -3
    readlink /etc/localtime; bootctl list 2>/dev/null | grep -iE "title|default" | head; echo "ZT SHOT end"; sleep 5; echo "ZT END"; exit
elif [ "$1" = setup ]; then
    echo "ZT drives"; as ztxmb-install drives; echo "ZT KEYS"
    for _ in {1..90}; do pgrep -f 'ztxmb-install run' >/dev/null && break; sleep 1; done
    pgrep -f 'ztxmb-install run' >/dev/null || echo "ZT FAILED: the installation did not begin"
    sleep 12; echo "ZT SHOT progress1"; t=$SECONDS; sleep 25; echo "ZT SHOT progress2"
    while pgrep -f 'ztxmb-install run' >/dev/null && [ $((SECONDS - t)) -lt 900 ]; do sleep 2; done; echo "installed in about $((SECONDS - t + 12)) s"
    sleep 4; echo "ZT SHOT finished"; sleep 5; grep -vE "^$" /run/ztxmb-install.log | cut -c1-160 | tail -45; lsblk; echo "ZT END"; exit
fi
echo "ZT network"; nmcli -t general status; curl -sI -m 10 https://archlinux.org | head -1
modprobe mac80211_hwsim radios=2; sleep 4; as nmcli -t -f DEVICE,TYPE,STATE device; as nmcli -f all device wifi list 2>&1 | head -3
as nmcli device wifi hotspot ifname wlan1 ssid ztTest password zttest1234 >/dev/null; sleep 3
as nmcli device wifi connect ztTest password zttest1234 ifname wlan0 2>&1 | tail -1; as nmcli connection delete ztTest >/dev/null 2>&1
systemctl is-active bluetooth; as bluetoothctl --timeout 3 list 2>&1 | tail -1
echo "ZT usb"; for u in /sys/bus/usb/devices/*/product; do d=${u%/*}; echo "$(cat "$u"): $(cat "$d/power/control") $(cat "$d/power/runtime_status")"; done; udevadm info /sys/bus/usb/devices/*-* | grep -i autosuspend
echo "ZT sound"; as wpctl status | sed -n 1,14p
echo "ZT games"; as zrn-games systems | cut -c1-200; as zrn-proton status; 
for e in rpcs3 pcsx2 duckstation; do  # each with its window, in the session
    as env QT_QPA_PLATFORM=wayland timeout -k 4 25 /opt/zrn-emu/$e/AppRun > /tmp/$e.log 2>&1 & sleep 17; echo "ZT SHOT $e"; sleep 3; wait $!; r=$?
    [ $r = 124 ] || [ $r = 137 ] && echo "$e: ran until it was stopped" || { echo "$e: ENDED with $r"; tail -5 /tmp/$e.log | cut -c1-200; }
done
as timeout 60 dolphin-emu --version 2>&1 | tail -1
echo "ZT store"; as timeout 200 zrn-store install own:openttd 2>&1 | tail -2 | cut -c1-300; as zrn-games list | cut -c1-200
id=$(as zrn-games list | sed -n 's/.*"id": "\(win-[0-9a-f]*\)".*/\1/p' | head -1)
echo "ZT start $id"; as zrn-games run "$id" > /tmp/game.log 2>&1 &
# The game itself, not the launcher that has its name among the arguments.
for _ in {1..75}; do pgrep -x openttd.exe >/dev/null && break; sleep 4; done
pgrep -x openttd.exe >/dev/null && echo "game: its process is there" || echo "game: NOT STARTED"; sleep 50
journalctl -b -t zrn-xmb --no-pager -o cat | tail -5
pgrep -afi 'openttd' | cut -c1-150 | tail -3; tail -5 /tmp/game.log | cut -c1-200; df -h / | tail -1
echo "ZT SHOT windows-game"; sleep 8; as zrn-games kill "$id"; sleep 4
echo "ZT SHOT end"; sleep 5; echo "ZT END"
