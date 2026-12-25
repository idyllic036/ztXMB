#!/bin/bash
# Makes the ISO. Run as root on Arch Linux with archiso, base-devel and git:
#   iso/build.sh WORKDIR     needs about 30 GB; the result is WORKDIR/out/*.iso
set -euo pipefail
src=$(cd "$(dirname "$0")/.." && pwd); W=$(realpath -m "${1:?work folder}"); mkdir -p "$W"/{dl,repo,out}
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
step() { echo "== $(date +%T) $*"; }
id builder >/dev/null 2>&1 || useradd -r -m builder

step "download Proton and the emulators"
PROTON=GE-Proton11-19 SUM=84f8a906b3bf0597489050ddc709f205ba13668debeb412e26c921675b877f9f
get_proton() {
    echo "$SUM  $W/dl/proton.tar.gz" | sha256sum -c --quiet 2>/dev/null && return
    curl -fsSL --retry 5 -o "$W/dl/proton.tar.gz" \
        "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$PROTON/$PROTON-x86_64.tar.gz"
    echo "$SUM  $W/dl/proton.tar.gz" | sha256sum -c --quiet
}
get_proton & g=$!
bash "$src/games/fetch-emulators.sh" "$W/dl/emu"
wait $g

step "unpack"
rm -rf "$W/parts"; mkdir -p "$W/parts/stage/proton/$PROTON"; S=$W/parts/stage
cp "$src/iso/pkg/PKGBUILD" "$W/parts/"
tar -xzf "$W/dl/proton.tar.gz" -C "$S/proton/$PROTON" --strip-components=1 --no-same-owner
[ -f "$S/proton/$PROTON/proton" ]
ZRN_EMU_ROOT=$S/emu bash "$src/games/install-emulators.sh" "$W/dl/emu"
cp -r "$src/assets-extracted" "$S/assets"; chmod -R u=rwX,go=rX "$S/assets"

step "packages"
export PKGEXT=.pkg.tar
rm -rf "$W/xmb" "$W"/repo/*; mkdir "$W/xmb"
git config --global --add safe.directory "$src"
bash "$src/install/make-dist.sh" "$W/xmb"; cp "$src/install/PKGBUILD" "$W/xmb/"
# shellcheck disable=SC2016
bash -c 'source "$1"; printf "%s\n" "${depends[@]}" "${makedepends[@]}"' _ "$W/xmb/PKGBUILD" |
    xargs pacman -S --needed --noconfirm --noprogressbar >/dev/null
chown -R builder: "$W/xmb" "$W/parts"
for d in xmb parts; do (cd "$W/$d" && runuser -u builder -- env PKGEXT=$PKGEXT makepkg -df --noconfirm); done
mv "$W"/xmb/*.pkg.tar "$W"/parts/*.pkg.tar "$W/repo/"; rm -rf "$W/parts" "$W/xmb"
repo-add -q "$W/repo/ztxmb.db.tar.gz" "$W"/repo/*.pkg.tar

step "image"
rm -rf "$W/profile" "$W/work"; cp -r "$src/iso/profile" "$W/profile"
sed -i "s|@REPO@|$W/repo|" "$W/profile/pacman.conf"
sed -i '/^#/d' "$W/profile/packages.x86_64"
ZTXMB_VERSION=$(sed -n 's/^pkgver=//p' "$src/install/PKGBUILD"); export ZTXMB_VERSION
mkarchiso -v -w "$W/work" -o "$W/out" "$W/profile"
step "largest packages"
pacman -r "$W/work/x86_64/airootfs" --config /etc/pacman.conf -Qi 2>/dev/null |
    awk -F' *: ' '/^Name/{n=$2} /^Installed Size/{print $2, n}' | sort -k2,2 -k1,1rn | grep MiB | sort -rn | head -25 || true
ls -lh "$W/out"; sha256sum "$W"/out/*.iso
