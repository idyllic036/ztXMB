#!/bin/bash
# run.sh SHELL OUT: goes through the setup without a screen, a picture of every page
set -e
here=$(cd "$(dirname "$0")" && pwd); chmod +x "$here/ztxmb-install"
export ZRN_SETUP=1 PATH=$here:/usr/bin HOME=$(mktemp -d) XDG_RUNTIME_DIR=$(mktemp -d)
row() { grep 'msg_timezone\|Colombo' "$here/../../setup.c" | grep -n "$1" | cut -d: -f1; }
n=$(($(row Asia/Colombo) - $(row Europe/London))); down=$(printf 'down,%.0s' $(seq $n))
"$1" --no-boot --dry-run --run-tools --assets "$here/../../../../assets-extracted" --size 1366x768 --render-frames 0 --out "$2" --script "$(tr -d '\n ' <<S
quick,wait2500,state,shot:s01-welcome,enter,wait800,state,shot:s02-zones,${down}wait700,state,shot:s03-zone,
back,wait600,state,enter,wait600,${down}wait500,enter,wait800,state,square,square,square,square,square,type:Player,wait300,state,shot:s04-user,
start,wait800,type:secret,wait400,state,shot:s05-password,start,wait800,type:other,start,wait900,state,shot:s06-different,
back,wait600,type:secret,start,wait800,type:secret,start,wait300,sleep:900,wait800,state,shot:s07-drive,down,wait400,down,wait500,state,
enter,wait900,state,shot:s08-ask,left,wait400,enter,wait900,sleep:2600,state,shot:s09-progress,sleep:6000,wait900,state,shot:s10-done
S
)"
