# zrn-xmb: shared contract

An XMB-style (PS3 XrossMediaBar) session for Arch Linux, in C11. No existing DE
or third-party shell. Target: ASUS TUF A15 FA506NCR, Ryzen 7 7435HS (no iGPU),
RTX 3050 Mobile (nvidia-open), 1920x1080@144 internal panel, optional HDMI TV.

## Design rule (user decision, 2026-12-23): 1:1
The UI must match the PS3 XMB one to one: layout, sizes, spacing, type, icons,
glow, motion, timing, sounds, wave. The extracted resources and the measured
values in docs/xmb-spec.md decide; taste does not. Where nothing is measured,
use the closest published reference and list the value in docs/shell.md as
"not confirmed".
Everything the PS3 did not have (Proton, emulators, keyboard-as-gamepad,
Bluetooth, brightness...) uses only patterns the PS3 has: the settings list
with its value column, the right-side option panel, the full-screen dialog
with X Enter / O Back hints, the button-assignment screen, the progress screen,
the on-screen messages. Same fonts, wording style, icon style and sounds. No
new widgets, no toolkit windows, no web-style cards.

## Programs
| Program | Dir | Role |
|---|---|---|
| `zrn-xmb-comp` | src/comp | wlroots 0.20 compositor (wlr_scene, xdg-shell, layer-shell, Xwayland, input, outputs) |
| `zrn-xmb-shell` | src/shell | Wayland client: EGL + GLES2 + FreeType; draws the wave and the cross menu |
| `zrn-xmb-extract` | tools | Python 3; turns the user's own PS3UPDAT.PUP into a local asset directory |

## Ownership (edit only your own paths)
- firmware agent: tools/, docs/xmb-spec.md, docs/firmware-notes.md
- compositor agent: src/comp/, protocol/, docs/compositor.md
- shell agent: src/shell/, docs/shell.md
- games agent: src/padmap/, games/, docs/games.md
- lead: everything else (top-level meson.build, install/, this file).
  Each src dir has its own meson.build, reached by `subdir()`.

## Interface: compositor <-> shell
- Compositor starts the shell (`-s CMD`, default `zrn-xmb-shell`), restarts it
  if it crashes (with backoff), and sets WAYLAND_DISPLAY.
- The shell makes one wlr-layer-shell surface per output, namespace
  `zrn-xmb`, anchored to all edges, exclusive zone -1.
  - No app open: layer BACKGROUND, keyboard interactivity EXCLUSIVE.
  - App open and menu summoned: layer OVERLAY, keyboard EXCLUSIVE, drawn
    translucent over the app.
  - App open and menu hidden: layer BACKGROUND, keyboard NONE.
- Private protocol `protocol/zrn-xmb-v1.xml`, global `zrn_xmb_manager_v1`, v1:
  - request `close_active()`: ask the focused app to close
  - request `focus_app()`: give focus back to the app
  - request `quit_session()`: end the session
  - event `menu_toggle()`: Super key tapped alone, or gamepad Guide button
  - event `app_state(uint running, string app_id, string title)`: sent on bind
    and on every change; running = number of mapped toplevels
- Toplevels are fullscreen by default; dialogs (with a parent) are centred.
- The shell launches apps itself (double fork, setsid) from .desktop files.
- Gamepad: the shell reads evdev directly for navigation; the compositor only
  watches BTN_MODE.

## Displays (user decision, 2026-12-23)
- If any external display is connected, use only external ones: never enable
  the internal panel (eDP/LVDS/DSI), not even for one frame at start. When the
  last external display goes away, enable the internal one, and move windows
  over; when one comes back, switch again.
- Per-display mode table, matched on EDID make + model. Built in:
  the user's Panasonic TV, EDID make `MEI`, product 0xa296, name
  `Panasonic-TV`, -> 1366x768@59.79 scale 1. Its EDID prefers 1280x720@50 and
  also lists 1920x1080, but the panel is 1366x768, so anything else is
  rescaled. If the mode is missing from the list, set it as a custom mode;
  then fall back to 1280x720@60, then to the preferred mode.
- The internal panel is CMN 0x1521 (N156HRA-EA1), 1920x1080@144.
- Everything must be laid out properly at 1366x768.

