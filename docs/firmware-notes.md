# Firmware notes

What is inside PS3UPDAT.PUP 4.92 and how `tools/zrn-xmb-extract` and the values
in `xmb-spec.md` were obtained. No Sony data and no keys are in this repository;
extracted files live in `firmware/` and `assets-extracted/`, both ignored.

## Containers
| Layer | What it is | Handling |
|---|---|---|
| PUP | header `SCEUF`, table of (id, offset, size); entry 0x300 is a tar | plain |
| dev_flash_NNN.tar.* | SCE package: encrypted header, then AES-128-CTR sections, some zlib | keys from the user's `--keys` file |
| inner tar | `dev_flash/...` | plain |
| RCO | big-endian PRF tree: pages, objects, animations, texts, images, sounds; zlib | own reader |
| GIM | indexed 4/8 bit or direct colour, swizzled (Morton) or linear | own reader |
| VAG | 4-bit ADPCM, one block chain per channel | own decoder |
| QRC | `QRCF` element tree: wave parameters, textures, shaders | own reader |
| RAF | `RAFO` tree: start-up scene, GTF textures, compiled script (VSMX) | own reader and script lister |
| P3T | theme: element tree with icons and wallpapers | own reader |
| AC3 | start-up chime | ffmpeg |
| layout tables | `vsh/etc/layout_grid_table_*`, `layout_factor_table_*` | text |

The formats were checked against public descriptions: RPCS3 (PUP, SCE, tar),
RCOMage (RCO), rco-dump (RCOF tree). The code is our own.

## What is in it
122 RCO containers, two start-up chimes, 219 system modules, fonts, 29 wallpapers
and theme pictures, 24 month backgrounds of the wave with 18 parameter presets.
Default run: 794 icons, 42 sounds, 29 wallpapers, 28 fonts, 59 wave files and
`wave/data/` (223), 6
start-up files, layouts, English texts, 0 problems. With `--web` 45 sounds.

Not in 4.92:
- the "start of a program" sound (`gameboot_*.ac3`): the module still names the
  file, the file is gone. `--web` gets it from archive.org, checked by SHA-256
  and marked `"origin": "web"`. archive.org also has the
  current start-up chime (`coldboot2_*`), byte-identical to the one in the PUP;
  that speaks for the source but does not prove the other files.
- a sound of its own for notifications
- a layout set for 768 lines
- a "Reassign Controller Buttons" screen

## Tools
The tool needs python and python-pillow, python-cryptography when it reads a PUP,
and optionally ffmpeg (chimes, 48 kHz). No vgmstream.

REA 6.5.0 (`rea-agents`) could not be used: it refuses the modules with "Cannot
open artifact: unsupported ELF architecture" (64-bit big-endian PowerPC). Its
doctor also asks for Ghidra 12.1.x; 12.2 is installed. Direct method instead:
- Ghidra 12.2 headless, language PowerPC:BE:64:A2ALT-32addr, after applying the
  module relocations and resolving the import tables between modules
- own small disassemblers for PowerPC (the decompiler loses float arguments),
  for the SPU programs of the wave, and for the RSX shader code
- a simulation of the wave from the formulas as a check
Decompiler output stays in `firmware/dec/`. Of the system modules the tool unpacks
only custom_render_plugin, for `wave/start_sheet.json` and `wave/data/`.

## The ps3-xmb port
https://github.com/Steinkoloss/ps3-xmb (GPL-2.0-or-later, commit 7f9ba1a) is a port
of the same renderer. Its author checked it against RenderDoc captures of the XMB in
RPCS3. We use its renderer and its import format.
- `wave/data/{reference,shaders,cpu}`: 223 files, byte-identical to the output of
  its importer for our 4.92 update. Its checksums are for 4.93; all 162 inputs are
  the same in both. Unpacking is our own code; translating the shaders and
  relocating the module is its code, in `tools/ps3xmb/` (each file names origin and
  changes). Its `sce.py` contains keys and is not included.
- With `--dev-flash` there is no update file: `source_sha256` in
  `reference/manifest.json` is null. Everything else is the same.

Where it and our earlier spec differed:
| Point | Firmware code supports |
|---|---|
| day/night weight 3w^2-2w^3, not linear | the port (0x39d6c, 0x1e8c8) |
| months blend by day | the port (0x10900, 0x52ad8) |
| glare: 6 levels from 128x64 | the port (0x25cb4) |
| ribbon adds up in a two-channel 8-bit target | the port (encode table 0x4b928) |
| picture and ramp: v = 0 at the bottom | not checked; captures only |
| Fresnel table repeats | not checked; captures only |
| particles after the glare | not checked; inferred from captures |

Not in the port, read by us: curve of the start-up blend, `_Alpha` cross-fade, times
of the colour and factor fades (`xmb-spec.md` 5.2, 5.4, 6).

## What did not work, and corrections
- psdevwiki.com answers 403 to programs; it was not used.
- `--all` leaves out 224 pictures of the two on-screen keyboard containers (an
  unknown palette arrangement). The XMB does not use them.
- The wave does not use the interface library's camera, as first assumed, but one
  of its own (`xmb-spec.md` 5.1).
- Earlier versions of the spec asked for 10000, then 20000 steps from a flat start
  sheet. Both came from a mistake in the test script: the sheet was transposed
  (x across the wave instead of along it). Found by the shell work; the spec now
  has a start with a damped phase, 5000 steps in all.
- The x8 in the composite shader is a texel position, not a brightness; an earlier
  version of the spec had the ribbon 8 times too bright.
- "Blend mode 3" and the 3.0 s start-up blend were wrong readings: the number is a
  slot, and the time is ignored for that blend type.
- A 1080p capture of firmware 2.50 showed wrong text rules. The text start 187 was
  the default of the item skin, not what the rows use; the "28 above" title line
  belongs to layout states normal rows do not use; `font.ui` was NR-R-JPN, but
  Latin text comes from RD-R-LATIN2. Corrected in `xmb-spec.md` 2.3 and 2.5 and
  in the extractor's font roles. 2.50 and 4.92 also really differ (title size,
  text start, child list position, arrow); the spec marks each case.
- The title glow does pulse in 4.92 (1.2 s); earlier "no period found".
- A film of 4.92 (hand-held, so with perspective) was used as a check on the menu.
  It confirmed the 32 px title, the text start and the glow pulse. It refuted two
  claims: the parent and arrow positions were given for all categories but hold
  only for those with factor 22, and the parent's neighbours are dimmed. It also
  showed that System Settings follows the layout of sysconf_plugin.
- The extractor lost numbers: an RCO value is grid + factor * plain number, but the
  tool kept only the grid part. 88 objects had wrong values, among them the status
  plate, the clock and the on-screen messages. Fixed; only `layout/*.json` changes.
- The icon box of ordinary entries is 194x194 at 1080, not 194x128.
- Message animation and the delay before key repeat were not read. Full list: `xmb-spec.md` section 8.
- Only the menu layout was compared with films of a console.
