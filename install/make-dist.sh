#!/bin/bash
# Packs the committed files only (never the git-ignored Sony assets).
set -euo pipefail
cd "$(dirname "$0")/.."; O=${1:?output dir}
L=$(mktemp); git ls-files -c > "$L"
COPYFILE_DISABLE=1 tar -czf "$O/zrn-xmb-src.tar.gz" -s '|^|zrn-xmb/|' -T "$L" 2>/dev/null || tar -czf "$O/zrn-xmb-src.tar.gz" --transform 's|^|zrn-xmb/|' -T "$L"
rm -f "$L"
