#!/bin/bash
# Packs the tracked and new source files (never the git-ignored Sony assets).
set -euo pipefail
cd "$(dirname "$0")/.."; O=${1:?output dir}
L=$(mktemp); git ls-files -co --exclude-standard | grep -v '^install/.*secret' > "$L"
COPYFILE_DISABLE=1 tar -czf "$O/zrn-xmb-src.tar.gz" -s '|^|zrn-xmb/|' -T "$L" 2>/dev/null || tar -czf "$O/zrn-xmb-src.tar.gz" --transform 's|^|zrn-xmb/|' -T "$L"
rm -f "$L"
