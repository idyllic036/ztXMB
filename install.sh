#!/bin/bash
# Installs ztXMB and adds it to the login screen, next to the desktop that is there:
#   curl -fsSL https://raw.githubusercontent.com/z3r0n3br4instorm/ztXMB/main/install.sh | bash
# Options (after "| bash -s --"):
#   --no-games    without Proton and the emulators
#   --build       builds it here, without looking for the finished build
#   --pack DIR    only builds it and puts the finished build into DIR (.github/workflows/build.yml)
#   --uninstall   removes it again; games and settings stay
# For Arch, Debian 13, Ubuntu 24.04, Fedora 43, newer ones, and their relatives.
# GitHub builds each version for them; it is built here only when that does not work and you say yes.
set -euo pipefail

REPO=${ZTXMB_REPO:-https://github.com/z3r0n3br4instorm/ztXMB.git}
BIN=${ZTXMB_BIN:-https://github.com/z3r0n3br4instorm/ztXMB/releases/download}  # finished builds: BIN/bin-VERSION/
WORK=${ZTXMB_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/ztxmb}
OWN=/opt/ztxmb                     # libraries the distribution has too old or not at all
LIST=/usr/share/zrn-xmb/installed-files
PROTON=GE-Proton11-19
PROTON_SUM=84f8a906b3bf0597489050ddc709f205ba13668debeb412e26c921675b877f9f
UMU=https://github.com/Open-Wine-Components/umu-launcher/releases/download/1.4.4

step() { printf '\n\033[1m== %s\033[0m\n' "$*"; }
stop() { echo "ztXMB: $*" >&2; exit 1; }
root() { if [ "$(id -u)" = 0 ]; then "$@"; else sudo "$@"; fi; }
have() { pkg-config --exists "$@" 2>/dev/null; }
fetch() { # URL SHA256 FILE
    if [ -f "$3" ] && echo "$2  $3" | sha256sum -c --quiet 2>/dev/null; then return; fi
    curl -fL --retry 5 --progress-bar -o "$3" "$1"
    echo "$2  $3" | sha256sum -c --quiet
}

uninstall() {
    [ -f "$LIST" ] || stop "it is not installed by this script"
    if command -v pacman >/dev/null && pacman -Q zrn-xmb >/dev/null 2>&1; then root pacman -R --noconfirm zrn-xmb; fi
    local f
    while IFS= read -r f; do
        case $f in
        *..*) ;;
        usr/?*|etc/?*) root rm -f "/${f:?}";;
        esac
    done < <(cat "$LIST")
    root rm -rf /opt/ztxmb /opt/zrn-proton /opt/zrn-emu /usr/share/zrn-xmb/assets
    root rm -f /usr/share/zrn-xmb/installed-files
    root find /usr/share/zrn-xmb /usr/share/doc/zrn-xmb /usr/share/licenses/zrn-xmb /etc/zrn-xmb -depth -type d -empty -delete 2>/dev/null || true
    echo "ztXMB is removed. Games in ~/Games and settings in ~/.config/zrn-xmb are still there."
}

# What the menu and the session start or read; the libraries come with the build.
basics() {
    step "Packages of $NAME"
    case $FAMILY in
    apt)
        export DEBIAN_FRONTEND=noninteractive
        root apt-get update -q
        root apt-get install -qy --no-install-recommends git curl ca-certificates hwdata xwayland python3 python3-pil udisks2 \
            brightnessctl pipewire wireplumber pipewire-pulse fonts-dejavu-core xdg-user-dirs libgl1-mesa-dri;;
    dnf)
        root dnf install -qy git curl hwdata util-linux xorg-x11-server-Xwayland python3 python3-pillow udisks2 brightnessctl \
            pipewire wireplumber dejavu-sans-fonts dejavu-sans-mono-fonts xdg-user-dirs mesa-dri-drivers;;
    pacman) root pacman -S --needed --noconfirm --noprogressbar git curl;;
    esac
}

