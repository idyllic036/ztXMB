#!/bin/bash
# Packs the last commit (never uncommitted work or the git-ignored Sony assets).
set -euo pipefail
cd "$(dirname "$0")/.."; O=${1:?output dir}
git archive --format=tar.gz --prefix=zrn-xmb/ -o "$O/zrn-xmb-src.tar.gz" "${2:-HEAD}"
