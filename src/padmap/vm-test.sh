#!/bin/bash
# All padmap tests with real devices, in a VM only.
#   vm-test.sh BUILD_DIR [SOURCE_DIR]     (as root, or as a user who may open /dev/uinput)
# BUILD_DIR holds zrn-padmap, padmap-test and padmap-devtest.
# The last part types keys that nobody has grabbed: a desktop would receive
# them. So this refuses to run outside a VM or beside a graphical session.
set -uo pipefail
b=$(cd "${1:?usage: vm-test.sh BUILD_DIR [SOURCE_DIR]}" && pwd) || exit 1
s=$(cd "${2:-$(dirname "$0")}" && pwd) || exit 1

systemd-detect-virt --vm --quiet || { echo "not a virtual machine: refusing" >&2; exit 1; }
for p in Hyprland sway zrn-xmb-comp gnome-shell kwin_wayland Xorg Xwayland labwc weston; do
    if pgrep -x "$p" >/dev/null; then echo "$p is running: stop the session first" >&2; exit 1; fi
done
[ -w /dev/uinput ] || modprobe uinput 2>/dev/null
[ -w /dev/uinput ] || { echo "no access to /dev/uinput" >&2; exit 1; }

tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir -m 700 "$tmp/run"
export HOME=$tmp XDG_CONFIG_HOME=$tmp/config XDG_RUNTIME_DIR=$tmp/run
bad=0
step() { echo "== $1"; shift; timeout 180 "$@"; local rc=$?; [ $rc = 0 ] || { echo "FAILED ($rc)"; bad=1; }; }
step "mapping logic" "$b/padmap-test" "$s/profiles"
step "command line" "$s/test/cli.sh" "$b/zrn-padmap" "$s/profiles"
step "devices" "$b/padmap-devtest" "$b/zrn-padmap" "$s/profiles" --vm
if grep -lsx 'zrn-padmap/.*' /sys/class/input/*/device/phys 2>/dev/null; then echo "devices left behind"; bad=1; fi
[ $bad = 0 ] && echo "PADMAP-VM-TEST ok" || echo "PADMAP-VM-TEST failed"
exit $bad