build_packages() {
    step "Packages to build it"
    case $FAMILY in
    apt)
        root apt-get install -qy --no-install-recommends build-essential meson ninja-build pkg-config bison \
            libwayland-dev wayland-protocols libdrm-dev libgbm-dev libegl-dev libgles-dev libgl-dev libinput-dev \
            libudev-dev libseat-dev libxkbcommon-dev libpixman-1-dev libliftoff-dev libdisplay-info-dev liblcms2-dev libevdev-dev \
            libxcb1-dev libxcb-composite0-dev libxcb-dri3-dev libxcb-ewmh-dev libxcb-icccm4-dev libxcb-present-dev libxcb-render0-dev \
            libxcb-render-util0-dev libxcb-res0-dev libxcb-shm0-dev libxcb-xfixes0-dev libxcb-xinput-dev libxcb-xkb-dev \
            libexpat1-dev libffi-dev libxml2-dev libglib2.0-dev libpango1.0-dev libcairo2-dev librsvg2-dev libjpeg-dev \
            libfreetype-dev libfontconfig-dev libpipewire-0.3-dev libsystemd-dev qt6-base-dev;;
    dnf)
        root dnf install -qy gcc gcc-c++ meson ninja-build pkgconf-pkg-config bison hwdata-devel \
            xorg-x11-server-Xwayland-devel 'pkgconfig(wayland-server)' 'pkgconfig(wayland-client)' 'pkgconfig(wayland-egl)' \
            'pkgconfig(wayland-protocols)' 'pkgconfig(libdrm)' 'pkgconfig(gbm)' 'pkgconfig(egl)' 'pkgconfig(glesv2)' 'pkgconfig(gl)' \
            'pkgconfig(libinput)' 'pkgconfig(libudev)' 'pkgconfig(libseat)' 'pkgconfig(xkbcommon)' 'pkgconfig(pixman-1)' \
            'pkgconfig(libliftoff)' 'pkgconfig(libdisplay-info)' 'pkgconfig(lcms2)' 'pkgconfig(libevdev)' 'pkgconfig(xcb)' \
            'pkgconfig(xcb-icccm)' 'pkgconfig(xcb-ewmh)' 'pkgconfig(xcb-renderutil)' 'pkgconfig(expat)' 'pkgconfig(libffi)' \
            'pkgconfig(libxml-2.0)' 'pkgconfig(glib-2.0)' 'pkgconfig(pangocairo)' 'pkgconfig(cairo)' 'pkgconfig(librsvg-2.0)' \
            'pkgconfig(libjpeg)' 'pkgconfig(freetype2)' 'pkgconfig(fontconfig)' 'pkgconfig(libpipewire-0.3)' 'pkgconfig(libsystemd)' \
            'pkgconfig(Qt6Core)';;
    pacman) root pacman -S --needed --noconfirm --noprogressbar base-devel;;
    esac
}

extras() {
    step "More programs"
    local p more
    case $FAMILY in
    apt) more="libsdl3-0 network-manager bluez mpv imv icoutils libarchive-tools transmission-cli gamemode mesa-vulkan-drivers dolphin-emu";;
    dnf) more="SDL3 NetworkManager bluez mpv imv icoutils bsdtar transmission-cli gamemode mesa-vulkan-drivers dolphin-emu";;
    pacman) more="networkmanager bluez-utils mpv imv icoutils transmission-cli gamemode dolphin-emu xorg-xwayland";;
    esac
    # Each on its own: what a distribution does not have is left out.
    for p in $more; do
        case $FAMILY in
        apt) root apt-get install -qy --no-install-recommends "$p" >/dev/null 2>&1;;
        dnf) root dnf install -qy "$p" >/dev/null 2>&1;;
        pacman) root pacman -S --needed --noconfirm --noprogressbar "$p" >/dev/null 2>&1;;
        esac || echo "not available here: $p"
    done
}

# own NAME PKG-CONFIG-CHECK GIT TAG [MESON OPTIONS]: built only when the check fails
own() {
    local name=$1 check=$2 git=$3 tag=$4; shift 4
    if have "$check"; then echo "$name: here"; return; fi
    step "$name $tag"
    [ -d "$OWN" ] || root install -d -o "$(id -u)" -g "$(id -g)" "$OWN"
    rm -rf "${WORK:?}/${name:?}"
    git -c advice.detachedHead=false clone -q --depth 1 -b "$tag" "$git" "$WORK/$name"
    if ! { meson setup "$WORK/$name/b" "$WORK/$name" --prefix="$OWN" --libdir=lib --buildtype=release --wrap-mode=nodownload "$@" &&
            meson install -C "$WORK/$name/b"; } >"$WORK/$name.log" 2>&1; then
        tail -40 "$WORK/$name.log"
        stop "$name could not be built"
    fi
}

