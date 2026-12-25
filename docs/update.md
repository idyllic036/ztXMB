# System update
Put `PKGBUILD`, `zrn-xmb-src.tar.gz` (install/make-dist.sh), `try.tar` and `sums` (sha256sum of the
three) into `/var/cache/zrn-update`; optional other packages as `tx-*.pkg.tar.zst` with `sums.tx`.
At the next start `zrn-update.service` runs `/usr/lib/zrn-xmb/zrn-update` in the background. The menu
starts as always, then shows the update with a progress bar (src/shell/update.c reads
`/run/zrn-update.json`: `{"state": "run|done|failed", "part": 0..1}`), and the session restarts.

- The version has to build and to draw its menu offscreen (`try/` in try.tar: stand-ins for the
  tools and `script`), otherwise the old one stays. Log: `/var/log/zrn-update.log`, pictures:
  `/var/log/zrn-update-try`.
- The power button does nothing meanwhile. After a hard power-off it starts again next time, three
  times at most.
- `zrn-update text` shows the same as text on tty1, before the menu starts.
