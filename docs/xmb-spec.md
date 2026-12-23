# XMB behaviour and layout

Source: the user's own system software 4.92. Tags on every value:
**[measured: file/how]** read from a firmware file or its code,
**[published: URL]**, **[estimate]** not confirmed.
**[ps3-xmb port]**: read from https://github.com/Steinkoloss/ps3-xmb (commit
7f9ba1a), checked by its author against RenderDoc captures, not by us.
**[video 4.92: fN]**: frame N (30 per second) of a film of a television, made by
hand (https://www.youtube.com/watch?v=YSbsjxA92NU), rectified with a camera model
fitted to positions known from the firmware. It confirms or refutes; it is not
exact. Errors given are those of the fit; allow about 4 % more for lengths.
All positions are for 1920x1080 unless stated. Section 8
collects everything the firmware did not settle.

## 1. Coordinates and layout sets
- Scene units are pixels; origin = centre of the parent, x right, y up.
  Screen centre = (960, 540) from the top left.
  [measured: layout_grid_table_1080.txt entries 11-14 = -960, 960, 540, -540]
- There are four layout sets: 1080, 720, 480 and 272. Each is a pair of number
  lists (`layout_grid_table_N.txt`, 4601 entries, and
  `layout_factor_table_N.txt`, 143 entries). Resources refer to entries by
  index, so the same scene is laid out per resolution.
  [measured: vsh/etc, paths referenced in vsh.self]
- A position or size in an RCO file = grid[low half of the reference word] +
  factor[high half] * the plain number beside it. The extractor writes the
  result for 1080 and keeps `grid`, `factor` and `literal` for the other sets.
  [measured: raw records; checked with `indi_base`, whose plate then has its
  centre exactly on `indi_adjust` at 1080] Earlier versions of the tool dropped
  the plain number and the factor whenever a grid entry was present.
- 1366x768: the firmware has no set for a 768-line screen. Use the 720 set
  times 768/720 = 1.0667 (1366/1280 = 1.0672, so width fits too). [estimate]
  At 1920x1080 use the 1080 set as it is.
- Depth: the camera stands 2.5 * H from the z = 0 plane (H = screen height), so
  an object at z is drawn larger by 2.5H / (2.5H - z) around the screen centre.
  [measured: vsh 0x3a2eec]

## 2. Home screen
Addresses are in `vsh.self` unless a module is named. Its UI library (paf) holds
the classes PhXmBar (category row), PhXmList (one column) and PhXmItem (one row).
Layout numbers are "grid N" / "factor N" = entry N of the two lists above;
triples are the 1080 / 720 / 480 sets, y up.

### 2.1 Positions
- Origin of the cross menu = selected category column, selected item row:
  (-395, +35) / (-262, +23) / (-122, +16) from the screen centre, i.e. x 565,
  y 505 from the top left at 1080.
  [measured: xmb_plugin_normal.rco page_xmb/xmenu, grid 257, 258]
- Category order: users, settings, photo, music, video, tv, game, network,
  psn, friends. [measured: children of xmenu]
- Column pitch 200 / 135 / 80. The columns directly beside the selected one are
  pushed out by 10 / 7 / 4 more, and so is everything behind them:
  x(k) = 200*k + 10*sign(k), k = column - selected.
  [measured: 0x3acdec, 0x3ad3bc; factor 10, 11, 12]
- Rows of one column, i = index - selected, P pitch, U and L extra gaps:
  y(0) = 0; y(i<0) = -i*P + U; y(i>0) = -i*P - L.
  [measured: 0x3b7644, 0x3af45c]
  Column with the category row in the gap (layout type 1):
  P = 80 / 53 / 36, U = 305 / 203 / 139, L = 95 / 64 / 46, 4 rows above and 6
  below. Plain column (type 0): same but U = 95 / 64 / 46.
  [measured: 0x3b2e04; grid 104, 116, 128 and 103, 115, 127, rows 142-147]
  At 1080 the home column is therefore at y 505 (selected), 680, 760, 840 ...
  below and 120, 40 ... above (from the top).
  The list builder of the menu handles types 1 and 0x10 and puts the origin at
  grid 257-259. [measured: explore_plugin 0x594e0] That the first level uses
  type 1 and deeper levels type 0 fits the gap; the value itself comes from a
  caller that was not followed. [inferred]
- Large rows: with big thumbnails U = L = 135 / 89 / 60; wide-gap variant
  U = 325 / 254 / 153; tall rows P = 144 / 96 / 64 with U = L = 0.
  [measured: 0x3b3afc]

### 2.2 Category icon and label
| | selected | not selected |
|---|---|---|
| centre above the origin | 225 / 150 / 99 | 215 / 143 / 95 |
| size | 0.96 * S | 0.672 * S |
| colour, alpha | white, 1.0 | white, 0.7 |
| label alpha | 1 | 0 |

S = 166 / 109.3 / 74, square: 159 px selected, 112 px not selected at 1080.
[measured: list skin 0x3edec4, 0x3ee1d8, 0x3ec2c4, 0x3ed310, 0x3b6b64;
grid 140, 141, 151, 152]
Label: centred on the icon, baseline 146 / 97 / 61 above the origin, text size
21 / 15 / 14, white. [measured: 0x3edec4; grid 153, 21]
From the top at 1080: icon centre y 280 (selected) or 290, label baseline 359.

### 2.3 Item
| | selected | not selected |
|---|---|---|
| icon scale | 1.0 | 0.42 |
| icon colour | white, 1.0 | white, 1.0 |
| title and second line alpha | 1.0 | 0.45 |

[measured: item skin 0x3fbc30, 0x3f39e4, 0x400da8]
- Icon centre is on the column axis (x 565). Default box 90 / 59 / 40 square,
  used by the busy arrow (0x3b9edc, grid 100, 101); items may set their own box.
  Boxes of real items, 1080 / 720 / 480
  [measured: explore_plugin, function in brackets]:
  - fixed entries (settings, users, "search for media", ...): square, 194 /
    128 / 85 (grid 271 x 277; 0x85320, 0x8b894). Their textures are 128x128 and
    are drawn over the whole box: the drawing code stretches the picture to box *
    scale and has no aspect rule. [measured: 0x3f6a80, 0x36f1b4] The films agree
    (r0165, f12743). An earlier version said 194x128; that was a misreading of
    grid 277 = 194 / 128 / 85.
  - album art, photos: fitted into 194x194, aspect kept (0xee618)
  - games and videos with a wide picture: 320x176 / 214x117.5 / 142x79.5
    (grid 274 x 280; 0x869f0, 0x9bac8)
  - while the picture is loading: 90 / 59 / 40 square (grid 300, 301)
  New pictures fade in: 400 ms (0x74230 doubles its 200 ms).
- Per display state the scales change: state 2/3 selected 1.25, not selected
  0.42; state 4 selected 0.75. [measured: 0x3fbc30]
- Text start, right of the icon centre, left aligned, per row type (item
  property 0x69, setter vsh 0x3f8cf8). 187 / 124.5 / 83 (grid 24) is only the
  skin default; almost every item overrides it. EP = explore_plugin, SC =
  explore_category_sysconf. [measured: the item set-up code at the addresses]

  | row | 1080 / 720 / 480 | grid | where |
  |---|---|---|---|
  | fixed entries, settings categories, users, folders, discs | 116/77/52 | 302 | EP 0x85320, 0x8b894; SC 0x3c258 |
  | settings rows of explore_category_sysconf (icon `tex_sett*`, box 81/54/36) | 80/52/36 | 296 | SC 0x3c1c0-0x3c1e4 |
  | rows of a settings page drawn by sysconf_plugin (System Settings) | 60/40/30 | 26 | inferred: sysconf_plugin 0xe304 computes the title width as value x - grid 26 - grid 1198 |
  | friends, avatars | 134/90/60 | 303 | EP 0x9d914, 0xfb700 |
  | photo downloads, some photos | 152/101/68 | 304 | EP 0x8338c, 0x101df4 |
  | games and videos with a wide picture | 196/130/87 | 305 | EP 0x875a0, 0x8a924 |
  | music tracks | 111/73/51 | 306 | EP 0xaa62c, 0xf42f0 |
  | photos | 142/94/64 | 307 | EP 0xadde8, 0x106110 |
  | trophies | 188/125/83 | 2340 | EP 0x97e40, 0x9c0c0 |
  | some trophy/list rows | 139/93/66 | 4049 | EP 0x95174, 0xba274 |

  Film: ordinary rows 114 +- 2 [video 4.92: f3303]; wide pictures 186 +- 4 and
  189 +- 7 [f536, f1717], so 196 is plausible but not proved; System Settings
  62 +- 1, or 59 when scaled to a 32 px title [f12743], so 60 and not 80. Which
  pages use the 80 row was not seen.
  In a list with wide pictures only the selected row shows its text.
  [video 4.92: f536, f1717, f2070] There a further line (e.g. the save's name)
  appears about 1.5 s after the row was selected. [video 4.92: f2017-f2063]

  **2.50 differs**: ordinary rows +105, settings rows +60 (x 670 and 625 for an
  icon at 565). [video 2.50: r0120, r0180]
- Vertical, relative to the row centre (y 505 at 1080 for the selected row).
  Normal rows are in text state 1 or 3 [measured: default 3 at 0x3fbc30, 1 for
  settings rows at 0x3fadec]:
  - title: line box centred 5 / 3 / 3 ABOVE the row centre, with or without a
    second line. The title does not move when the second line appears.
  - second line: its top is 18 / 15 / 10 BELOW the row centre.
  - The split layout (title baseline 28 / 16 / 14 above) belongs to states
    2, 4, 5 and 6 only. State 4 is set once in explore_plugin (0x1b69cc); no use
    of the others was found. An earlier version of this document applied it to
    every two-line row; that was wrong.
  [measured: 0x3f85bc; grid 89, 78, 79; anchors 0x38dad0]
  With the font of 2.5 this gives baselines at about y 510 (title, 32 px) and
  540 (second line, 18 px). [derived: ascent .929, line height 1.203 em, rounded
  up to whole pixels at 0x378c98]
  Film: title baseline 8 +- 3 below the row centre in ordinary rows [video 4.92:
  f3303]; selected 10 to 15, read at the lower edge of the glow, and second line
  about 37 to 40 [f536, f12743]. Agrees with 5 and 35 within the error, does not
  prove it. A long second line wraps to two lines [f12743].
  **2.50**: title baseline y 513, i.e. centred on the row without the 5 px;
  second line baseline y 540. [video 2.50: r0120, r0180]
- Text size 32 / 22 / 18 (title), 18 / 13 / 11 (second line), 19 / 14 / 13
  (third text, e.g. a value). [measured: 0x3fd29c, 0x3fadec; grid 18, 23, 22] The
  title is 32, not 26: the film gives 31.7 +- 0.3 in ordinary rows, and 33 to 34
  in folders and settings, where the scale is less certain. [video 4.92: f3303,
  f536, f1717, f12743] **2.50 differs**: 26 / 19 / 19 at 1080.
  [video 2.50: r0180, from glyph advances]
- Value of a settings row: left edge 735 / 490 / 295 right of the icon centre
  (x 1300 for an icon at 565), vertically centred on the row centre, size 19 /
  14 / 13. [measured: 0x3fadec, grid 91, 22] 2.50 has the same x 1300, about 3 px
  lower. [video 2.50: r0180]
- Widths before clipping or marquee: title 964 / 642 / 345, second line
  900 / 600 / 400. [measured: grid 45, 60] Settings rows: title
  and second line 1189 / 786 / 364 (grid 47, 62; 0x3f85bc).
- **Glow of the selected title** (title only; not the second line or value):
  - Shape: the glyph coverage of the line, blurred with a Gaussian of sigma
    5.4 px (49 x 49 kernel, reach 24 px), multiplied by 4 and clamped to 1, drawn
    under the text. [measured: 0x394c34/0x3943a4 type 2, 0x408544, 0x4080c4,
    0x407d7c] The kernel size is a constant: no scaling for 720 or 480 was seen.
  - Colour: white (the global text colour). Opacity: glow level x text alpha.
    [measured: 0x395b68]
  - Level: pulses between 0.30 and 0.68, straight line, 600 ms up and 600 ms down,
    so 1.2 s per cycle. [measured: 0x399eac, 0x39d8b4, 0x3987dc] It is switched on
    when the item is selected and off at once when it is left
    [measured: 0x3baa64, 0x3ba9d4].
    The film shows the pulse: three maxima in a row, period 1.16 +- 0.03 s,
    close to the 1.2 s of the code. [video 4.92: f2025-f2125] The levels cannot
    be read from it (automatic exposure).
  - 2.50: the same shape. Fitting the formula to three frames gives sigma 5.4 as
    the best of five tried and a level of 0.30, 0.33 and 0.32. [video 2.50: r0180,
    r0120, r0165] All three are near the bottom of the 4.92 range, which suggests
    no pulse in 2.50, but three stills cannot prove it: not confirmed.
- When an icon is drawn larger than 1.0 the text moves right by half of the
  growth. [measured: 0x3f85bc, 0x400da8]
- Icon shadow: a copy at (+3, -3). [measured: 0x3fbc30] Its softness and
  colour: not confirmed.

### 2.4 Text anchors
Low digit: 0 centred, 1 left, 2 right, 3 centred but left when too long. High
digit: 0 vertical centre, 1 y is the top, 2 y is the bottom, 3 y is the first
baseline, 4 y is the last baseline. [measured: 0x38dad0]
In the RCO layouts the anchor is in the upper 16 bits (0x320000 = 0x32).

### 2.5 Fonts
- Every menu text object uses the default family unless a family code is set
  (property 0x4b); no module examined sets one. The default family leads to font
  set 0x219. [measured: 0x37867c, 0x379f2c, table 0x6fb268]
- Its members, in this order: SCE-PS3-RD-R-LATIN2, NR-R-JPN, YG-R-KOR, NR-R-EXT,
  DH-R-CGB. [measured: member numbers 0x1d, 9, 0xd, 0x11, 0x17 near 0x6f4a40;
  inferred: which number is which file, from the public set names in
  https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellFont.h,
  and that glyphs are searched in this order]
- So Latin menu text, clock and dialogs are RD-R-LATIN2, not NR-R-JPN as an
  earlier version said. RD-R-LATIN has the same Latin advances and fits the 2.50
  video. [video 2.50: r0180]
- The Chinese system languages use sets 0x21b / 0x21d with the same files. The
  font setting of the user (theme) picks other sets: 0x300219 (SR-R-LATIN2,
  SR-R-JPN, ...), 0x30021f (with CP-R-KANA; only for language 0), 0x300239 (with
  VR). [measured: 0x37867c, 0x37a5cc]
- A text size is the em in pixels. [video 2.50: r0180; 0x37b998]
- Font of the ticker (2.50 information board, "What's New" in 4.92): not
  confirmed. In the 2.50 frame r0120 it looks wider than the menu font, but the
  glyph advances do not single out one file.

## 2a. Motion
### Curves [measured: 0x3981ec, 0x398748, 0x3984f8]
T is the duration, run at 60 steps per second, t = elapsed / T:
| mode | value |
|---|---|
| 0 | t |
| 1 | sqrt(t) |
| 2 | t^2 |
| 3 | (1 + sin(pi*(t - 0.5))) / 2 |
| 5 | per step p += (1 - p)*k, until p reaches 1 |
| 4 | as 5, but p is also multiplied by 1.0001 per step, other k |

N = floor(T * 60) steps.
Mode 5: k = 1 / ((N - 5)/3 + 2.2) for N >= 5; N = 1..4: .961538, .78125,
.636943, .529101.
Mode 4: k = 1 / ((N - 15)*0.217 + 3.775) for N >= 15; N = 1..14: .995025,
.904977, .790514, .687285, .60423, .537634, .484261, .43956, .401606, .37037,
.343053, .319489, .298954, .280899.
For another frame rate use p = 1 - (1 - k)^(60 * seconds).
Mode 5 with T = 200 ms: k = 0.2206, i.e. 53 % after 50 ms, 78 % after 100 ms,
95 % after 200 ms. It does not stop at T; the tail is part of the look.

### Cursor
- Left/right: 200 ms, mode 5, for the row, the columns, icon size, position,
  colour and label. [measured: 0x3ad3bc, 0x3ad728, 0x3b0d90, 0x3b4484]
- Up/down: rows mode 5, first press 200 ms. Icon scale and text alpha of the
  old and new item: always 200 ms, mode 5.
  [measured: 0x3b6e7c, 0x3b1e08, 0x3b2094, 0x3af45c, 0x3b877c, 0x3b8800]
- Held up/down, c = rows moved so far: step = c div 10 + 1;
  T = 1420 / ((c mod 10)*0.1 + step + 3.75) ms; next move after
  clamp(0.3*T, 18, 64) ms. [measured: 0x3b6e7c] The delay before the first
  repeat comes from the pad driver: not confirmed.

### Entering and leaving a level [measured: xmb_plugin 0x2838, base time 200 ms]
- Depth n: the whole menu moves left by F per level; offset = F * d, d = n for
  n <= 1 and n + 0.5 beyond. F depends on the category [measured: table of the
  ten categories in explore_plugin 0x27a4d0]:

  | F at 1080 / 720 / 480 | factor | categories |
  |---|---|---|
  | 262 / 174 / 116 | 22 | user, settings, music, tv, psn, friend |
  | 278 / 184 / 124 | 23 | photo |
  | 360 / 240 / 160 | 24 | video, game, network |

- 200 ms, mode 5. The other categories fade to 0 and the label of the selected
  category fades to 0, same time; both return when leaving.
- Inside explore_plugin (0x5adb0, base time T): D = depth distance to the
  current level, D = d for d <= 1, d + 0.5 beyond.
  - x of the icon column of a child list: 625 / 419 / 264 from the left (grid 263,
    -335 / -221 / -96 from the centre). Only four settings categories keep the
    home column at 565 (grid 257): game, device, network, console_qa, through
    the attribute `ch_pos`. [measured: 0x421a0, 0x84cfc, 0x4eddc, 0x554d0;
    category_sysconf.xml] System Settings, drawn by sysconf_plugin, also has its
    icons at 565 (grid 257). [measured: sysconf_plugin 0xedd8] 2.50 shows 565. [video 2.50: r0180, System Settings]
  - current list: icon and text alpha 1 (0.2 when dimmed), 0.9 T
  - parent lists: x = -395 - D * F (from the centre); icon alpha 1 - 0.15 D (halved when
    dimmed); text alpha 0 for D <= 1 and 0.1 / D beyond, in 1.8 T
  - items beside the selected one in a parent list: x + 0.47 F and z - 0.6 F at
    D = 1, i.e. moved right and pushed back. With the camera of section 1 they
    appear at x 455 (F 262) and 417 (F 360). [derived] Film: about 460 and
    about 404. [video 4.92: f12743, f2070]
  - The row of the parent that was entered is at x 565 - F, with the category icon
    above it at the same x: 303, 287 (photo) or 205 (video, game, network).
    Film, game folder: 202 +- 6 and 187 +- 15. [video 4.92: f536, f1717]
  - arrow between parent and child: `list.submenu_arrow` (tex_arrow_anim, 30x420
    = 14 pictures of 30x30, 100 ms each), size 30 / 20 / 18, points left, on the
    row centre. Its centre is 0.76 F left of the
    child icon column, 0.64 F for the `ch_pos` lists; with the option panel open
    1.06 F and 0.94 F. At 1080, for a child column at 625: F 262: 199 left,
    x 426; F 278: 211, x 414; F 360: 274, x 351. For `ch_pos` lists: 168 left,
    x 397. Film, game folder: x 347 +- 5 and 337 +- 11. [video 4.92: f536, f1717]
    Fades in within
    1.5 T, hidden (alpha 0) for all but the current list.
    [measured: 0x594e0, 0x5adb0; grid 394, 395; frame time from the call
    0x34ff3c(100, .., 14): inferred]
  - In System Settings (sysconf_plugin has an arrow of its own) it is about 121
    left of the icons, x 444, as in 2.50. [video 4.92: f12743, 121 to 128;
    video 2.50: r0180] The constant was not found in the code.
  - Game folder at 1080: category icon and parent 205, arrow 351, child icons 625,
    text 821. System Settings: 303, arrow 444, icons 565, text 625.
  - Seen inside a level: the other categories are gone; the neighbours of the
    parent stay visible but dim, about 0.3 of full brightness in System
    Settings and 0.1 or less in a game folder. [video 4.92: f12797, f2070; read
    from camera pixels, so +- 0.1] The code read so far (0x5adb0, 1 - 0.15 D for
    all items) does not explain this dimming; follow the film.
  - 2.50 has the same places in System Settings (parent 304, arrow 444,
    neighbours about 450, dimmed to a quarter), but the other category icons stay
    visible at about a tenth of white. [video 2.50: r0180]
  - child list on leaving: alpha to 0 and back to the origin in 1.2 T, mode 4
  - option panel open: whole list to alpha 0.4 in 2 T
- Option panel open: d += 0.6 (level 0x30: 0.7) and the menu goes to alpha 0.4.
- Hiding the menu (start of a program): fade out in 240 ms and move towards the
  viewer. With the long variant: 500 ms fade, 240 ms delayed. Showing it: 380 ms
  or 200 ms * 1.5.

## 3. Status area
All from xmb_plugin_normal.rco page_xmb_indicator and the code that resizes it
(xmb_plugin 0xbc08), system_plugin.rco page_busy and basic_plugins. Positions are
from the top left of the screen, triples 1080 / 720 / 480. [measured: these files]

- **Plate** (`status.background`, tex_indi_bg 24x24): right edge on the right edge
  of the screen, top at y 74 / 49.3 / 32.9. Size without a ticker text: 592x60 /
  407x41.5 / 362x39.2. With a ticker text the height becomes 88 / 60.9 / 53.6 (the
  top stays). Width without flag 1: 412 / 282 / 244; the home screen sets the flag.
  Changes take 200 ms, mode 5. The 560x82 in the file is replaced at once.
  Film: 53 to 54 between the two bright lines, which fits a height of 60 because
  the lines lie about 3 inside the picture's edge. [video 4.92: f2070, f12743]
- It is a nine-patch (mode 3): insets one third of the texture, 8 texels on every
  side, drawn 8 / 5.3 / 3.6 px wide (factor 5), never more than half of the plate;
  edges and middle stretched. The right third of the texture has no corner, so the
  plate looks open to the right. [measured: vsh 0x36ff38, 0x36dad4, 0x36dc9c]
- **Clock text**: right edge x 1764 / 1175 / 563, baseline y 116 / 78.3 / 57.8, size
  26 / 18 / 17 (grid 19), white, shadow offset (4, -5) in 25 % grey.
- **Icons** 32 / 22.2 / 20.9 square, centres, all at y 104 / 70 / 50 (the plate's
  centre); x at 1080: message 1520, chat 1490, online 1422, avatar 1388, plus
  1354, i.e. -244, -274, -342, -376, -410 from 1764. For 720 and 480 multiply
  these offsets by factor 7 (.6923, .6538) and count from 1175 / 563. Number of
  friends online: 14 right of and 2 above its icon's centre, left aligned, size
  19 / 14 / 13.
- An earlier version had the clock at x 1790 and the plate at the top edge; both
  came from the dropped plain numbers (section 1).

**Round clock** right of the time (also the busy sign) [measured: page_busy;
basic_plugins 0x3354, 0x3454, 0x3584, 0x77a4]
- Centre (1790, 104) / (1193, 70) / (580, 50). Shadow `tex_busy_shadow` 46 / 32 /
  30 square below everything, same centre, no offset, blend mode 11 (its meaning:
  not confirmed); ring `tex_busy` 36 / 25 / 24 square; on it the hands
  `tex_busy_s` (hour) and `tex_busy_l` (minute), 8x36, same centre, turned around
  it. All white, alpha 1.
- Idle it shows the time: minute hand clockwise 360 deg * (60 min + s) / 3600; hour hand
  360 deg * (3600 (h mod 12) + 60 min + s) / 43200, so it moves with the minutes. Set
  every 1000 ms, each time 750 ms mode 5.
- Busy: the minute hand turns clockwise at 4 rad/s (1.57 s per turn). The hour hand
  stays until the minute hand reaches it and is then carried along at the same
  angle. The alpha of both hands falls by 0.01 per frame to 0.25. A second
  ring pulses over the first: scale s starts at 1, grows by 1.6 per second below 0.8
  and by 2 (1.55 - s) per second above, and jumps to 0.1 when it passes 1.5; alpha
  0.25 + 0.75 s up to s = 1, then 1.55 - s.
- Going idle: second ring fades out in 100 ms, hands fade back to 1 in 100 ms and
  turn to the time in 750 ms.
- Visible while something is busy, or while the idle clock is switched on (a flag
  other modules set); otherwise faded out in 100 ms. On the XMB it is always
  there. [video 4.92]
## 4. Sounds
| Action | Role | Tag |
|---|---|---|
| move cursor | sound.cursor | [measured: system_plugin.rco snd_cursor] |
| confirm | sound.decide | [measured: snd_decide] |
| back | sound.cancel | [measured: snd_cancel] |
| enter from category level | sound.category_decide | [measured name; use is an estimate] |
| open option panel | sound.option | [measured name; use is an estimate] |
| error | sound.error (112 samples, practically silent) | [measured] |
| trophy | sound.trophy | [measured] |

## 5. Wave
- One ribbon ("LINE1"): a cloth simulation, bent by a free-form deformation box,
  drawn additively with a Fresnel term; small sparkling particles; an HDR glare
  pass. Formulas in 5.1. [measured: custom_render_plugin, spline.elf, shaders]
- All parameters per preset are in `wave/params.json`. Presets for the normal
  screen: yoake (dawn), day, higure (dusk), night. [measured: lines.qrc]
- Background: 64x32 gradient per month, one day and one night picture,
  `wave/month_bg_rgb_MM.png` and `wave/month_bg_night_MM.png`, stretched over
  the screen. [measured: lines.qrc] Details in 5.2.
- Day/night mix: NIGHT2DAY 0.0-5.16611 h, DAY2NIGHT 18.498-20.3312 h,
  DAYSPREAD 2.68038, NIGHT BLEND 0.499947. [measured: override/day/BACKGROUND.mnu]
  The effective schedule is in the code: key times 0 night, 1 night, 5 dawn,
  7 dawn, 11 day, 13 day, 17 dusk, 19 dusk, 23 night, 24 night (hours); every
  parameter is blended with weight 3w^2 - 2w^3, w = (h - h0) / (h1 - h0).
  [measured: custom_render_plugin 0x11600, table 0x9c98c; curve: 0x39d6c selects
  type 2 of 0x1e8c8] An earlier version said linear; the port was right.
  Exceptions with linear w: the particle tint table 0x9c934 and the menu colour.
  [measured: 0xa0390, 0xa03d0]

Centre colours, day / night [measured: centre pixel of the gradients]:
| Month | Day | Night |
|---|---|---|
| 1 | #bababa | #525252 |
| 2 | #cda30e | #555032 |
| 3 | #6ca919 | #464d33 |
| 4 | #df7e98 | #6c575b |
| 5 | #168516 | #1a2f1a |
| 6 | #9b65d2 | #594966 |
| 7 | #02cdc3 | #123635 |
| 8 | #0a68bb | #003361 |
| 9 | #b242bd | #3d004a |
| 10 | #e1a308 | #573500 |
| 11 | #865c20 | #4b3618 |
| 12 | #e3412c | #2d1815 |

### 5.1 Wave algorithm
All addresses are in custom_render_plugin unless noted. The names in capitals
are the LINE1 values of the active preset in `wave/params.json`. Everything in
5.1 is [measured] at the address given, except where marked. The port gives
module addresses as ours + 0x02000000.
Cross-check done: a small own simulation of these formulas (not in git) gives
the known ribbon, crossing the whole width, and stays stable for 5600 steps.

**Step 1, cloth.** 19 x 19 point masses, `i` = 0..18 along the wave,
`j` = 0..18 across. [0x4bed0, 0x4bce0, 0x4f814]
```
every frame: acc += dt*60; while acc > 1: step(); acc -= 1
step():
  prev = pos
  phase += TIMESTEP*0.0001;  if phase > 10: phase = 0
  for every node p (row by row):
    for q in (left neighbour, upper neighbour):          # rest length L=LENGTH
      d = pos[p]-pos[q]; F = -d/|d| * (|d|-L) * TENSION;  vel[p]+=F; vel[q]-=F
    for q in (second left, second upper):                # rest length 2L
      d = pos[p]-pos[q]; F = -d/|d| * (|d|-2L)*TENSION*10; vel[p]+=F; vel[q]-=F
    vel[p] += (noise(),noise(),noise()) * PERTURBATION   # noise in -1..1
  pos += vel*TIMESTEP*0.0001
  vel -= vel*DAMPING*TIMESTEP
  phase2 += (phase-phase2)*0.1
  for every row j:  t = j/19 + phase2
    vel[0,j].x += 0.02*TIMESTEP                          # free end is pulled
    pos[18,j] = (0, (sin(11 t)/2+1/2)*END_Y, (cos(15 t)+1)/2*END_Z); vel = 0
shown position p = lerp(prev, pos, acc)
```
noise() is the usual integer hash with a running seed:
`n=(n<<13)^n; 1-((n*(n*n*15731+789221)+1376312589)&0x7fffffff)/1073741824`
[0x4ab04]; any uniform -1..1 noise is equivalent.
Start state: the module holds a ready sheet, position at 0x97c18 and speed at
0x98d04, 361 x 3 floats each, index = j*19 + i, x from 5.9 down to 0. It is loaded
when the module starts and again at the start of the boot sequence (6).
`zrn-xmb-extract` writes it to `wave/start_sheet.json`: "pos", "vel",
"bend_time". A second table (0x99df0, 0x9aedc) exists; no caller asks for it.
[measured: 0x4e624, 0x50da8, 0x56fe0, 0x57028]
With the sheet, `phase` is set to 98.62, so the first step puts it back to 0 and
starts a change of the bend (step 3): the old bend begins at T = 98.62.
[measured: 0x4e624, 0x4b6a4, 0x4bed0; that a step runs before the first drawn
frame, else the old bend starts at T = 986.2, is inferred]
Without the file: a flat sheet with x along the wave,
`pos[j*19+i] = ((18-i)*LENGTH, END_Y/2, END_Z/2)` for every row j, vel 0; then
2500 steps with DAMPING 0.004 and 2500 with the preset's value, before the first
frame. [estimate: own method, not the original] In a simulation with the day
values the sheet then reached beyond both screen edges at every check from step
5000 to 25000. Without the damped part it collapses from about step 500.

**Step 2, thickness.** [0x4f814]
```
x' = p.x - FFD_PARAM_1;  c = cos(max(x',0)*pi/2)
f = S(1 - clamp(x'/5,0,1));  S(t) = t*t*(3-2t)
p.y *= 1.3 - c*f;  p.z *= 1.3 - c*f
```

**Step 3, free-form deformation.** Control points 8 x 4 x 4 at
(X,Y,Z) = (i/8, j/4, k/4). [0x493c4, 0x4a220; shader lib/moyou/ffd_shader1.fpo]
```
T = phase*10
D.x = 0.2 X + 1.3 X^2 - 0.15
D.y = 0.5 sin(0.25 T)
    + 0.24 (1+tanh(X-0.5)) (3+sin(2T)) exp(-0.0001 T) sin(7.85 X - 2.5 T - 1.25)
    + exp(-50 (X - (sin(0.1 T)+0.2)/1.2)^2)
    + 0.125 sin(T - 6.28 Z)
D.z = 0
D = D*FFD_SCALE1 + FFD_OFFSET            # per axis
q = (p - FFD_OFFSET)/FFD_SCALE1
c = clamp(q,0,0.999)*(8,4,4)
p' = (q + B(c)) * FFD_SCALE2
```
B is the uniform cubic B-spline over D: cell = floor(c), points cell-1..cell+2
with the index clamped to the edge. [spline.elf 0x3c68]
The factors (8,4,4) and matrices are in spline.elf 0x8980, 0x89c0.
Change of the bend: whenever phase wraps to 0 (and at the start), the old bend goes
on running from its old T while the new one starts at T = 0:
`D = D(T) + S(k)*(D(T_old) - D(T))`, k from 1 to 0 by 0.005 per drawn frame (200
frames). It mixes the control points D, before the spline. S as in step 2.
[measured: 0x47af0, 0x4a220, ffd_alpha_blend.fpo]

**Step 4, camera.** [0x29cc8, 0x50cd0, 0x24a68, 0x255a4]
```
world = R(axis = normalize(ANG X,Y,Z), ANG ROT degrees) * p' + POS
eye (0,0,2), looking along -z, up (0,1,0)
vertical field of view 0.925025 rad (53.0 degrees), near 0.1, far 1000,
aspect = width/height
```
The menu value FOVY has no effect: its setter 0x23ed4 is empty in 4.92.

**Step 5, surface.** The 19 x 19 clip-space points are the control points of a
uniform cubic B-spline surface with 16 x 16 patches of 8 x 8 vertices, 128 x 128
vertices. Order matters: deform and project the control points first, then
tessellate in clip space. Local t of the 8 samples is 16k/127, k=0..7.
Normal n = cross of the two tangents, xyz of clip space, not normalised.
[spline.elf 0x53e0, 0x45c0, 0x6018]
Vertex: u = i/127, v = j/127,
alpha = min(1,10(0.5-|0.5-u|)) * min(1,10(0.5-|0.5-v|)). [0x4ec90]

**Step 6, light.** Drawn as triangle strips, blending ONE+ONE, into a two-channel
8-bit target, so folds add up per channel [ps3-xmb port; the firmware's encode
table 0x4b928 fits]. All vectors are
in clip space (xyz without divide). [lines1.vpo, lines1.fpo, 0x4c94c]
```
P = clip.xyz;  V = P/|P|;  N = n/|n|
w = MIPMAP_BIAS * |dot(V,n)| / |P|
s = clamp(frac(u*SPACING)-THINNESS,0,1)/(1-THINNESS)
value = alpha * ( LUT.r(|dot(V,N)|*w) * FRESNEL*w
                + LUT.g(|dot(V,N)|*w) * BRIGHTNESS*w * stripe(s, w) )
low += frac(128 v)/4;  high += floor(128 v)/64           # each clamped to 0..1, 8 bit
L = low*4/128 + high*64/128                              # v = clamp(value,0,1)
```
There is no gain on L. One layer reaches at most 0.508, several at most 0.531
[derived]. The table has 4096 entries over v = 0..1 and truncates to 8 bits.
[measured: 0x4b928, LinesController.fpo; table size: ps3-xmb port]
LUT = `wave/TGA_freslut1.png` (512 x 1). It repeats in u [ps3-xmb port]; we had assumed
clamping, the firmware side was not checked.
stripe is a texture with 4 rows, r = row/3, x = 0..1:
`min(1, pow(1.01-4(x-0.5)^2, 20 r^3) * (0.5 r+0.5))`, 16 texels wide.
[0x4bad0; the port agrees]
FALLOFF is not read by the shaders. With THINNESS 1 (all presets) s is 0/0;
use s = 0, which gives a closed sheet instead of single lines.
[s = 0: estimate, hardware result not confirmed; the picture fits]

**Step 7, composite.** [LinesController.fpo/.vpo]
```
c = month_picture(uv) * mix(Colour1, Colour2, uv.y)
  + L * mix(Colour3, Colour4, uv.x)                      # per channel
h = c * EXPOSURE
out = h * (1 + h/WHITE_LEVEL^2) / (1 + h)                # then clamp to 0..1
```
[curve measured: custom_render_plugin 0x71794, which fills the two exposure
textures every frame] Day: EXPOSURE 1.05, WHITE LEVEL .899181 (out is close to c
for c < 0.9); night: 1.41 and .999878.
The shader multiplies c by 8 before the look-up. This belongs to the look-up,
not to the brightness: the table has 128 entries for c = 16*i/127, so 8*c is the
position in texels. That the coordinates count texels is [inferred]: with 0..1
coordinates everything above c = 0.008 would be white. A picture computed this
way with no tuned factor shows the known blue ribbon.
Colour1..4 are BACKGROUND "1 RED".."4 BLUE". uv.y = 0 is at the bottom of the
screen, for the month picture and for the ramp Colour1 -> Colour2; window
positions also count from the bottom. The ribbon is sampled with an offset of
(0.25, 0.25) pixel. [ps3-xmb port; the firmware side was not checked]
A little noise (32 x 32, new each frame, / 8) is added against banding.
The result goes to an 8-bit target; month picture: 5.2.

**Step 8, glare.** Values from the HDR block of the preset.
```
source: L, G per channel from two 128 x 128 tables; x = c*EXPOSURE
  G = L/min(L,1) * (L - GLARE THRESH) / 8                # taken at the largest channel
reduce the picture to 128 x (height/2), then 128 x 64; levels 0..5 = 128x64 .. 4x2
per level l: Gauss across, then down; sigma = GAUSSIAN RAD R/G/B per channel,
  radius = floor(3 sigma) - 1 texels of that level, weights sum to 1
sum of all levels, each * GLARE SUM POW^l / sum(GLARE SUM POW^k) * GLARE LEVEL^2
added (ONE+ONE) to the 8-bit picture, minus noise; below 0 counts as 0
```
[measured: tables 0x71794, size and number of levels 0x25cb4-0x25d20, weights
0x71260, 0x71384; both sides agree. Reduction, order and clamping: ps3-xmb port]
Six levels from 128x64 follow from the constants 7 and 6 in the code.

**Home values** (day preset): TIMESTEP 2, LENGTH .306001, TENSION .25,
DAMPING .0001, PERTURBATION .0998587, END (3,.4,.2), FFD_PARAM_1 -1.33509,
SCALE1 (5.67726,1.00077,1), SCALE2 (3.2,1.27579,2.88782),
OFFSET (0,-.469999,0), POS (-8.2,-1.08844,-6.40287),
ANG (-.994157,.0867576,.065364) 18.1208 deg, MIPMAP_BIAS 1.86707,
FRESNEL .638971, BRIGHTNESS .701917, SPACING 407.658, THINNESS 1.
[measured: wave/params.json, default + override day]
So T moves 0.12 per second and the travelling sine 0.3 rad per second; a full
phase cycle is 833 s. [derived]

### 5.2 Background, month and time
[measured: 0x52ad8, 0x52a28, 0x10900, 0x52ef0; the port agrees]
```
month = (month-1) + (day-1)/days_in_month        # 0..12; 29 February counts as the 28th
pictures: floor(month) and the next one (December -> January), weight by frac(month)
d = hour/24
_DayTime   = ((2d^3-3d^2+d)*DAYSPREAD - 2d^3+3d^2) * 2400
_NightTime = frac(d + 0.5) * 2400;   _MonthTime = frac(month) * 30
night->day blend = (s(4,6)*(1 - s(18,20)) - 1) * NIGHT BLEND + 1   # s = smoothstep, hours
_NightBrightness = NIGHT WHIT BIAS
target 64 x 32, 16-bit float; enlarged bicubically (bg_copy.fpo)
```
4, 6, 18, 20 are the built-in values; the preset replaces them with NIGHT2DAY and
DAY2NIGHT (see above). Target format: [ps3-xmb port].

`_Alpha` is a cross-fade, not a fade from black. On each change of time, month or
preset the finished old picture is kept and the new one drawn over it with
`_Alpha = smoothstep(0, T, elapsed)`. T: 7.5 s at start-up, 1 s for the regular
time update, 2 s after a change of the layer type, 5 s at the first call after
the module starts. [measured: 0x52ef0, 0x52784, 0x453ac, 0x10900, 0x11d68, 0x216cc]
The port shows only the settled state.

### 5.3 Particles
Overview; every formula is in the port (RopeSolver.cpp, ParticleLoop.inl,
native/PARTICLES.md). [ps3-xmb port] unless marked. Values: PARTICLES,
PARTICLES_SPE and PARTICLES_UI in `wave/params.json`.
- Order of a frame: ribbon, composite, glare, then the particles. They are not
  part of the glare. Two passes (particles_quads, particles_second), both
  ONE+ONE, alpha test > 0, no depth test, no culling. The port's author inferred
  this order from captures; he did not trace it in the code.
- Pool of 2048. One update per 1/60 s with the fixed step "delta time"; at other
  frame rates run it once per 1/60 s passed and interpolate the ribbon.
- Emission, each update: with probability "emit prob", "emit per frame" random
  points of the ribbon. Also, with chance 0.06 when none is running, a streak: 100
  to 180 points long, one point further along u every second update. A point is
  born one update later with the ribbon's speed there; almost still points are
  skipped.
- Update: flow field, random and swirl forces, friction, gravity, spin. Death at
  age 0.99999 or outside (-10,-10,-12)..(10,10,7).
- Size over age: min(age, 0.02)*50 * (1 - max(age-0.94, 0)*16.6667).
- Camera as in step 4, but without the ribbon's own rotation and offset.
- The flow field also reacts to controller input. The shell can leave this out.

### 5.4 Layer colour and factors
All are tweens from the current value with smoothstep; time 0 = at once.
[measured: 0x2b9b4, 0x2c1f8, 0x5334c]
| Function | Effect | When |
|---|---|---|
| 0x2b658, 0x4fe2c | colour of particles and ribbon | fade in to (c,c,c), fade out to 0; caller gives the time |
| 0x2b618 | particle intensity (_Gamma) | only with time 0 |
| 0x2b6a8 | factor a, 0..1: weight of PARTICLES_SPE "delta time", "glare", "specular power" | to 0 or 1 in 2.0 s (states 11 and 12); normally 0 |
| 0x2b6dc | factor b, by output height: >= 1080: 0; 720..1079: 0.5; below 720: 1; weight of PARTICLES_SPE "size middle", "global alpha" | at start and on a new size, time 0 |

[measured: 0x1afdc, 0x1b128, 0x15330, 0x1acb4] Effective value =
PARTICLES + factor * PARTICLES_SPE. So 1366x768 uses b = 0.5: the default "global
alpha" drops from 1.0 to 0.722. The port knows this rule but does not apply it.
Which states 11 and 12 are: not confirmed.
c is the wave brightness, 1 - 0.15 n for n = 0..5; a new brightness fades in 1.0 s.
[measured: 0x15330]

## 6. Start-up
Scene script (`boot/coldboot.script.txt`) and timeline `anim_coldboot2`
(`layout/custom_render_plugin.json`). Times in seconds from the start of the
sequence. [measured: coldboot.raf script, custom_render_plugin.rco]

| t | What |
|---|---|
| 0.0 | wave preset `coldboot1` at once (background black), then towards `coldboot2`, 1 % of the rest per frame (below); logo scene starts; everything of the menu hidden |
| 0.0 | logo alpha 0 to 1 in 1.5 s; not visible yet because the light is black |
| 1.5 | in 1.3 s a point light moves from (-3, 0.5) to (0, 0.5) relative to the logo, colour 0 to 1, attenuation (1,0,0) to (.1,.1,.1): the logo is lit from left to right |
| 2.55 | soft (blurred) logo layer alpha 0 to 1 in 0.5 s, bezier (.1, 0, .1, 1) |
| 3.3 | soft layer to 0 in 0.5 s (same curve); small "PlayStation 3" footer to 1 in 0.5 s |
| 4.0 | blend to the preset mix of the time of day in 7.5 s, smoothstep, so until 11.5 (event NormalBG2) |
| 4.3 | logo, footer and light fade out in 1.2 s, bezier (.8, 0, .8, 1) |
| 5.5 | menu appears (event ShowGUI), input unlocked |
| 10.0 | sequence finished |

- Background during start-up. No fade plane is involved in these handlers; the
  dark start comes from the presets. When the module starts, all wave layers are
  set to `black` with blend time 0. At 0.0 (BootBG2) the cloth is reset to its
  stored start table, the layers are set to `coldboot1` with time 0 and at once
  sent towards `coldboot2`. At 4.0 (NormalBG2) they are blended from the values
  reached to the day/night mix of 5. with time 7.5.
  [measured: custom_render_plugin 0x11d68, 0x110dc, 0x56fe0, 0x11b20, 0x11600]
  - `coldboot1`: Colour1/2 0.00213, Colour3/4 0, LINE1 BRIGHTNESS 0.512.
    `coldboot2`: BACKGROUND, LINE1 and HDR equal to `day`; both have particles
    off (global alpha 0). [measured: wave/params.json]
  - Curve: BootBG2 selects type 1 of the three blend types. Every frame
    `v += 0.01 * (target - v)`; the 3.0 s that the call passes are not used. At
    60 frames/s the part reached is 1 - 0.99^(60 t): 45 % at 1 s, 84 % at 3 s,
    91 % at 4 s. For other frame rates use the formula with t.
    NormalBG2 selects type 2 again: smoothstep 3w^2 - 2w^3 over the given time.
    Type 2 is the default, so all other preset blends in this document use it.
    [measured: 0x110dc, 0x11b20, 0x1e8c8; default and rate in qglbase 0x6d4f4,
    0x6d4f0] The type is one global value, so during these 4 s it holds for every
    preset blend.
  - BootBG2 also starts a 7.5 s change to the current time of day and month.
    [measured: 0x110dc calls 0x10900 with 7.5] This is the cross-fade of 5.2.
  - Ribbon and particles have their own colour (5.4). When the system sets the
    wallpaper it goes from 0 to the brightness c in 1.0 s, smoothstep. [measured:
    system_plugin 0x88f4, 0x9340] When that happens relative to t = 0: not
    confirmed.
- Older sequence, still in the firmware (`anim_coldboot`): company line fades
  in at 1.5 s to alpha 0.8 in 1.0 s, out at 4.0 s in 1.0 s, menu at 5.5 s.
- Chime: `sounds/boot.wav`, 10.016 s, stereo 48 kHz, audible 0.79 to 8.19 s at
  -50 dB. [measured: coldboot_stereo.ac3 decoded] It is queued in the
  same step that starts the logo scene, so t = 0.
  [measured: custom_render_plugin 0x15330]
- Logo planes: 1.28 x 0.64 units (before the texture margins), camera at
  z = 4 (looking along -z), vertical field of view 0.9273 rad.
  [measured: coldboot.raf scene]

Start of a program (`anim_gameboot`): logo hidden and at scale 0.938; at 0.5 s
alpha to 1 and scale to 1.0 in 0.863 s; at 1.6 s alpha to 0 and scale to 1.284
in 0.174 s; finished at 2.8 s. [measured: custom_render_plugin.rco]
The logo is `icons/custom_render_plugin.tex_ps3logo.png`, 1200x128 centred on
the screen. Wave presets: `gameboot2` from 0 s (blend 0.25 s), `gameboot3` from
0.5 s (blend 1.25 s), both smoothstep from the current values. gameboot1, 4 and 5 have handlers but this timeline does not
fire them. The sound is queued in the same step that starts the timeline, t = 0.
[measured: custom_render_plugin 0x15330, 0xf440, 0xf210, event table 0x9cc14]

## 7. Panels, dialogs, messages
Triples are 1080 / 720 / 480. Text shadow everywhere: offset (4, -5), 25 % grey.
[measured: RCO text records]

### 7.1 Right panel: options and settings values
Options (triangle) and the value list of a setting are the same panel with
different lists. [measured: vsh 0x3499b8 / 0x3499f8 -> 0x34966c; settings call it
from sysconf_plugin 0xcedd8]
- Panel plate 600x1080 / 396x720 / 270x480 (`menu.option.base`), left edge at x,
  full height, runs past the right edge of the screen. On it the background
  536x1080 (`menu.option.background`) and a line 4x1080 at the left edge
  (`menu.option.line`). [measured: 0x348938, 0x348b88; grid 1210-1215]
- z = 384 / 256 / 192, so it is drawn 1.166 times larger around the screen
  centre. [measured: 0x348010; grid 1209, camera in section 1]
- x of the left edge, before that enlargement:
  - options: min(360, 960 - content - 96) / min(240, 640 - content - 64) /
    min(120, 320 - content - 64); content = right end of the longest row, plus
    13 + 20 (10 + 13.2, 9 + 12) when a row has a submenu arrow
    [measured: 0x348010, 0x347200; explore_plugin 0x4b0a0; grid 1204, 1206]
  - settings: 396 - 96 = 300 / 220 / 10 [measured: grid 1108; sysconf_plugin
    0xcc5d0]. A few pages use grid 1109 instead of 1108.
  On screen at 1080 (from the left): options at most 1380, settings 1310.
- Text starts 15 / 12 / 7 right of the edge, size 23 / 16 / 15 (grid 20), row
  40 / 26.4 / 26 (grid 1207; that this is the row pitch is [inferred]).
- Options: lower list, first row starting at the vertical centre, up to 7 rows
  (6 in submenus); upper list, its bottom 60 / 60 / 0 above the centre, 6 rows.
  Settings: one list, vertically centred, 7 below the centre, up to 21 rows.
  [measured: explore_plugin_full.rco expage_menu, sysconf_plugin.rco MList]
- Open: 300 ms alpha 0 to 1, mode 3. It does not slide: x is set at once.
  Submenus: older panels move left by the width of the new one, 300 ms mode 5.
  Close: 300 ms alpha to 0, mode 4; removed after 310 ms. [measured: 0x348010,
  0x349c10]
- Cancel plays sound.cancel. [measured: explore_plugin 0x5ea74]

### 7.2 Full-screen dialog
[measured: vsh 0x387550, 0x386d24, 0x387ba4, 0x384f20; style table 0x6fa9ac]
- Behind it a full-screen plane fades in, 350 ms, mode 5: `dialog.background`,
  colour (54, 56, 54) alpha 0.45; a variant is (43, 50, 60) alpha 0.87. A second
  black plane is drawn with blend mode 9; what that does: not confirmed.
- Two lines at y +340 and -340 / 227 / 151, full width, 2 thick
  (`dialog.bar`, tinted white at alpha 0.7), fade in over 500 ms, mode 5. Their soft ends widen during
  the first 250 ms.
- Text, then buttons, stacked and centred together on the screen centre.
  Text at most 1280 / 854 / 500 wide, size 23 / 16 / 15; it appears after
  250 ms.
- Buttons in one row: 50 / 33 / 40 below the text, 120 / 80 / 80 between two
  buttons, text size 23. [measured: 0x386d24, 0x385cac]
- Close: 200 ms fade. [measured: 0x384f20]
- Dialogs may open with sound.system_ok or sound.system_ng; otherwise cursor,
  decide and cancel sounds. [measured: 0x344bf0, 0x3446a0]
- With a picture or list beside it (style 0x6faa0c): text 320 / 213 / 122 right
  of the centre, 800 / 532 / 256 wide.

### 7.3 Wizard pages
Pages with left/right steps (network set-up and similar):
lines at y +340 / -340, 1920x2, grey 0.8, alpha 0.5; arrows 120x30 at x -800 and
+800 with shadow 9 lower, animated strip, 33 ms per frame. Text area
1280 / 854 / 500 wide; guide line at y -325 / -216 / -141, size 21 / 15 / 14.
[measured: sysconf_plugin.rco page_wizard_base; 0x6a338, 0x62b48]

### 7.4 Progress
- In a dialog: bar 800x20 / 534x14 / 400x8, 60 / 40 / 35 below the text; label
  above it size 21 / 15 / 14, 15 / 10 / 7 apart; status text size 19 / 14 / 13;
  a second bar 95 / 64 / 50 lower. [measured: vsh 0x38535c, 0x386bb0, table
  0x6fa9ac] Parts `progress.base`, `progress.slider`.
- Settings pages: text bottom at y +60, bar 1000x6 at y 0, percentage centred
  with its top at y -15, "remaining time" label right aligned to x -20 and value
  left aligned to x +20, both with their bottom at y +15.
  [measured: sysconf_plugin.rco page_console_format_hdd_proceed_hdd]

### 7.5 Button hints
Bar 1920x200 with its top at y -340 / -227 / -151. Glyphs 30 / 20 / 20 square,
32 / 21 / 18 below the top of the bar, at x from the left: square 133 / 80 / 55,
cross 740 / 494 / 240, circle 1170 / 780 / 380, triangle 1787 / 1200 / 585.
Glyph shadow 5 right and 5 below; label 20 right of the shadow, left aligned.
Each hint fades in and out on its own: 100 ms, linear.
[measured: system_plugin.rco page_btnnavi and anim_*_show/hide; grid 643-650]
Info bar at the top: bottom at y +340, icon 46 square at x 130, title from
x 163, right text ends at x 1815. [measured: page_infobar]

### 7.6 On-screen messages
Two forms with the same plate position. A: one text; plate 540x166 at 1080, text
top 55 below the plate's top. B: up to three lines; plate 540x110 / 360x73 /
351x72; lines at 37, 68.5 and 73 below the top (first two: anchor 0x21, bottom;
third: anchor 0x11, top). Top left corner of both at (320, 459) /
(213, 306) / (-79, 204), i.e. from the top left at 1080: x 1280, y 81. Nine-patch
`notification.background`; icon 80 square (shadow 100, 3 right
and 3 below) centred 55 from the left edge and 55 from the top; texts start 110 from
the left edge, at most 410 wide.
[measured: system_plugin.rco page_notification; grid 3500-3510]
How it appears and how long it stays: not confirmed.

### 7.7 Busy sign
The round clock of section 3.

### 7.8 "Reassign Controller Buttons"
This screen does not exist in 4.92: neither the 25 string tables nor the layouts
of the XMB parts that were extracted hold it. What exists: "Reassign Controllers" (changes the controller number) and
a hidden value list with "Enter" / "Back" (page_tool_key_assign).
[measured: strings/en.json, sysconf_plugin.rco] So a screen for remapping has to
be composed from parts above and cannot be 1:1. Suggested: wizard page (7.3)
with one row per button, values chosen in the settings panel (7.1). [estimate]

## 8. Not confirmed
- Layout for 768 lines (section 1): no such set exists.
- Layout type of the first level (2.1).
- Softness and colour of the icon shadow; delay before the first key repeat.
- Panel: row pitch, highlight of the selected row and scrolling of long lists.
- Message: animation and time on screen. The PUP has no sound of its own for it.
- Wave: stripe coordinate (5.1). Known only from the ps3-xmb port, not checked in
  the firmware: uv.y = 0 at the bottom, FresLUT repeating, order of the particles.
- Moment of the first ribbon and particle fade-in; what states 11 and 12 are (5.4).
- Text start of wide rows (196) and vertical text positions to better than about
  5 px (2.3); what dims the parent's neighbours and where the arrow constant of
  sysconf_plugin is (2a). Whether 2.50 pulses the
  title glow. Font of the ticker; member number to font file (2.5).
- Only the menu layout was compared with films of a console, nothing else. The ps3-xmb author compared his
  renderer with captures from RPCS3.
