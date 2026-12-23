# XMB behaviour and layout

Source: the user's own system software 4.92. Tags on every value:
**[measured: file/how]** read from a firmware file or its code,
**[published: URL]**, **[estimate]** not confirmed.
All positions are for 1920x1080 unless stated. Sections marked OPEN are being
measured; "not confirmed" lists what the firmware did not settle.

## 1. Coordinates and layout sets
- Scene units are pixels; origin = centre of the parent, x right, y up.
  Screen centre = (960, 540) from the top left.
  [measured: layout_grid_table_1080.txt entries 11-14 = -960, 960, 540, -540]
- There are four layout sets: 1080, 720, 480 and 272. Each is a pair of number
  lists (`layout_grid_table_N.txt`, 4601 entries, and
  `layout_factor_table_N.txt`, 143 entries). Resources refer to entries by
  index, so the same scene is laid out per resolution.
  [measured: vsh/etc, paths referenced in vsh.self]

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
  That the home columns use type 1 is inferred from the gap, not read from the
  caller: [estimate].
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
  Boxes used by the real home items: OPEN.
- Per display state the scales change: state 2/3 selected 1.25, not selected
  0.42; state 4 selected 0.75. [measured: 0x3fbc30]
- Text starts 187 / 124.5 / 83 right of the icon centre (x 752 at 1080), left
  aligned. [measured: 0x3fd29c, grid 24]
- One line: vertically centred 5 / 3 / 3 above the row centre. With a second
  line: baseline of the title 28 / 16 / 14 above, top of the second line
  18 / 15 / 10 below the row centre. [measured: 0x3f85bc; grid 89, 78, 79]
- Text size 32 / 22 / 18 (title), 18 / 13 / 11 (second line), 19 / 14 / 13
  (third text, e.g. a value). [measured: 0x3fd29c; grid 18, 23, 22]
- Widths before clipping or marquee: title 964 / 642 / 345, second line
  900 / 600 / 400. [measured: grid 45, 60]
- When an icon is drawn larger than 1.0 the text moves right by half of the
  growth. [measured: 0x3f85bc, 0x400da8]
- Icon shadow: a copy at (+3, -3). [measured: 0x3fbc30] Its softness and
  colour: not confirmed.

### 2.4 Text anchors
Low digit: 0 centred, 1 left, 2 right, 3 centred but left when too long. High
digit: 0 vertical centre, 1 y is the top, 2 y is the bottom, 3 y is the first
baseline, 4 y is the last baseline. [measured: 0x38dad0]
In the RCO layouts the anchor is in the upper 16 bits (0x320000 = 0x32).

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
- Depth n: the whole menu moves left by 262 / 174 / 116 per level (factor 22);
  offset = that * d, d = n for n <= 1 and n + 0.5 beyond. A category may
  choose 278 / 184 / 124 or 360 / 240 / 160 instead (factor 23, 24).
- 200 ms, mode 5. The other categories fade to 0 and the label of the selected
  category fades to 0, same time; both return when leaving.
- Option panel open: d += 0.6 (level 0x30: 0.7) and the menu goes to alpha 0.4.
- Hiding the menu (start of a program): fade out in 240 ms and move towards the
  viewer. With the long variant: 500 ms fade, 240 ms delayed. Showing it: 380 ms
  or 200 ms * 1.5.

## 3. Status area
Top-right indicator, children relative to `indi_adjust` at (830, 436):
[measured: xmb_plugin_normal.rco page_xmb_indicator, grid 656/657]
clock right aligned, baseline y -12 (right edge x 1790, baseline y 116 from the
top), text size 26 / 18 / 17 (grid 19), white, shadow offset (4, -5) in 25 %
grey; icons 32x32 at x -244 message, -274 chat, -342 online (number at +14,+2,
size 19 / 14 / 13), -376 avatar, -410 plus. Plate `status.background` 560x82,
its top right corner in the top right corner of the screen (anchor 0x12).
How the plain numbers in the file scale for 720 and 480: not confirmed.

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
  the screen. [measured: lines.qrc]
- Day/night mix: NIGHT2DAY 0.0-5.16611 h, DAY2NIGHT 18.498-20.3312 h,
  DAYSPREAD 2.68038, NIGHT BLEND 0.499947. [measured: override/day/BACKGROUND.mnu]
  The effective schedule is in the code: key times 0 night, 1 night, 5 dawn,
  7 dawn, 11 day, 13 day, 17 dusk, 19 dusk, 23 night, 24 night (hours); every
  parameter is blended linearly, t = (h - h0) / (h1 - h0).
  [measured: custom_render_plugin 0x11600, table 0x9c98c]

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
5.1 is [measured] at the address given, except where marked.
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
Start state: the module holds a ready table (x from 5.9 down to 0). The tool
does not export it. Start instead with a flat sheet, `pos=((18-i)*LENGTH,
END_Y/2, END_Z/2)`, vel 0, and run about 10000 steps before the first frame:
the sheet swings along x at first and settles after roughly 4500 steps (seen in
the simulation). [start by pre-run: own replacement, not the original]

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
Each new FFD shader fades in over 200 frames with S(t). [0x4a220]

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

