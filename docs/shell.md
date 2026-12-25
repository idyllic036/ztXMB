# zrn-xmb-shell

The menu of the zrn-xmb session: a Wayland client in C (gnu11), `src/shell/`.
It uses wayland-client, wlr-layer-shell, EGL and OpenGL 4.2 core, or OpenGL ES 2
where that is missing (`ZRN_XMB_GLES=1` forces it). `ZRN_XMB_WAVE=original` or
`simple` forces one of the two backgrounds. There is no UI toolkit; GLib is the main loop, Pango/cairo lay out text (on FreeType and
HarfBuzz), librsvg and libjpeg read pictures, PipeWire plays sound.

    zrn-xmb-shell [--assets DIR|none] [--boot|--no-boot] [--dry-run] [--time "YYYY-MM-DD HH:MM"] [--run-tools]

`--dry-run` prints commands that would change something instead of running them;
with `--run-tools` zrn-drives, zrn-games and zrn-files run all the same (for tests).
The start-up sequence plays once per login (`$XDG_RUNTIME_DIR/zrn-xmb-booted`);
input is ignored until the menu appears, as on the PS3. On other layer-shell compositors the menu works too, without
menu-over-app and "Quit Game".

## Controls
| | Keyboard | Gamepad | Mouse |
|---|---|---|---|
| move | arrows, Page Up/Down | d-pad, left stick | wheel, click |
| confirm | Enter, Space (not on a Windows game) | A / cross | left click |
| back | Esc, Backspace | B / circle | side button |
| options | Menu, Tab | Y / triangle | right click |
| choose the program of a Windows game | Space | X / square | |
| menu over an app | Super (compositor) | Guide | |

In the text entry a keyboard types; on a gamepad square deletes, triangle is a
space, L1/R1 move the cursor and Start is OK. In a list with check marks right
goes to OK, left back to the rows.

## Drives, games on them, files
`drives.c` keeps `zrn-drives watch` running and starts it again after 1 to 60 s.
`gamescan.c` searches a new drive in the background; what it found is told, and the
list opened, only after the start-up sequence. Ticked at first: games already added,
and sure ones never offered before; a sure one that was declined is not ticked again.
`files.c` is the file manager. Deleting always asks. On a read-only drive only Copy,
Copy Multiple, Sort By and Information are offered. Hidden files are left out, and a
folder shows at most 5000 entries.

## Settings file
`~/.config/zrn-xmb/shell.conf`, group `[shell]`. The menu writes the first block.

| Key | Meaning |
|---|---|
| `colour`, `background` | set in Theme Settings; `background` may be a picture's path |
| `sounds` | key tones, 1 or 0 |
| `boot_sound` | start-up and game start: 1 standard, 2 the first system's chime, 0 off |
| `date_format`, `clock_24h` | set in Date and Time Settings |
| `overscan` | percent of margin on each side, 0 to 5 in the menu |
| `boot_delay` | seconds of black before the start-up sequence, 0 to 10; without it 3 on HDMI, DP, DVI and VGA, 0 on a laptop's panel |
| `output` | connector for the menu, e.g. `HDMI-A-1`; others show the background |
| `font`, `icon_theme`, `terminal` | override what is found |
| `photo_command`, `music_command`, `video_command` | default imv (else mpv), mpv, mpv |

The file is appended as the last argument; nothing goes through a shell.

Display Settings also writes `logscreen.conf` next to it (see "Log screen" in
CONTRACT.md). Its rows show only while `$XDG_RUNTIME_DIR/zrn-xmb-log.state`
exists; the usual Brightness row is hidden then.

Applications and media players write to the journal as `zrn-app-NAME`, NAME being
their name in `[a-z0-9-]`, at most 40 characters: `journalctl -t zrn-app-firefox`.
Without a journal their output stays where the shell's goes. `zrn-games` names
the logs of games itself.

