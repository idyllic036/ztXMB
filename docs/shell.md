# zrn-xmb-shell

The menu of the zrn-xmb session: a Wayland client in C (gnu11), `src/shell/`.
It uses wayland-client, wlr-layer-shell, EGL and OpenGL ES 2. There is no UI
toolkit; GLib is the main loop, Pango/cairo lay out text (on FreeType and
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
| `sounds`, `boot_sound` | 1 or 0 |
| `date_format`, `clock_24h` | set in Date and Time Settings |
| `overscan` | percent of margin on each side, 0 to 5 in the menu |
| `output` | connector for the menu, e.g. `HDMI-A-1`; others show the background |
| `font`, `icon_theme`, `terminal` | override what is found |
| `photo_command`, `music_command`, `video_command` | default imv (else mpv), mpv, mpv |

The file is appended as the last argument; nothing goes through a shell.

## Source files
| File | What |
|---|---|
| main.c, wl.c, offscreen.c | options; Wayland, input, outputs; PNG rendering |
| scene.c, boot.c, wave.c | one frame; start-up; background |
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

### Not confirmed, or different from the original
- **Background ribbon: not a port.** The spec has the measured algorithm (5.1);
  `wave.c` still draws an own approximation. Month gradients, day/night mix
  hours and preset brightness are measured. No glare pass.
- Item icon box (128 px), which home column layout is used (175 px gap).
- Second line only on the selected row.
- x and size of the value column in Settings; third text is 19 px in the spec,
  ours is 26 px.
- Option panel: width, row height, font size, colours. Dialog: text width,
  Yes/No position. Pulse of the selected item. Time before a held key repeats.
- Status plate height in use and the places of battery and network symbols (the
  PS3 has neither there).
- On-screen message: how long it stays.
- Start-up: ribbon preset `coldboot2` is only approximated by a dark ribbon.
  The game start animation (`anim_gameboot`) is not implemented; a name and a
  busy symbol are shown instead.
- Not from the PS3: icons without an extracted counterpart are our own.