**Step 6, light.** Drawn as triangle strips, blending ONE+ONE. All vectors are
in clip space (xyz without divide). [lines1.vpo, lines1.fpo, 0x4c94c]
```
P = clip.xyz;  V = P/|P|;  N = n/|n|
w = MIPMAP_BIAS * |dot(V,n)| / |P|
s = clamp(frac(u*SPACING)-THINNESS,0,1)/(1-THINNESS)
value = alpha * ( LUT.r(|dot(V,N)|*w) * FRESNEL*w
                + LUT.g(|dot(V,N)|*w) * BRIGHTNESS*w * stripe(s, w) )
light = 8 * clamp(value,0,1)
```
LUT = `wave/TGA_freslut1.png` (512 x 1, clamp). [loaded at decompiled source line 49900, FresLUT]
stripe is a texture with 4 rows, r = row/3, x = 0..1:
`min(1, pow(1.01-4(x-0.5)^2, 20 r^3) * (0.5 r+0.5))`. [0x4bad0]
FALLOFF is not read by the shaders. With THINNESS 1 (all presets) s is 0/0;
use s = 0, which gives a closed sheet instead of single lines.
[s = 0: estimate, hardware result not confirmed; the picture fits]

**Step 7, composite.** [LinesController.fpo/.vpo]
```
colour = month_picture(uv) * mix(Colour1, Colour2, uv.y)
       + light * mix(Colour3, Colour4, uv.x)
colour = tone(colour) + noise/8
```
Colour1..4 are BACKGROUND "1 RED".."4 BLUE". The month picture is enlarged
bicubically from 64 x 32 (bg_copy.fpo). uv.y direction (top or bottom = 0) does
not matter for the home presets, where Colour1 = Colour2.
tone() is a lookup texture made elsewhere; parameters EXPOSURE and WHITE LEVEL
and the shader names `_Exposure`, `_WhiteSqrRcp` point to
`c*E*(1+c*E/W^2)/(1+c*E)`. [estimate]
Glare: bright pass with GLARE THRESH, blur, added with GLARE LEVEL.
[structure measured: GlareSource/ApplyGlare/ToneApplyDisplay.fpo; amounts and
blur widths not confirmed]

**Home values** (day preset): TIMESTEP 2, LENGTH .306001, TENSION .25,
DAMPING .0001, PERTURBATION .0998587, END (3,.4,.2), FFD_PARAM_1 -1.33509,
SCALE1 (5.67726,1.00077,1), SCALE2 (3.2,1.27579,2.88782),
OFFSET (0,-.469999,0), POS (-8.2,-1.08844,-6.40287),
ANG (-.994157,.0867576,.065364) 18.1208 deg, MIPMAP_BIAS 1.86707,
FRESNEL .638971, BRIGHTNESS .701917, SPACING 407.658, THINNESS 1.
[measured: wave/params.json, default + override day]
So T moves 0.12 per second and the travelling sine 0.3 rad per second; a full
phase cycle is 833 s. [derived]

Particles: values are in `wave/params.json` (PARTICLES*); emission and drawing
code was not read. [not confirmed]

## 6. Start-up
Scene script (`boot/coldboot.script.txt`) and timeline `anim_coldboot2`
(`layout/custom_render_plugin.json`). Times in seconds from the start of the
sequence. [measured: coldboot.raf script, custom_render_plugin.rco]

| t | What |
|---|---|
| 0.0 | wave preset `coldboot2`; logo scene starts; everything of the menu hidden |
| 1.5 | logo alpha 0 to 1 in 1.3 s while a point light moves from (-3, 0.5) to (0, 0.5) relative to the logo, colour 0 to 1, attenuation (1,0,0) to (.1,.1,.1): the logo is lit from left to right |
| 2.55 | soft (blurred) logo layer alpha 0 to 1 in 0.5 s, bezier (.1, 0, .1, 1) |
| 3.3 | soft layer to 0 in 0.5 s (same curve); small "PlayStation 3" footer to 1 in 0.5 s |
| 4.0 | wave goes to the normal background (event NormalBG2) |
| 4.3 | logo, footer and light fade out in 1.2 s, bezier (.8, 0, .8, 1) |
| 5.5 | menu appears (event ShowGUI), input unlocked |
| 10.0 | sequence finished |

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