libraries() {
    step "Libraries"
    local f=https://gitlab.freedesktop.org
    [ ! -d "$OWN" ] || root chown -R "$(id -u):$(id -g)" "$OWN"
    export PKG_CONFIG_PATH=$OWN/lib/pkgconfig:$OWN/share/pkgconfig PATH=$OWN/bin:$PATH
    export LDFLAGS="${LDFLAGS:-} -Wl,-rpath,$OWN/lib"
    if have "wlroots-0.20 >= 0.20.1"; then echo "wlroots: here"; return; fi
    own wayland "wayland-server >= 1.24" $f/wayland/wayland.git 1.26.0 -Dtests=false -Ddocumentation=false -Ddtd_validation=false
    own wayland-protocols "wayland-protocols >= 1.47" $f/wayland/wayland-protocols.git 1.50 -Dtests=false
    own libdrm "libdrm >= 2.4.129" $f/mesa/drm.git libdrm-2.4.134 -Dtests=false -Dman-pages=disabled -Dvalgrind=disabled -Dcairo-tests=disabled
    own libxkbcommon "xkbcommon >= 1.8" https://github.com/xkbcommon/libxkbcommon.git xkbcommon-1.12.4 -Denable-docs=false \
        -Denable-tools=false -Denable-x11=false -Dxkb-config-root=/usr/share/X11/xkb
    own pixman "pixman-1 >= 0.46" $f/pixman/pixman.git pixman-0.46.4 -Dtests=disabled -Ddemos=disabled
    own libdisplay-info "libdisplay-info >= 0.2" $f/emersion/libdisplay-info.git 0.3.0
    own libliftoff "libliftoff >= 0.4" $f/emersion/libliftoff.git v0.5.0
    own seatd "libseat >= 0.2" https://git.sr.ht/~kennylevinsen/seatd 0.9.3 -Dserver=disabled -Dman-pages=disabled \
        -Dexamples=disabled -Dlibseat-logind=systemd
    own wlroots "wlroots-0.20 >= 0.20.1" $f/wlroots/wlroots.git 0.20.2 -Dexamples=false -Dxwayland=enabled \
        -Drenderers=gles2 -Dbackends=drm,libinput -Dwerror=false
}

source_code() {
    step "Source"
    local here=
    if [ -n "${BASH_SOURCE[0]:-}" ]; then here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); fi
    if [ -n "$here" ] && [ -f "$here/install/PKGBUILD" ]; then
        SRC=$here
    else
        SRC=$WORK/src
        if [ -d "$SRC/.git" ]; then git -C "$SRC" pull -q --ff-only; else git clone -q --depth 1 "$REPO" "$SRC"; fi
    fi
    VERSION=$(sed -n 's/^pkgver=//p' "$SRC/install/PKGBUILD")
    echo "$SRC, version $VERSION"
}

# The name of the finished build for this system. Relatives use the one of the system they are made from.
system() {
    case $FAMILY-${UBUNTU_CODENAME:-${DEBIAN_CODENAME:-${VERSION_CODENAME:-}}} in
    pacman-*) echo arch;;
    apt-noble) echo ubuntu-24.04;;
    apt-resolute) echo ubuntu-26.04;;
    apt-trixie) echo debian-13;;
    dnf-*) echo "fedora-$VERSION_ID";;
    *) echo "$ID-$VERSION_ID";;
    esac
}

# starts DIR: do the programs in it find their libraries here, and is it this version?
# Asked before anything of an older ztXMB is replaced.
starts() {
    local f out
    local -x LD_LIBRARY_PATH=$1/opt/ztxmb/lib
    for f in zrn-xmb-comp zrn-xmb-shell zrn-xmb-log zrn-padmap; do
        out=$(ldd "$1/usr/bin/$f" 2>&1) || { echo "$f: $out"; return 1; }
        if grep "not found" <<<"$out"; then return 1; fi
    done
    out=$("$1/usr/bin/zrn-xmb-shell" --version 2>&1) || { echo "zrn-xmb-shell: $out"; return 1; }
    [ "$out" = "zrn-xmb-shell $VERSION" ] || { echo "it is another version: $out"; return 1; }
}