## Log screen (user decision, 2026-12-23)
With an external display AND the internal panel connected, the menu and games
stay on the external one (the Panasonic TV on the user's desk) and the internal
panel shows a text log, like a text console. This replaces "never enable the
internal panel" above only in so far as the log program may light it.
- `zrn-xmb-comp` still never enables, renders to or places windows on the
  panel. It leases the panel's connector (`wlr_drm_create_lease`) and starts
  `zrn-xmb-log`, passing the lease as a file descriptor (`--lease-fd N`). Last
  external display gone: end the lease, wait for it, then use the panel for the
  menu as before. External one back: lease again. A lease that fails is logged
  and leaves the panel dark; it must never harm the session. The program is
  restarted with growing pauses if it dies. No lease with only one display.
- `zrn-xmb-log`: plain KMS with dumb buffers, text drawn by the CPU. No GL, GBM,
  EGL, Vulkan or Wayland. Redraws only when there is something new, at most 10
  times a second, and asleep otherwise. Bursts are thinned with a line saying
  how many lines were left out. Low CPU and I/O priority: a game must not notice.
- Content: follows the journal: time, source, text; colour by priority. The
  session (compositor, shell), every program started from the menu, emulators,
  umu/Proton, padmap, zrn-power, and kernel and system messages from warning up.
- Every program started from the menu writes to the journal under its own
  identifier (`systemd-cat -t zrn-app-NAME` or the same by library). `zrn-games`
  does this for games and also follows an emulator's own log file if it does not
  write to stdout. Detailed Proton/Wine logs cost speed: off unless chosen.
- Settings file `$XDG_CONFIG_HOME/zrn-xmb/logscreen.conf`, written by the shell,
  watched by the program (changes apply at once): `enabled = true`,
  `brightness = 30` (percent, 1 to 100), `detail = normal|detailed`.
  `enabled = false` switches the panel and its backlight off completely; the
  lease stays. The panel's brightness before the change is put back when the
  panel returns to the menu.
- Shell: Settings > Display Settings > "Log Screen" (On/Off), "Log Screen
  Brightness" and "Log Detail", shown only while the log screen is in use
  (`$XDG_RUNTIME_DIR/zrn-xmb-log.state` exists). Same rows and panels as the
  other settings. The usual "Brightness" row is hidden then: it means the same
  backlight.

## Start-up (user decision, 2026-12-23)
The start should replicate the PS3: its boot chime and boot sequence, then the
wave and the menu, with its wallpapers/themes selectable in Settings. Uses the
extracted assets (`sounds/boot*.wav`, `wallpapers/*`), once per login session;
the chime can be switched off.

## Assets
Search order: `$ZRN_XMB_ASSETS`, `$XDG_DATA_HOME/zrn-xmb/assets`,
`/usr/share/zrn-xmb/assets`. Layout: `icons/*.png`, `sounds/*.wav`,
`fonts/*.ttf`, `manifest.json`.
Also `layout/*.json` (RCO object trees) and `strings/en.json`.
**The extracted XMB components are the primary look** (user decision,
2026-12-23), and behaviour is ported from what the XMB modules do. The shell
must still work without them, using drawn icons and a system font.
Nothing extracted from Sony firmware, and no key material, goes into git.

## Windows games
`/usr/bin/zrn-proton` (install/zrn-proton, lead) runs games with umu-launcher
and GE-Proton, no Steam: `run EXE [args]`, `list` (JSON lines), `add`,
`remove`, `kill`, `status`.

## Drives, finding games, files (user decision, 2026-12-23)
A drive that is plugged in is mounted by itself and searched for games; the user
ticks which of them to add. There is also a file manager. All three programs
answer in JSON, one object per line, texts in English, and exit 0 if it worked;
a failed command prints `{"ok": false, "why": TEXT}`. They are never run as root.

`/usr/bin/zrn-drives` (games/zrn-drives, lead), over udisks2:
- `watch`: mounts every external drive, now and later. First line and a new one
  after every change: `{"event":"drives","drives":[DRIVE...]}`. Runs until its stdin closes.
- `list`: the same line once. `eject ID`: unmounts all of the drive, powers it off.
- `mount ID`: again after a failure.
- DRIVE: `{"id","name","path"|null,"fs","size","free","readonly":bool,"why"|null,"mounting":bool}`;
  one per file system, `id` stays the same for the same partition. `why` says why it
  is not mounted, or why it is read-only.
- Internal disks (macOS!), EFI and recovery partitions are never listed or mounted.

`zrn-games`, new:
- `scan PATH`: searches a folder or drive. Lines while it runs:
  `{"event":"progress","folders":N,"found":N}` about 4 times a second,
  `{"event":"game","path","name","system","size","sure":bool,"why","added":bool,"new":bool}`,
  last `{"event":"done","games":N,"left_out":N}`. `sure`: known from the index or by
  the disc itself: ticked at first. Not sure: listed, not ticked. `new`: never offered
  before. SIGTERM ends it.
- `choose`: reads `{"path","name","add":bool}` lines from stdin until its end; adds
  or removes, remembers all of them as offered. Answers `{"ok":true,"added":N,"removed":N}`.
  Nothing on the drive is ever changed.
- `list` has `"drive"`, the name of the external drive, or null, and `"drive_id"`, the `id` that
  `zrn-drives` gives it. The game is bound to the id: the drive may be renamed (games/zrn_media.py). A game on a drive that is not
  connected stays in the list with `away` true, `ready` false and `why` "Connect the drive ...".
  The shell shows it as searching for 15 s after its start and while the drive is mounted, then
  with a faint icon. Started anyway, it waits for the drive (circle cancels) and starts by itself.

`/usr/bin/zrn-files` (games/zrn-files, lead):
- `copy DEST SRC...`, `move DEST SRC...`, `delete SRC...`: lines
  `{"event":"progress","done":BYTES,"total":BYTES,"name":NAME}` about 4 times a second,
  last `{"ok":true}` or `{"ok":false,"why"}`. SIGTERM cancels: the file being written is
  removed, and a move leaves the originals not yet moved. A name that exists already gets " (2)".
- `rename SRC NAME`, `mkdir DIR NAME`: `{"ok":true,"path":NEW}`.
- `delete` is final; the shell asks first. Drive roots, the home folder itself, and all outside
  the home folder and mounted external drives are refused.

Shell:
- Connected drives are items "USB Device (NAME)" in Photo, Music, Video and Game, as on
  the PS3. Triangle: Search for Games, Remove Device (eject), Information.
- A new drive is searched in the background. Games never offered before: an on-screen
  message, and, only if the menu is in front and nothing else is open, the selection
  screen: the PS3's "Copy Multiple" list with check marks, Select All / Clear All and OK;
  sure ones ticked. Never over a running game.
- "File Manager" in the Game column, where the PS3 has its Memory Card Utility:
  home folder and drives, every file type; Triangle: Copy, Move, Rename, Delete, Copy
  Multiple, Delete Multiple, Create New Folder, Sort By, Information. Copying shows the
  PS3's progress screen and can be cancelled.

## Emulators and keyboard-as-gamepad (user decision, 2026-12-23)
Systems: PS3 (RPCS3), PS2 (PCSX2), PS1 (DuckStation), GameCube/Wii (Dolphin).
`/usr/bin/zrn-games` (games/zrn-games) is what the shell uses for ALL games; it
wraps `zrn-proton` for Windows:
- `list`: JSON lines {"id","name","system":"ps3|ps2|ps1|gc|wii|windows",
  "path","icon"|null,"profile","ready":bool,"why":string|null}
- `run ID`: starts the game with its key profile; stays until it ends
- `kill ID`, `add PATH [NAME]`, `remove ID`
- `programs ID`: JSON lines {"path","name","chosen":bool}, every .exe in the folder of a
  Windows game; `program ID PATH`: start this one from now on. ID, profile and prefix stay.
- `systems`: JSON lines {"system","name","installed","ready","why","folder"}
- `open SYSTEM`: starts the emulator's own window (settings)
- `setup SYSTEM [FILE]`: e.g. install PS3 firmware from a PUP, or a BIOS file
Folders: ~/Games/{PS3,PS2,PS1,GameCube,Wii,Windows}, BIOS files in ~/Games/BIOS.

`zrn-padmap` (src/padmap, C) is a virtual gamepad (uinput) driven by the
keyboard, with profiles made of actions. Default racing profile: W throttle,
S brake/reverse, A/D steer, Left Shift nitrous, Space handbrake; for NFS Most
Wanted also Up = gear up, Down = gear down. Everything can be changed per game.
- `zrn-padmap profiles | show P | actions` (JSON); `set P ACTION KEY`;
  `reset P`; `copy P NEW`; `assign GAME_ID P`; `capture` (prints the next key)
- `zrn-padmap run P -- CMD...`: active while CMD runs
- `zrn-padmap pause | resume`: the shell calls these when the menu opens and
  closes over a game, so the keyboard is a keyboard again in the menu
Super, Alt+F4, Ctrl+Alt+Fn and media keys always reach the compositor.

## Charger guard (user decision, 2026-12-23)
`zrn-power` (power/, lead) lowers CPU and GPU clock limits when the weak
charger cuts out repeatedly; automatic, manual and off. See its docstring.

## Building
Source of truth is ~/zrn-xmb on the Mac. Build on the Linux laptop
(192.168.8.102) in ~/zrn-xmb-build/<agent>/, synced with rsync. Leave
everything else on that machine alone: no sudo, no package installs, no
service changes. It is somebody's daily machine with ~7 GB RAM available: at
most `ninja -j3`, and stop what you start.
