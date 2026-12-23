#!/bin/bash
# macOS: writes the finished Arch image to the blank 128 GB NVMe. Run with sudo.
#   write-disk.sh IMAGE SHA256
# Finds the disk by model and size, never by number, and stops unless it is
# still empty: disk numbers change between restarts.
set -euo pipefail
IMG=$1; SUM=$2; MODEL="OSCOO PCIe 128GB"; SIZE=128035676160
[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
found=()
for d in $(diskutil list internal physical | sed -n 's|^/dev/\(disk[0-9]*\) .*|\1|p'); do
  i=$(diskutil info "$d")
  grep -q "Media Name: *$MODEL" <<<"$i" && grep -q "($SIZE Bytes)" <<<"$i" && found+=("$d")
done
[ ${#found[@]} = 1 ] || { echo "expected one $MODEL, found ${#found[@]}"; exit 1; }
D=${found[0]}
root=$(diskutil info / | sed -n 's/.*Part of Whole: *//p'); store=$(diskutil list "$root" | sed -n 's/.*Physical Store \(disk[0-9]*\)s.*/\1/p')
[ "$D" != "$store" ] && [ -n "$store" ] || { echo "refusing: macOS disk"; exit 1; }
[ "$(diskutil list "$D" | grep -cE "^ +[1-9][0-9]*:")" = 0 ] || { echo "refusing: $D has partitions"; exit 1; }
echo "target: $D ($MODEL); macOS is on $store"
echo "$SUM  $IMG" | shasum -a 256 -c -
/usr/bin/python3 -I - "$IMG" "/dev/r$D" <<'P'
import os,sys,hashlib
img,dev=sys.argv[1:]; C=4<<20; z=bytes(C)
i=os.open(img,os.O_RDONLY); o=os.open(dev,os.O_RDWR); n=os.fstat(i).st_size
assert n%C==0
w=0
for off in range(0,n,C):
    b=os.pread(i,C,off)
    # The disk is only known blank by sampling, so zero blocks are checked too.
    if b==z and os.pread(o,C,off)==z: continue
    assert os.pwrite(o,b,off)==C; w+=C
os.fsync(o)
bad=sum(os.pread(o,C,off)!=os.pread(i,C,off) for off in range(0,n,C))
print("written MiB",w>>20,"differing blocks after read-back",bad); sys.exit(bool(bad))
P
diskutil list "$D"
