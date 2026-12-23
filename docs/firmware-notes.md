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
Default run: 794 icons, 42 sounds, 29 wallpapers, 28 fonts, 58 wave files, 6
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
Decompiler output stays in `firmware/dec/`. The tool itself does not touch system
modules.

## What did not work, and corrections
- psdevwiki.com answers 403 to programs; it was not used.
- `--all` leaves out 224 pictures of the two on-screen keyboard containers (an
  unknown palette arrangement). The XMB does not use them.
- The wave does not use the interface library's camera, as first assumed, but one
  of its own (`xmb-spec.md` 5.1).
- A flat start sheet needs about 20000 steps with the day values; an earlier
  version of the spec said 10000.
- The x8 in the composite shader is a texel position, not a brightness; an earlier
  version of the spec had the ribbon 8 times too bright.
- Glare blur, particles, message animation and the delay before key repeat were
  not read. Full list: `xmb-spec.md` section 8.
- Nothing was compared with a running console.
