#!/bin/bash
# Second half of the check: emulators inside the running XMB session.
W=$(basename "$(ls -d /run/user/1000/wayland-[0-9] 2>/dev/null | head -1)")
X=$(pgrep -u zerone -a Xwayland | grep -oE ' :[0-9]+' | head -1 | tr -d ' ')
echo "-- games: wayland=$W x11=$X"
as() { runuser -u zerone -- env -C /home/zerone XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY="$W" DISPLAY="${X:-:0}" DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus XDG_CURRENT_DESKTOP=zrn-xmb "$@"; }
echo "-- ps3 firmware"; time as timeout 150 zrn-games setup ps3 /home/zerone/Games/BIOS/PS3UPDAT.PUP 2>&1 | tail -5
as zrn-games systems | grep -oE '"system": "[a-z0-9]+"|"ready": [a-z]+' | paste - -
for s in ps3 ps2 ps1 gc; do
  as timeout -k 3 14 zrn-games open $s >/tmp/open.$s 2>&1 & sleep 10
  echo "open $s: $(pgrep -u zerone -af 'rpcs3|pcsx2|duckstation|dolphin' | grep -v zrn-games | head -1 | cut -c1-90)"; wait $!; echo "  rc=$?  $(tail -2 /tmp/open.$s | cut -c1-160 | tr '\n' ' ')"
done
pkill -u zerone -f 'rpcs3|pcsx2|duckstation|dolphin-emu'; coredumpctl list --no-pager --no-legend 2>/dev/null | tail -5
