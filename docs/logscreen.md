# zrn-xmb-log: the log screen

With a TV connected, the laptop's own panel shows the journal as text. C11,
`src/logscreen/` (the program) and `src/comp/lease.c` (the compositor's part).
The specification is "Log screen" in CONTRACT.md.

    zrn-xmb-log --lease-fd N            started by zrn-xmb-comp, not by hand
    zrn-xmb-log --restore-backlight     puts back a brightness left over
    zrn-xmb-log --render F.ppm WxH      draws "PRIORITY SOURCE TEXT" lines from stdin

## How it works
1. The compositor uses the external display and leases the panel's connector
   (`wlr_drm_create_lease`: connector, CRTC, primary and cursor plane).
2. The program gets the lease as a file descriptor, makes one dumb buffer, sets
   the panel's preferred size at the lowest rate from 48 Hz up, and writes glyphs
   into that buffer. No GL, GBM, EGL, Vulkan or Wayland. Atomic KMS, or the
   legacy calls where atomic does not work.
3. Only cells that changed are written; drivers that need it are told which
   (`DirtyFB`).
4. TV unplugged: SIGTERM, the program puts the brightness back and exits, the
   lease ends, the menu moves to the panel. After 1.5 s it is killed and the
   lease is revoked.

The compositor waits through its event loop. Only at the end of the session does
it block, for at most 1.5 s.

## Settings
`$XDG_CONFIG_HOME/zrn-xmb/logscreen.conf`, applied at once. A missing file or a
bad value means the default.

| Key | Values | Default |
|---|---|---|
| `enabled` | `true`, `false` (also on/off, yes/no, 1/0) | `true` |
| `brightness` | 1 to 100, percent | 30 |
| `detail` | `normal`, `detailed` | `normal` |

`enabled = false`: CRTC off, backlight 0, journal closed; the lease stays.

## What is shown
| Identifier | normal | detailed |
|---|---|---|
| `zrn-*` | up to info | also debug |
| everything else, kernel included | up to warning | the same |
| rows per message | 10 | 30 |

`zrn-app-NAME` appears as `NAME`. Colours: red error, yellow warning, white
notice, grey info, dark grey debug. It starts with the last screenful of this
boot. Standard output through `systemd-cat` has priority info, whatever the text
says, so a program's own "error" lines are grey.

- At most ten updates a second. More than a screenful between two updates: the
  newest lines and "too fast: N lines left out", then one update a second.
  If reading takes over 25 ms, it jumps to the end of the journal; the line then
  counts journal entries, including ones that would not have been shown.
- Escape sequences, control and direction characters are removed, bad UTF-8
  becomes U+FFFD, a message is cut after 4096 characters.
- Font: DejaVu Sans Mono, else Liberation Mono, Noto Sans Mono, any monospace;
  16x32 pixels at 1080 lines. Characters it lacks (Japanese, emoji) are boxes.
- Without group `systemd-journal`, `wheel` or `adm` only the user's own messages
  are readable; the screen says so once.

## Backlight
Set with logind's `Session.SetBrightness`, no root. Which device: `firmware`
(`nvidia_wmi_ec_backlight` before others), then `platform`, then a `raw` one that
belongs to this connector or to this GPU itself (`nvidia_0`). A monitor's DDC/CI
device is never used.

logind refuses while the session is not in the foreground. Ctrl+Alt+Fn therefore
first ends the lease, then switches. After a switch from outside (`chvt`,
`loginctl activate`) the other VT keeps the log's brightness.

## Files in $XDG_RUNTIME_DIR
| File | Meaning |
|---|---|
| `zrn-xmb-log.state` | exists while the log screen is in use, also with `enabled = false`; `connector=`, `backlight=` (empty: none found) |
| `zrn-xmb-log.backlight` | device and value from before; stays after a crash, and then the compositor calls `--restore-backlight` once the panel shows the menu |

## If it does not work
The compositor's log has "log screen: ..." lines (`journalctl -b -t zrn-xmb`).
- `no lease, the panel stays dark`: the driver refused. The session goes on.
- `Failed to terminate lease: No such file or directory` (wlroots): normal; the
  kernel had ended it already when the program exited.
- `failure N, again in ...`: 1 s, 2 s, ... 64 s, then it waits until a display is
  plugged in. One minute of life resets the count.

## wlroots 0.20.2
Read in its source, and the reason for the order of things in lease.c:
- The search for a free CRTC does not look at leases, so an output that is
  switched on could get the leased one. The compositor therefore ends the lease
  before it switches any output on (a second TV, waking up) and leases again
  afterwards: the panel goes dark for a moment.
- After a hotplug event during a lease the leased connector is announced as a new
  output. The compositor leaves it alone.
- A lease can only be ended by the DRM master, so not from another VT. There the
  program exits, and the compositor tidies up on return.

## Tests
    meson test logscreen outpolicy                         plain parts
    ONLY=13 python3 src/comp/test/run_tests.py BUILD WORK  lease logic, headless
    src/logscreen/vm-test.sh BUILD WORK                    real leases, in a VM (2 to 3 minutes)

The VM (QEMU's virtio-gpu with two connectors) uses the machine's own `/usr`
read-only and writes only to WORK. It covers plugging, crash and hang of the
program, VT switches, a rehearsed suspend, bursts and the settings; not NVIDIA's
driver and not a backlight.

`ZRN_XMB_TEST_INTERNAL=Virtual-1` makes the compositor treat that connector as
the internal panel; for tests only.
