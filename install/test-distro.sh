#!/bin/bash
# Runs as root in a fresh container: install.sh as a user, then the menu
# without a screen and the whole session in a compositor without a screen.
# PACK=1: only makes the finished build in /out. BIN=URL: installs the finished build from there
# instead of building it.
set -e
if command -v apt-get >/dev/null; then apt-get update -q >/dev/null; apt-get install -qy sudo git >/dev/null
elif command -v dnf >/dev/null; then dnf install -qy sudo git >/dev/null
else pacman -Syu --noconfirm --noprogressbar sudo git >/dev/null; fi
useradd -m t; echo 't ALL=(ALL) NOPASSWD: ALL' > /etc/sudoers.d/t
git config --system --add safe.directory '*'
as() { runuser -u t -- env HOME=/home/t XDG_RUNTIME_DIR=/tmp/run "$@"; }
install -d -o t -m 700 /tmp/run
as git clone -q file:///src /home/t/ztXMB
if [ -n "$PACK" ]; then as bash /home/t/ztXMB/install.sh --pack /out; ls -l /out; exit; fi
o=(); [ -n "$GAMES" ] || o=(--no-games)
if [ -n "$BIN" ]; then export ZTXMB_BIN=$BIN; else o+=(--build); fi
time as bash /home/t/ztXMB/install.sh "${o[@]}"
echo "== check"
for f in zrn-xmb-comp zrn-xmb-shell zrn-xmb-log zrn-padmap; do
    if ldd /usr/bin/$f | grep "not found"; then exit 1; fi; echo "$f: libraries fine, own: $(ldd /usr/bin/$f | grep -c /opt/ztxmb || true)"
done
cat /usr/share/wayland-sessions/zrn-xmb.desktop
cd /home/t
as timeout 120 zrn-xmb-shell --no-boot --size 1366x768 --render-frames 0 --out /out --script "quick,wait1500,state,shot:menu,left,left,left,left,wait700,state,shot:settings"
as zrn-games systems | cut -c1-160
if [ -e /usr/games/dolphin-emu ] || [ -e /usr/bin/dolphin-emu ]; then
    as zrn-games systems | grep -q '"gc".*"installed": true' || { echo "Dolphin is there, but the menu does not find it"; exit 1; }; echo "Dolphin: found"
else echo "Dolphin: not in this distribution"; fi
echo "== session"
as env WLR_BACKENDS=headless WLR_RENDERER_ALLOW_SOFTWARE=1 WLR_LIBINPUT_NO_DEVICES=1 timeout 25 zrn-xmb-comp > /out/session.log 2>&1 || true
tail -15 /out/session.log; grep -qE "\([1-9][0-9]+ straight from an app\)" /out/session.log || { echo "session: the menu did not come up"; exit 1; }; echo "session: the menu came up"
if [ -n "$GAMES" ]; then as zrn-proton status; as umu-run --help 2>&1 | head -3; ls /opt/zrn-emu /opt/zrn-proton; fi
echo "== uninstall"; as bash /home/t/ztXMB/install.sh --uninstall
if ls -d /usr/bin/zrn-* /opt/ztxmb /opt/zrn-* /usr/share/wayland-sessions/zrn-xmb.desktop 2>/dev/null; then echo "something is left"; exit 1; fi
echo ALL-FINE
