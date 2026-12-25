#!/bin/bash
# keys.sh BUILD PICTURE: types "abcde" as the user name while the menu and then
# the compositor stand still during the release, as on a computer that draws
# slowly: "abcde-abcde". Then holds "x", which repeats.
set -e
here=$(cd "$(dirname "$0")" && pwd); d=$(mktemp -d)
export HOME=$d XDG_RUNTIME_DIR=$d ZRN_SETUP=1 PATH=$here/setup:$1/src/shell:/usr/bin
export WLR_BACKENDS=headless WLR_RENDERER_ALLOW_SOFTWARE=1 WLR_LIBINPUT_NO_DEVICES=1 ZRN_XMB_ASSETS=$here/../../../assets-extracted
"$1/src/comp/zrn-xmb-comp" > "$2.log" 2>&1 & c=$!
trap 'kill $c' EXIT
for _ in {1..40}; do p=$(pgrep -P $c -x zrn-xmb-shell) && break; sleep 0.25; done
export WAYLAND_DISPLAY=$(basename "$(ls -d "$d"/wayland-? | head -1)")
sleep 14
mkfifo "$d/in"; "$1/src/comp/zrn-xmb-comp-testclient" < "$d/in" > /dev/null & t=$!
trap 'kill $t $c' EXIT
exec 3> "$d/in"
key() { echo "key $1 $2" >&3; }     # evdev code, 1 = down
key 58 1; key 58 0; key 58 1; key 58 0; sleep 1     # the keyboard appears (Caps Lock on and off)
for _ in 1 2; do key 28 1; sleep 0.05; key 28 0; sleep 2; done
for who in $p $c; do
    for k in 30 48 46 32 18; do     # a b c d e
        key $k 1; sleep 0.12; kill -STOP $who; sleep 0.3; key $k 0; sleep 0.2; kill -CONT $who; sleep 0.7
    done
    key 12 1; key 12 0; sleep 0.5   # -
done
key 45 1; sleep 0.8; key 45 0       # x held: repeats
sleep 1; grim "$2"