# Installs the build GitHub made. Called in a condition, where set -e does nothing: each step says "or return".
finished() {
    local name url=$BIN/bin-$VERSION d=$WORK/bin commit here p
    name=$(system)
    step "Finished build of ztXMB $VERSION for $name"
    rm -rf "${d:?}"; mkdir -p "$d/root" || return 1
    curl -fsSL --retry 3 -o "$d/sums" "$url/SHA256SUMS" || { echo "There is none of this version."; return 1; }
    name=$(awk '{print $2}' "$d/sums" | grep -xE "zrn-xmb-$VERSION-$name\.(tar\.gz|pkg\.tar\.zst)") || { echo "There is none for this system."; return 1; }
    curl -fL --retry 5 --progress-bar -o "$d/$name" "$url/$name" || return 1
    (cd "$d" && grep "  $name\$" sums | sha256sum -c --quiet) || return 1
    commit=$(curl -fsSL --retry 3 "$url/COMMIT") || commit=
    here=$(git -C "$SRC" rev-parse HEAD 2>/dev/null) || here=
    if [ -n "$commit" ] && [ "$commit" != "$here" ]; then
        echo "It was made from ${commit:0:7}, this copy of the source is ${here:0:7}. --build builds this copy."
    fi
    tar -C "$d/root" -xf "$d/$name" || return 1
    if [ "$FAMILY" = pacman ]; then
        mapfile -t p < <(sed -n 's/^depend = //p' "$d/root/.PKGINFO")
        root pacman -S --needed --asdeps --noconfirm --noprogressbar "${p[@]}" || return 1
        starts "$d/root" || return 1
        root pacman -U --noconfirm --noprogressbar "$d/$name" || return 1
        root install -Dm644 /dev/null "$LIST"
        return
    fi
    mapfile -t p < "$d/root/packages"
    case $FAMILY in
    apt) root apt-get install -qy --no-install-recommends "${p[@]}" || return 1;;
    dnf) root dnf install -qy "${p[@]}" || return 1;;
    esac
    starts "$d/root" || return 1
    if [ -d "$d/root/opt/ztxmb" ]; then
        root rm -rf "$OWN" && root cp -r --no-preserve=ownership "$d/root/opt/ztxmb" "$OWN" || return 1
    fi
    put "$d/root"
}

# The script itself may come in on the standard input, so the answer is read from the terminal.
may_build() {
    local a=
    if ! { : </dev/tty; } 2>/dev/null; then stop "the finished build could not be installed; --build builds it here"; fi
    printf '\nThe finished build could not be installed. Build ztXMB on this computer? It takes some minutes. [y/N] ' >/dev/tty
    read -r a </dev/tty || true
    case $a in [yY]*) ;; *) stop "not installed";; esac
}

menu_arch() {
    step "ztXMB"
    rm -rf "${WORK:?}/pkg"
    mkdir "$WORK/pkg"
    git -C "$SRC" archive --format=tar.gz --prefix=zrn-xmb/ -o "$WORK/pkg/zrn-xmb-src.tar.gz" HEAD
    cp "$SRC/install/PKGBUILD" "$WORK/pkg/"
    (cd "$WORK/pkg" && PKGDEST=$WORK/pkg PKGEXT=.pkg.tar.zst makepkg -s --noconfirm --noprogressbar)
}

menu() {
    step "ztXMB"
    rm -rf "${WORK:?}/stage" "${WORK:?}/menu"
    local stage=$WORK/stage
    mkdir -p "$WORK/menu" "$stage"
    ln -s "$SRC" "$WORK/menu/zrn-xmb"
    meson setup "$WORK/menu/build" "$SRC" --prefix=/usr --libdir=lib --sysconfdir=/etc --buildtype=release
    ninja -C "$WORK/menu/build"
    (   # the same files as in the Arch package
        # shellcheck disable=SC1091
        source "$SRC/install/PKGBUILD"
        cd "$WORK/menu"; pkgdir=$stage; package) >/dev/null
}

# put DIR: copies the menu in DIR into the system
put() {
    local stage=$1
    (cd "$stage" && find usr etc ! -type d) > "$WORK/all" || return 1
    # Not here: the updates of the console image, and a changed configuration is kept.
    grep -vE '^usr/lib/zrn-xmb/|zrn-update\.service$' "$WORK/all" > "$WORK/files"
    if [ -e /etc/zrn-xmb/comp.conf ]; then grep -vx etc/zrn-xmb/comp.conf "$WORK/files" > "$WORK/put"; else cp "$WORK/files" "$WORK/put"; fi
    tar -C "$stage" -cf - --owner=0 --group=0 -T "$WORK/put" | root tar -C / -xf - --no-overwrite-dir || return 1
    root install -Dm644 "$WORK/files" "$LIST"
}