## Source files
| File | What |
|---|---|
| main.c, wl.c, offscreen.c | options; Wayland, input, outputs; PNG rendering |
| scene.c, boot.c, gameboot.c | one frame; start-up; start of a game |
| wave.c, wave_scene.cpp, wave_programs.cpp, wave-original/, ribbon.c | background; the original's scene (C++20, Qt Core); its shader cache; simple stand-in |
| ui.c, ui_draw.c, anim.h, metrics.h | menu state; drawing; motion; every measure in one table |
| gfx.c, text.c, images.c, icons.c, icontheme.c | drawing, own fallback icons, themes |
| apps.c, media.c, games.c, running.c, users.c, status.c | contents of the columns |
| settings.c, set_*.c, padmap.c | Settings |
| drives.c, gamescan.c, files.c | drives; search for games; file manager |
| pages.c, pages_draw.c | list with check marks, progress, text entry |
| audio.c, gamepad.c, util.c, stream.c | sound, evdev, processes, JSON, config, assets |

`layout/shell-metrics.json` in the asset directory may override any name from
`metrics.h`. Every external command runs asynchronously with a time limit.

## Tests (Linux; none of them touches the running session)
    zrn-xmb-shell --assets A --render-frames 0 --out DIR --size 1366x768 \
        --time "2026-12-23 20:00" --script "wait1500,left,enter,wait800,shot:name"
    python3 src/shell/test/measure.py SHELL ASSETS WORK
    python3 src/shell/test/run_tests.py COMP_BUILD SHELL ASSETS WORK
    python3 src/shell/test/test_delay.py COMP_BUILD SHELL ASSETS WORK
    python3 src/shell/test/test_files.py SHELL ASSETS WORK [PART...]

The first implies `--dry-run`; script words are listed in `offscreen.c`.
`run_tests.py` runs the shell inside zrn-xmb-comp (headless).
`src/shell/test/stub` has stand-ins for zrn-games, zrn-power, zrn-drives and zrn-files.
On a machine with two graphics cards set `WLR_RENDER_DRM_DEVICE` to the one that
works headless (there the Intel one, renderD128).

