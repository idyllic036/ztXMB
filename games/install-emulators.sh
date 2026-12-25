#!/bin/bash
# Unpack the pinned emulators into /opt/zrn-emu/<name>/ (no FUSE needed).
#   install-emulators.sh DIR [NAME...]   DIR holds NAME-VERSION.AppImage (fetch-emulators.sh)
#   install-emulators.sh --check         can the installed ones start here?
# Run as root inside the target (chroot or VM). An AppImage unpacks itself, so
# its code runs once here: as "nobody", never as root.
set -euo pipefail
lock=$(cd "$(dirname "$0")" && pwd)/emulators.lock
dest=${ZRN_EMU_ROOT:-/opt/zrn-emu}
group=$(id -gn nobody)  # "nogroup" on Debian

if [ "${1:-}" = --check ]; then
    bad=0
    while read -r name ver _; do
        case $name in ''|\#*) continue;; esac
        [ -x "$dest/$name/AppRun" ] || { echo "MISSING $name"; bad=1; continue; }
        opt=--version; [ "$name" = rpcs3 ] || opt=-version
        home=$(mktemp -d); chown nobody "$home"
        # A missing library shows here. Nothing opens a window.
        if out=$(setpriv --reuid=nobody --regid="$group" --clear-groups env -i HOME="$home" XDG_RUNTIME_DIR="$home" \
                PATH=/usr/bin QT_QPA_PLATFORM=offscreen timeout 60 "$dest/$name/AppRun" $opt 2>&1); then
            echo "ok $name $ver: $(head -3 <<< "$out" | tr '\n' ' ')"
        else
            echo "FAILS $name $ver: $(tail -5 <<< "$out" | tr '\n' ' ')"; bad=1
        fi
        rm -rf "$home"
    done < "$lock"
    command -v dolphin-emu >/dev/null || { echo "MISSING dolphin-emu (package)"; bad=1; }
    exit $bad
fi

src=${1:?usage: install-emulators.sh DIR [NAME...]}; shift
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
want=" $* "
while read -r name ver _ sum _; do
    case $name in ''|\#*) continue;; esac
    if [ "$want" != "  " ] && [[ $want != *" $name "* ]]; then continue; fi
    if [ "$(cat "$dest/$name/.zrn-version" 2>/dev/null)" = "$ver" ]; then echo "have $name $ver"; continue; fi
    tmp=$(mktemp -d /var/tmp/zrn-emu.XXXXXX)
    trap 'rm -rf "$tmp"' EXIT
    chmod 755 "$tmp"
    install -m 755 "$src/$name-$ver.AppImage" "$tmp/image"
    # Check the copy, which nobody else can write to, not the original.
    echo "$sum  $tmp/image" | sha256sum -c --quiet || { echo "wrong checksum: $name" >&2; exit 1; }
    install -d -o nobody -g "$group" "$tmp/out"
    (cd "$tmp/out" && setpriv --reuid=nobody --regid="$group" --clear-groups \
        env -i HOME="$tmp/out" TMPDIR="$tmp/out" PATH=/usr/bin "$tmp/image" --appimage-extract >/dev/null)
    run=$(find "$tmp/out" -maxdepth 2 -name AppRun -printf '%h\n' | sort | head -1)
    [ -n "$run" ] || { echo "nothing unpacked: $name" >&2; exit 1; }
    chown -Rh root:root "$run"
    # Everybody may read, only root may write, nothing runs with extra rights.
    find "$run" ! -type l -exec chmod u=rwX,go=rX {} +
    echo "$ver" > "$run/.zrn-version"
    mkdir -p "$dest"
    rm -rf "${dest:?}/$name.old"
    if [ -e "$dest/$name" ]; then mv "$dest/$name" "$dest/$name.old"; fi
    mv "$run" "$dest/$name"
    rm -rf "$dest/$name.old" "$tmp"; trap - EXIT
    echo "installed $name $ver"
done < "$lock"