build() {
    build_packages
    if [ "$FAMILY" = pacman ]; then menu_arch; else libraries; menu; fi
}

# pack DIR: the finished build for the release
pack() {
    local f name
    name=zrn-xmb-$VERSION-$(system)
    if [ "$FAMILY" = pacman ]; then cp "$WORK/pkg/zrn-xmb-$VERSION"-*.pkg.tar.zst "$1/$name.pkg.tar.zst"; return; fi
    # The packages the libraries are from, by the names they have in this distribution.
    { find "$WORK/stage/usr/bin" "$OWN/lib" -type f -exec ldd {} + 2>/dev/null || true; } | awk '$2 == "=>" && $3 ~ "^/" {print $3}' | sort -u |
        while IFS= read -r f; do
            case $f in "$OWN"/*) continue;; esac
            case $FAMILY in
            apt) dpkg -S "$f" 2>/dev/null || dpkg -S "$(readlink -f "$f")" 2>/dev/null || dpkg -S "/usr$f";;
            dnf) rpm -qf --qf '%{NAME}\n' "$f";;
            esac
        done | sed 's/:.*//' | sort -u > "$WORK/stage/packages"
    [ -s "$WORK/stage/packages" ] || stop "the packages of the libraries were not found"
    if [ -d "$OWN" ]; then mkdir -p "$WORK/stage/opt"; cp -r "$OWN" "$WORK/stage/opt/ztxmb"; fi
    tar -C "$WORK/stage" --owner=0 --group=0 -czf "$1/$name.tar.gz" .
}

pictures() {
    if [ ! -d "$SRC/assets-extracted" ]; then echo "No pictures and sounds in this copy: the menu uses its own."; return; fi
    root rm -rf /usr/share/zrn-xmb/assets
    root cp -r --no-preserve=ownership "$SRC/assets-extracted" /usr/share/zrn-xmb/assets
    root chmod -R u=rwX,go=rX /usr/share/zrn-xmb/assets
}

umu() {
    if command -v umu-run >/dev/null; then return; fi
    local d=$WORK/umu n='' a='' b=''
    mkdir -p "$d"
    if [ "$FAMILY" = pacman ] && root pacman -S --needed --noconfirm --noprogressbar umu-launcher >/dev/null 2>&1; then return; fi
    case $ID-$VERSION_ID in
    ubuntu-24.04) n=ubuntu-noble a=86b7a234f77fbcd13699654656192a12ed3852ec2bcc721506ae4f91436b3793 b=8d11aa5bf0edaa988a4cbb04a1414a3d2249128913e6130e6a2a8528c9ef31b1;;
    ubuntu-26.04) n=ubuntu-resolute a=5ec92ee8b2f3066d927d573cb485759dd96c3bdf73d25b0a39ec110fb974b502 b=8d11aa5bf0edaa988a4cbb04a1414a3d2249128913e6130e6a2a8528c9ef31b1;;
    debian-13) n=debian-13 a=602c4ac7210a54b835530f927b10c2781e51e294b1cf46448006e48fae66f232 b=11a22c8125787e861355bf93953783f61420840fae6e9c0fd43c28dc01e0a947;;
    esac
    if [ -n "$n" ]; then
        fetch "$UMU/python3-umu-launcher_1.4.4-1_amd64_$n.deb" $a "$d/python3-umu-launcher.deb"
        fetch "$UMU/umu-launcher_1.4.4-1_all_$n.deb" $b "$d/umu-launcher.deb"
        chmod 755 "$d"
        if root apt-get install -qy --no-install-recommends "$d/python3-umu-launcher.deb" "$d/umu-launcher.deb"; then return; fi
    fi
    fetch "$UMU/umu-launcher-1.4.4-zipapp.tar" eb590691841f7fad3fc3ad8fd5db4ccb87849fe7948e62b28ece7a4ee48cc851 "$d/umu.tar"
    tar -xf "$d/umu.tar" -C "$d"
    root install -m755 "$(find "$d" -name umu-run -type f | head -1)" /usr/local/bin/umu-run
    echo usr/local/bin/umu-run | root tee -a "$LIST" >/dev/null
}

