#!/bin/bash
# keys.sh BUILD PICTURE: types "abcde" as the user name while the menu stands
# still during every release, as on a computer that draws slowly.
set -e
here=$(cd "$(dirname "$0")" && pwd); d=$(mktemp -d)
export HOME=$d XDG_RUNTIME_DIR=$d ZRN_SETUP=1 PATH=$here/setup:$1/src/shell:/usr/bin
export WLR_BACKENDS=headless WLR_RENDERER_ALLOW_SOFTWARE=1 WLR_LIBINPUT_NO_DEVICES=1 ZRN_XMB_ASSETS=$here/../../../assets-extracted
"$1/src/comp/zrn-xmb-comp" > "$2.log" 2>&1 & c=$!
trap 'kill $c' EXIT
for _ in {1..40}; do p=$(pgrep -u "$(id -u)" -x zrn-xmb-shell) && break; sleep 0.25; done
export WAYLAND_DISPLAY=$(basename "$(ls -d "$d"/wayland-? | head -1)")
sleep 14
for k in Return Return; do wtype -k $k; sleep 2; done
for k in a b c d e; do
    wtype -P $k -s 420 -p $k & w=$!
    sleep 0.12; kill -STOP "$p"; sleep 0.5; kill -CONT "$p"; wait $w; sleep 0.6
done
sleep 1; grim "$2"