## Background
The original's own programs, through the port
[ps3-xmb](https://github.com/Steinkoloss/ps3-xmb), commit 7f9ba1a, in
`src/shell/wave-original/`. `ORIGIN` there lists what was changed. It simulates
cloth and particles on the CPU and runs the firmware's shaders, translated to GLSL.
Its data is made from the user's own firmware and is expected in
`ASSETDIR/wave/data/{reference,shaders,cpu}`. Nothing of it is in this repository.

The month, its day and the hour choose colours and presets. Start-up lays the
presets coldboot1 and coldboot2 over the hour's, a game start gameboot2 and
gameboot3. Behind a picture, or while an app covers the menu, nothing is computed.
Without the data or OpenGL 4.2, or when only a software renderer (llvmpipe,
softpipe, swrast) is there, `ribbon.c` draws a simpler wave; the log says why.

### Until the first picture
All stays black, and neither the sequence nor its sound starts, until the scene is
ready and has been drawn once. Nearly all of that time is shader compilation. The
scene asks for about 27 programs, of which 11 are different; `wave_programs.cpp`
compiles each once, on up to four threads, and keeps the driver's results in
`$XDG_CACHE_HOME/zrn-xmb/programs.bin`. The file is bound to the driver's version
strings and to a hash of each source; when it is damaged or from another driver it
is ignored and written again. The log line is `wave: ready after N s`. On an Intel
HD 4000, with other work running: first start 3 to 4.3 s, later ones 0.3 to 0.7 s;
before, compiling took about 17 s. Pictures are bit-identical with and without the
cache.

The generated fragment programs keep the console's registers in an array behind
functions with loops and masks. `plain_registers()` writes them out as variables
before compiling, because NVIDIA's compiler (470, GT 650M) took 62 s for one of
them (`back_colours0`) as it was. All 47 are rewritten; the pictures stay
bit-identical on the HD 4000. On the GT 650M
the wave is now ready after 0.8 to 1.2 s on the first start and 0.1 s later (before:
64 s and 0.5 s plus 7 to 21 s in the first draw).
A frame takes 8 ms at 1366x768 and 13 ms at 1920x1080 there; under constant full load
that laptop's card drops to its lowest power state (P8) and needs 28 and 47 ms. The
RTX 3050 has not been measured.

## Layout
Positions, sizes and times in `metrics.h` are those of system software 4.92
(xmb-spec.md 2.1 to 2.3, 2a). `src/shell/test/metrics-2.50.json` has the values read
from a video of 2.50; as `layout/shell-metrics.json` in an asset directory it allows
laying our picture over that video. With them the text fits within about 0.4 px and
the icons within about 1 px, which checks the drawing, not the 4.92 values.

The font is SCE-PS3-RD-R-LATIN2 with the firmware's four fallbacks, else Noto Sans.
The selected title glows between 0.30 and 0.68 in a period of 1.2 s.

Game Settings has a row for the BIOS region of each system that `zrn-games bios`
lists. The menu only calls that command; it never writes games.conf.

When a game starts, `gameboot.c` plays the original timeline with its sound. The
program itself is started when the logo has left (1.8 s), because its window
would cover the logo. All systems get the same sequence. Other apps get their
name and a busy sign.

## Comparison with the original
Measured in rendered pictures by `measure.py`, 1920x1080, Settings column.
Source of every "spec" value: xmb-spec.md 2.1 to 2.3, 2a; clock: section 3.
Up to 2.5 px comes from pixel snapping, the outline threshold and the empty space
beside a letter; between Yes and No that space counts twice.

| Element (px at 1920x1080) | Spec | Ours | Difference |
|---|---|---|---|
| selected category icon, centre x | 565 | 564.5 | -0.5 |
| selected category icon, centre y | 280 | 280.1 | +0.1 |
| selected category icon, size | 159 | 157.7 | -1.3 |
| category left of it, centre x | 355 | 355.4 | +0.4 |
| category left of it, centre y | 290 | 290.4 | +0.4 |
| category left of it, size | 112 | 110.6 | -1.4 |
| category right of it, centre x | 775 | 774.5 | -0.5 |
| category right of it, centre y | 290 | 289.9 | -0.1 |
| category right of it, size | 112 | 111.5 | -0.5 |
| second category to the right, centre x | 975 | 974.6 | -0.4 |
| second category to the right, centre y | 290 | 290.0 | +0.0 |
| second category to the right, size | 112 | 111.7 | -0.3 |
| category label, middle x | 565 | 565.0 | +0.0 |
| category label, baseline y | 359 | 360.0 | +1.0 |
| selected title, left edge x | 681 | 683.0 | +2.0 |
| selected title, baseline y | 510 | 511.0 | +1.0 |
| second line, baseline y | 540 | 540.0 | +0.0 |
| row 1 below, baseline y | 685 | 686.0 | +1.0 |
| row 2 below, baseline y | 765 | 766.0 | +1.0 |
| row 3 below, baseline y | 845 | 847.0 | +2.0 |
| row 1 above, baseline y | 125 | 126.0 | +1.0 |
| row 2 above, baseline y | 45 | 46.0 | +1.0 |
| selected item icon, centre x | 565 | 565.4 | +0.4 |
| selected item icon, centre y | 505 | 504.1 | -0.9 |
| selected item icon, size | 194 | 196.1 | +2.1 |
| unselected item icon, centre x | 565 | 564.1 | -0.9 |
| unselected item icon, centre y | 120 | 120.3 | +0.3 |
| unselected item icon, size | 81 | 80.5 | -1.0 |
| category icon after entering a level, centre x | 303 | 302.5 | -0.5 |
| category icon after entering a level, centre y | 280 | 280.1 | +0.1 |
| category icon after entering a level, size | 159 | 157.7 | -1.3 |
| clock, right edge x | 1764 | 1763.0 | -1.0 |
| clock, baseline y | 116 | 117.0 | +1.0 |
| round clock, centre x | 1790 | 1790.0 | +0.0 |
| round clock, centre y | 104 | 104.0 | +0.0 |
| status plate, left line x | 1329 | 1329.0 | +0.0 |
| status plate, upper line y | 75 | 75.0 | +0.0 |
| status plate, lower line y | 132 | 132.0 | +0.0 |
| option panel, left edge of the text x | 1397 | 1395.0 | -2.2 |
| option panel, first row, middle of capitals y | 563 | 562.5 | -0.8 |
| option panel, row pitch | 47 | 46.5 | -0.1 |
| list of values, left edge of the text x | 1327 | 1327.0 | -0.2 |
| list of values, first row, middle of capitals y | 502 | 501.0 | -0.5 |
| list of values, row pitch | 47 | 46.5 | -0.1 |
| dialog, upper line, middle y | 200 | 200.0 | +0.0 |
| dialog, lower line, middle y | 880 | 880.0 | +0.0 |
| dialog, text, middle x | 960 | 960.0 | +0.0 |
| dialog, room between Yes and No | 120 | 115.0 | -5.0 |
| dialog, Yes and No, middle x | 960 | 962.5 | +2.5 |
| start-up logo, left edge x | 1138 | 1138.0 | +0.4 |
| start-up logo, right edge x | 1789 | 1790.0 | +0.7 |
| start-up logo, top y | 488 | 487.0 | -0.7 |
| start-up logo, bottom y | 635 | 635.0 | +0.2 |
| game start logo, left edge x | 411 | 411.0 | +0.0 |
| game start logo, right edge x | 1507 | 1507.0 | +0.0 |
| game start logo, top y | 520 | 520.0 | +0.0 |
| game start logo, bottom y | 559 | 559.0 | +0.0 |

largest difference 5.0 px

The table was made with the current layout. Motion uses the measured "mode 5" curve and durations; it was
checked in code, not in recorded video.

### Background, compared with the unmodified ps3-xmb preview
1366x768, 23 December 20:00, frame 600, ours on Intel HD 4000, the preview in
software: mean difference 0.20 of 255, 99.38 % of colour values within 2, 84 % of
the pixels identical, maximum 214. By eye, what differs is the place of single
sparkles; the cause is not found yet. Frames 599 and 601 fit clearly worse, so the
ribbon and the dither are in step.

### Not confirmed, or different from the original
- Particles below 1080 lines are larger and fainter, as the firmware does it: at 720
  to 1079 lines opacity 1 becomes 0.722 and the middle size grows by 20 % (dawn,
  night) or 24 % (day, dusk). `PARTICLE_HEIGHT_RULE` turns it off.
- Particles against the reference program, both in software: equal bit for bit at
  frames 1, 2 and 30, different at frame 600; the cause is not found.
- 2.50 differs from what we show: title 26 px instead of 32, selected category
  smaller, all icons darker (about 0.7), icons of other rows 0.5 instead of 0.42.
  Whether 4.92 icons are as bright as ours has not been measured.
- App logos in rows are 128 px, not 194: unlike the firmware's symbols they have no
  empty margin.
- Status area: Wi-Fi and battery are additions, in the places of avatar and friends
  online. The dial's hands jump once a second instead of gliding for 750 ms. Its shadow is blended normally (mode 11 unknown).
- "Applications" in Settings has the firmware's general wrench symbol; the PS3 has no
  such row.
- Neighbours of an entered folder: 0.30 opaque, 0.10 in Video, Game and Network. Read
  from a filmed screen, +- 0.1. System Settings: arrow and text start, same source.
- Start-up: the ribbon's own fade-in (1 s) is left out; when it begins is not
  known. The presets already start from black.
- A new month or colour shows at once; the original cross-fades in 1 to 2 s.
- Which home column layout is used (175 px gap). Second line only on the
  selected row. x of the value column in Settings.
- Panel: opacity of its black base and of the light on it, highlight of the
  selected row, scrolling of long lists; the slider is our own.
- Dialog: the second dark plane, and the widening ends of the two lines, are
  left out. The menu is hidden behind it.
- The sign of a loading picture stands still: the places in explore_plugin and xmb_ingame that
  were read only set `tex_loading_icon`. A game whose drive is missing (faint icon, "Please
  connect") has no counterpart on the PS3 and is composed from its parts.
- "Reassign Controller Buttons" does not exist in 4.92; it is composed from
  other parts and cannot be 1:1.
- Levels of the glow (its period is seen in film). Time before a held key repeats.
- Places of battery and network symbols (the PS3 has neither there).
- On-screen message: how it appears and how long it stays.
- Game start: the menu fades in the measured 240 ms but does not move towards
  the viewer. The original shows the same logo only for PS3 games.
- Background in an own colour: the PS3 offers only the twelve months.
- Check mark list, progress and text entry: columns, the remark line, the text entry's
  key layout and its side column are our own arrangement of the firmware's parts.
  "Start-Up Delay" and "File Manager" do not exist on the PS3.
- Not from the PS3: icons without an extracted counterpart are our own.

## Licence
`wave-original/` is GPL-2.0-or-later (its LICENSE; `SpuEstimate.h` is MIT), so the
built program is GPL-2.0-or-later as a whole.