games() {
    step "Proton"
    # Many Windows games are 32-bit programs: they need the 32-bit graphics drivers.
    case $FAMILY in
    apt)
        root dpkg --add-architecture i386; root apt-get update -q >/dev/null
        root apt-get install -qy --no-install-recommends libgl1-mesa-dri:i386 libglx-mesa0:i386 mesa-vulkan-drivers:i386 >/dev/null ||
            echo "The 32-bit graphics drivers could not be installed.";;
    dnf) root dnf install -qy mesa-dri-drivers.i686 mesa-vulkan-drivers.i686 >/dev/null || echo "The 32-bit graphics drivers could not be installed.";;
    esac
    umu
    if [ ! -f "/opt/zrn-proton/$PROTON/proton" ]; then
        fetch "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$PROTON/$PROTON-x86_64.tar.gz" $PROTON_SUM "$WORK/proton.tar.gz"
        root mkdir -p "/opt/zrn-proton/$PROTON"
        root tar -xzf "$WORK/proton.tar.gz" -C "/opt/zrn-proton/$PROTON" --strip-components=1 --no-same-owner
        rm -f "$WORK/proton.tar.gz"
    fi
    step "RPCS3, PCSX2, DuckStation"
    mkdir -p "$WORK/emu"
    bash "$SRC/games/fetch-emulators.sh" "$WORK/emu" || echo "One of them could not be downloaded; the others are installed."
    local f n
    for f in "$WORK"/emu/*.AppImage; do
        [ -f "$f" ] || continue
        n=${f##*/}
        root bash "$SRC/games/install-emulators.sh" "$WORK/emu" "${n%%-*}"
    done
    mkdir -p "$HOME"/Games/{PS3,PS2,PS1,GameCube,Wii,Windows,BIOS}
}

main() {
    [ "$(uname -m)" = x86_64 ] || stop "this needs a 64-bit PC (x86_64)"
    [ -r /etc/os-release ] || stop "this is not a Linux distribution I know"
    # shellcheck disable=SC1091
    . /etc/os-release
    NAME=${PRETTY_NAME:-$ID} VERSION_ID=${VERSION_ID:-}
    local with_games=1 build='' pack='' need=8 free
    while [ $# -gt 0 ]; do
        case $1 in
        --no-games) with_games='' need=2;;
        --build) build=1;;
        --pack) pack=$(cd "${2:?--pack needs a folder}" && pwd) need=2; shift;;
        --uninstall) uninstall; exit;;
        *) stop "unknown option $1";;
        esac
        shift
    done
    [ "$(id -u)" != 0 ] || stop "start it as your own user; it asks for the password when it needs it"
    if command -v pacman >/dev/null; then FAMILY=pacman
    elif command -v apt-get >/dev/null; then FAMILY=apt
    elif command -v dnf >/dev/null; then FAMILY=dnf
    else stop "$NAME is not supported; it works with Arch, Debian, Ubuntu, Fedora and their relatives"; fi
    mkdir -p "$WORK"
    free=$(df -Pk "$WORK" | awk 'NR==2{print int($4 / 1048576)}')
    [ "$free" -ge $need ] || stop "$need GB of free space are needed in $WORK, there are $free"
    basics
    source_code
    if [ -n "$pack" ]; then build; pack "$pack"; exit; fi
    if [ -n "$build" ] || ! finished; then
        [ -n "$build" ] || may_build
        build
        if [ $FAMILY = pacman ]; then
            root pacman -U --noconfirm --noprogressbar "$WORK/pkg/zrn-xmb-$VERSION"-*.pkg.tar.zst
            root install -Dm644 /dev/null "$LIST"
        else
            put "$WORK/stage"
        fi
    fi
    extras
    if [ $FAMILY != pacman ]; then
        [ ! -d "$OWN" ] || root chown -R 0:0 "$OWN"
        if command -v restorecon >/dev/null; then root restorecon -R "$OWN" /usr/share/zrn-xmb /usr/bin >/dev/null 2>&1 || true; fi
    fi
    pictures
    [ -z "$with_games" ] || games
    root udevadm control --reload >/dev/null 2>&1 || true
    root modprobe uinput >/dev/null 2>&1 || true
    step "ztXMB is installed"
    echo "Log out, choose XMB on the login screen (the gear or session menu), and log in."
}

main "$@"
