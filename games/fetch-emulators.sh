#!/bin/bash
# Download the pinned emulators into DIR, resumable, two at a time.
#   fetch-emulators.sh DIR
set -euo pipefail
dir=${1:?usage: fetch-emulators.sh DIR}
lock=$(cd "$(dirname "$0")" && pwd)/emulators.lock
mkdir -p "$dir"
sha() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
one() {
    local name=$1 ver=$2 size=$3 sum=$4 url=$5 out="$dir/$1-$2.AppImage" have
    if [ -f "$out" ] && [ "$(sha "$out")" = "$sum" ]; then echo "ok $name $ver"; return; fi
    for _ in $(seq 60); do
        have=$(wc -c < "$out.part" 2>/dev/null || echo 0)
        [ "$have" -ge "$size" ] && break
        curl -fsSL --http1.1 --connect-timeout 20 --speed-time 40 --speed-limit 500 -C - -o "$out.part" "$url" || sleep 5
    done
    if [ "$(sha "$out.part")" != "$sum" ]; then
        echo "BAD CHECKSUM $name $ver ($out.part)" >&2; return 1
    fi
    chmod 644 "$out.part"; mv "$out.part" "$out"; echo "ok $name $ver"
}
fail=0 pids=()
while read -r name ver size sum url; do
    case $name in ''|\#*) continue;; esac
    if [ ${#pids[@]} -ge 2 ]; then wait "${pids[0]}" || fail=1; pids=("${pids[@]:1}"); fi
    one "$name" "$ver" "$size" "$sum" "$url" & pids+=($!)
done < "$lock"
for p in "${pids[@]}"; do wait "$p" || fail=1; done
[ $fail = 0 ] && echo EMULATORS-FETCHED
exit $fail
