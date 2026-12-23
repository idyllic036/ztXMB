# zrn-xmb-shell

The menu of the zrn-xmb session: a Wayland client in C (gnu11), `src/shell/`.
It uses wayland-client, wlr-layer-shell, EGL and OpenGL 4.2 core, or OpenGL ES 2
where that is missing (`ZRN_XMB_GLES=1` forces it). There is no UI toolkit; GLib is the main loop, Pango/cairo lay out text (on FreeType and
HarfBuzz), librsvg and libjpeg read pictures, PipeWire plays sound.

    zrn-xmb-shell [--assets DIR|none] [--boot|--no-boot] [--dry-run] [--time "YYYY-MM-DD HH:MM"]

`--dry-run` prints commands that would change something instead of running them.
The start-up sequence plays once per login (`$XDG_RUNTIME_DIR/zrn-xmb-booted`);
any key skips it. On other layer-shell compositors the menu works too, without
menu-over-app and "Quit Game".

## Controls
| | Keyboard | Gamepad | Mouse |
|---|---|---|---|
| move | arrows, Page Up/Down | d-pad, left stick | wheel, click |
| confirm | Enter, Space | A / cross | left click |
| back | Esc, Backspace | B / circle | side button |
| options | Menu, Tab | Y / triangle | right click |
| menu over an app | Super (compositor) | Guide | |

## Settings file
`~/.config/zrn-xmb/shell.conf`, group `[shell]`. The menu writes the first block.

| Key | Meaning |
|---|---|
| `colour`, `background` | set in Theme Settings; `background` may be a picture's path |
| `sounds` | key tones, 1 or 0 |
| `boot_sound` | start-up and game start: 1 standard, 2 the first system's chime, 0 off |
| `date_format`, `clock_24h` | set in Date and Time Settings |
| `overscan` | percent of margin on each side, 0 to 5 in the menu |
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
| wave.c, wave_scene.cpp, wave-original/, ribbon.c | background; the original's scene (C++20, Qt Core); simple stand-in |
| ui.c, ui_draw.c, anim.h, metrics.h | menu state; drawing; motion; every measure in one table |
| gfx.c, text.c, images.c, icons.c, icontheme.c | drawing, own fallback icons, themes |
| apps.c, media.c, games.c, running.c, users.c, status.c | contents of the columns |
| settings.c, set_*.c, padmap.c | Settings |
| audio.c, gamepad.c, util.c | sound, evdev, processes, JSON, config, assets |

`layout/shell-metrics.json` in the asset directory may override any name from
`metrics.h`. Every external command runs asynchronously with a time limit.

## Tests (Linux; none of them touches the running session)
    zrn-xmb-shell --assets A --render-frames 0 --out DIR --size 1366x768 \
        --time "2026-12-23 20:00" --script "wait1500,left,enter,wait800,shot:name"
    python3 src/shell/test/measure.py SHELL ASSETS WORK
    python3 src/shell/test/run_tests.py COMP_BUILD SHELL ASSETS WORK

The first implies `--dry-run`; script words are listed in `offscreen.c`.
`run_tests.py` runs the shell inside zrn-xmb-comp (headless).
`src/shell/test/stub` has stand-ins for zrn-games and zrn-power.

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
Without the data or OpenGL 4.2, `ribbon.c` draws a simpler wave.

When a game starts, `gameboot.c` plays the original timeline with its sound. The
program itself is started when the logo has left (1.8 s), because its window
would cover the logo. All systems get the same sequence. Other apps get their
name and a busy sign.

## Comparison with the original
Measured in rendered pictures by `measure.py`, 1920x1080, Settings column.
Source of every "spec" value: xmb-spec.md 2.1 to 2.3, 2a; clock: section 3.
Up to 1.4 px comes from pixel snapping and the outline threshold.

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
| selected title, left edge x | 752 | 753.0 | +1.0 |
| selected title, baseline y | 477 | 478.0 | +1.0 |
| row 1 below, middle of capitals y | 675 | 675.0 | +0.0 |
| row 2 below, middle of capitals y | 755 | 755.0 | +0.0 |
| row 3 below, middle of capitals y | 835 | 835.0 | +0.0 |
| row 1 above, middle of capitals y | 115 | 115.0 | +0.0 |
| row 2 above, middle of capitals y | 35 | 35.0 | +0.0 |
| selected item icon, centre x | 565 | 565.6 | +0.6 |
| selected item icon, centre y | 505 | 505.0 | +0.0 |
| selected item icon, size | 128 | 129.4 | +1.4 |
| unselected item icon, centre x | 565 | 564.9 | -0.1 |
| unselected item icon, centre y | 120 | 120.3 | +0.3 |
| unselected item icon, size | 54 | 54.1 | +0.3 |
| category icon after entering a level, centre x | 303 | 302.5 | -0.5 |
| category icon after entering a level, centre y | 280 | 280.1 | +0.1 |
| category icon after entering a level, size | 159 | 157.7 | -1.3 |
| clock, right edge x | 1790 | 1789.0 | -1.0 |
| clock, baseline y | 116 | 117.0 | +1.0 |

largest difference 1.4 px

The item icon rows compare with our own estimate of the box (128), not with a
measured value. Motion uses the measured "mode 5" curve and durations; it was
checked in code, not in recorded video.

### Background, compared with the unmodified ps3-xmb preview
1366x768, 23 December 20:00, frame 600, ours on Intel HD 4000, the preview in
software: mean difference 0.20 of 255, 99.38 % of colour values within 2, 84 % of
the pixels identical, maximum 214. By eye, what differs is the place of single
sparkles; the cause is not found yet. Frames 599 and 601 fit clearly worse, so the
ribbon and the dither are in step.

### Not confirmed, or different from the original
- Particles below 1080 lines: the firmware makes them larger and fainter; at 720 to
  1079 lines, so also at 768, opacity 1 becomes 0.722 and the middle size grows by
  20 % (dawn, night) or 24 % (day, dusk). This is
  built in but off (`PARTICLE_HEIGHT_RULE`), because the approved reference
  pictures were made without it.
- Start-up: the ribbon's own fade-in (1 s) is left out; when it begins is not
  known. The presets already start from black.
- A new month or colour shows at once; the original cross-fades in 1 to 2 s.
- Which home column layout is used (175 px gap). Second line only on the
  selected row. x of the value column in Settings.
- Panel: opacity of its black base and of the light on it, highlight of the
  selected row, scrolling of long lists; the slider is our own.
- Dialog: the second dark plane, and the widening ends of the two lines, are
  left out. The menu is hidden behind it.
- "Reassign Controller Buttons" does not exist in 4.92; it is composed from
  other parts and cannot be 1:1.
- Pulse of the selected item. Time before a held key repeats.
- Places of battery and network symbols (the PS3 has neither there).
- On-screen message: how it appears and how long it stays.
- Game start: the menu fades in the measured 240 ms but does not move towards
  the viewer. The original shows the same logo only for PS3 games.
- Background in an own colour: the PS3 offers only the twelve months.
- Not from the PS3: icons without an extracted counterpart are our own.

## Licence
`wave-original/` is GPL-2.0-or-later (its LICENSE; `SpuEstimate.h` is MIT), so the
built program is GPL-2.0-or-later as a whole.
