# Games, emulators and the keyboard as a gamepad

`zrn-games` lists and starts every game. `zrn-padmap` turns the keyboard into
an Xbox 360 pad while a game runs. The command lines are in CONTRACT.md; this
page has the rest.

## What you must supply
No game, BIOS or firmware file comes with the system or is downloaded by it.

| System | Emulator | Also needed |
|---|---|---|
| PS3 | RPCS3 | Sony's update file `PS3UPDAT.PUP` from playstation.com: `zrn-games setup ps3 FILE` |
| PS2 | PCSX2 | BIOS copied from your own PS2: into `~/Games/BIOS`, or `zrn-games setup ps2 PATH`; best one per region |
| PS1 | DuckStation | BIOS (512 KB) copied from your own PlayStation, likewise |
| GameCube, Wii | Dolphin | nothing |
| Windows | Proton | nothing |

BIOS files are recognised by their contents, not their names. `zrn-games
systems` says what is missing.

The PS3 firmware is unpacked beside `dev_flash` and moved into place only when
complete, so a failed or interrupted installation leaves the old state; the next
one removes its remains. PS3 is "ready" only if the version file and the needed
modules are all there. RPCS3 0.0.44 aborts at the end of every installation
without a window, after its work is done; `zrn-games` goes by its log and the files.

`setup ps1|ps2` takes one file, a folder or a `.zip` with a whole pack, for both
systems at once. From a pack it takes every BIOS and the files with the same name
that belong to it (`.nvm .mec .rom1 .rom2 .erom`); the rest is reported as
`left_out`. Files already in `~/Games/BIOS` are not overwritten.

## Which BIOS a game gets
PS1 and PS2 games start with the BIOS of the disc's region: USA, Europe or Japan
(with the rest of Asia). The region comes from the licence text of
a PS1 disc or the number in the disc's `SYSTEM.CNF`; else from the file name, such as "(Europe)". `.chd` (version 5) and `.gz` are unpacked for this
only when the game starts, so `list` may say `"region": null` for them; `.ecm`
and `.pbp` are not unpacked (a `.pbp` has its number in the header).

- Several of one region: PS1 takes version 3.0, then the newest; PS2 the newest
  from a retail console.
- None of that region: another one is used, and the log says so.
- Region unknown: PS2 takes USA, then Europe, then Japan; on PS1 DuckStation decides.

`zrn-games bios` shows the setting, `zrn-games bios ps1|ps2
auto|usa|europe|japan` changes it (in `~/.config/zrn-xmb/games.conf`). A BIOS you
choose in the emulator itself stays in use for discs of its region.

DuckStation has a BIOS setting per region and finds the disc's region itself.
PCSX2 has only one setting, so for a disc of another region (and DuckStation, when
a region is set by hand) it gets a settings folder of its own for that start
(`~/.cache/zrn-xmb/start-*`): links to the real one and a copy of the settings
file. Settings changed while playing are taken over at the end, or after a crash
at the end of the next such game. Not taken over: changed folders and the BIOS.

## Where games go
`~/Games/PS3`, `PS2`, `PS1`, `GameCube`, `Wii`, `Windows`, up to four folders deep.

- PS3: disc folders with `PS3_GAME`, or `.iso`. Games installed in RPCS3 show up
  too; `zrn-games setup ps3 FILE.pkg` installs one.
- PS2: `.iso .chd .cso .zso .gz .bin .cue .mdf`
- PS1: `.cue .chd .iso .img .bin .pbp .m3u .ecm .mds .ccd`. The tracks of a
  `.cue` and the discs of a `.m3u` are not listed again.
- GameCube, Wii: `.iso .gcm .ciso .gcz .rvz .wia .wbfs`. The disc header decides
  which of the two it is.

Titles come from the disc; for PS1 and PS2 from the disc's number and the list
in the emulator. `.chd`, `.gz` and `.ecm` files are named after the file. A `.png` with the game's name beside it is its icon. `remove` only hides
a game; `add PATH` brings it back.

## Games on USB drives
`zrn-drives` mounts an external drive when it is plugged in (a Windows drive that was
not shut down completely: read-only). `zrn-games scan PATH` searches it and `choose`
adds what the user ticked; nothing on the drive is changed.

- Windows: folder and program are looked up in `pc-games.tsv.gz`, 44100 PC games made by
  `tools/game-index.py` from the Ludusavi manifest (MIT; data from PCGamingWiki). With so
  many games every short word is the name of one, so a name alone is only listed, not ticked.
  Ticked are games with files that belong to one (Unity, Steam, ...), in a games folder, or
  whose folder has the full, long name. Installers, tools and system folders are left out.
- Discs: only by their contents. A Linux or Windows `.iso` is not a game. `.gz` is not looked into.
- A game on a drive that is not connected stays in the list and says which drive it needs.
  It belongs to the drive's partition ID (`~/.local/share/zrn-xmb/drives.json`), not to its name:
  after renaming the drive everything is as before, and another drive of that name is another
  drive. Its id, prefix and settings hang on the path it was added with. `games/zrn_media.py`.

Test: about 650 ordinary programs, some with names of games: none ticked, 35 listed.

## Emulator settings
Written once, only where no file exists: Vulkan, fullscreen, no wizard, no
update check, folders in `~/Games`, first port on the keyboard's pad and on real
pads. Internal resolution depends on the screen when they are written:

| | up to 768 lines | 1080 lines |
|---|---|---|
| RPCS3 | 720p | 1080p (150 %) |
| PCSX2 | 2x | 3x |
| DuckStation | 4x | 5x |
| Dolphin | 2x | 3x |

RPCS3 and Dolphin name each pad in their settings, so those pad files
(`Default.yml`, `GCPadNew.ini`, `WiimoteNew.ini`) are written again at each start
until you change them in the emulator. For these two, connect a pad before
starting the game. In RPCS3 the keyboard is player 1 and real pads are players
2 and up; with the profile `none` the first real pad is player 1.

GameCube buttons on the pad: A = A, B = X, X = B, Y = Y, Z = RB, L and R =
triggers, C-stick = right stick.

## Keys
While a game runs, mapped keys go to the pad and all others work as usual.
Super, Alt+F4, Ctrl+Alt+F1..F12, Ctrl+Alt+Backspace, volume, brightness and
media keys always pass and cannot be mapped.

**Emergency: Ctrl+Alt+Esc gives the keyboard back** until `zrn-padmap resume`.
It also comes back when the game ends or crashes, or `zrn-padmap` itself dies.

| Action | `racing` | `nfs-mw` |
|---|---|---|
| Gas, brake/reverse | W, S | W, S |
| Steer | A, D | A, D |
| Nitrous, handbrake | Left Shift, Space | Left Shift, Space |
| Gear up, down | not set | Up, Down |
| Speedbreaker, look back, camera | E, Q, C | E, Q, C |
| Menu up, down | Up, Down | I, K (or keypad 8, 2) |
| Menu left, right | Left, Right | J, L (or Left, Right, keypad 4, 6) |
| Confirm, back | Enter, Backspace | Enter, Backspace |
| Select, start/pause | Tab, Esc | Tab, Esc |

Other profiles: `nfs-mw-2012` (the 2012 game on the PC), `nfs-mw-keys` (below),
`gamepad` (a key for every button, for any game) and `none` (plain keyboard).
Need for Speed: Most Wanted gets `nfs-mw`, other known racing series `racing`,
Windows games `none`, everything else `gamepad`. The list is
`/usr/share/zrn-xmb/padmap/match.conf`; `assign GAME_ID PROFILE` overrides it and
`assign GAME_ID default` goes back.

Beyond the contract:

    zrn-padmap status | delete P | show P [SYSTEM]
    zrn-padmap set P steering.attack_ms 120      ramp to full lock; 0 = at once
    zrn-padmap set P steering.release_ms 80      ramp back to the centre
    zrn-padmap set P steering.max_percent 85     largest angle
    zrn-padmap set P steering.opposite last      A and D together
    zrn-padmap set P pad.ps2.nitrous rb          another button, for one system

A key given to an action is taken from the action that had it. User changes are
in `~/.config/zrn-xmb/padmap/`. `capture` reads a key but does not hold it back:
the caller must ignore keys meanwhile.

### Need for Speed: Most Wanted (2005) on the PC
The game itself has no XInput support. Either install the XtendedInput plug-in
(github.com/xan1242/NFS-XtendedInput) and use `nfs-mw`, or bind the pad in the
game's options, or assign `nfs-mw-keys`: it presses the game's own default keys.

## Where the button bindings come from
"Sourced" means a published list, not a test in the game. None of these has been
tried in the real games yet.

| Action | Xbox 360 / PC plug-in | PS2 | GameCube | 2012 game, PS3 |
|---|---|---|---|---|
| Gas | RT | Cross | R | R2 |
| Brake | LT | Square | L | L2 |
| Steer | left stick | left stick | stick | left stick |
| Nitrous | B | L1 | B | Cross |
| Handbrake | A | R1 | A | Square |
| Gear up | right stick up | R2 | Y | D-pad up (assumed) |
| Gear down | right stick down | L2 | X | D-pad down (assumed) |
| Speedbreaker | X | Circle | C-stick up | none in the game |
| Look back | LB | Triangle | C-stick down | right stick down (assumed) |
| Camera | RB | not in the list | not in the list | L1 |
| Back | B | Triangle (assumed) | B (assumed) | Circle (assumed) |

- Xbox 360 / PC: README of NFS-XtendedInput, "Default mapping follows the Xbox
  360 version".
- PS2, GameCube: the control lists on almarsguides.com.
- 2012 game: gamepressure.com's control list. The PC version (`nfs-mw-2012`) uses
  its Xbox 360 column: nitrous A, handbrake X, camera LB; gears and look back
  are assumed. The 2005 game never came out on the PS3, so `nfs-mw` uses the 2012
  buttons there.
- `nfs-mw-keys`: the plug-in's keyboard list, which it calls slightly changed from
  the game's defaults. The Tab and menu keys are assumed.
- PS2 disc numbers in `match.conf`: PCSX2 2.8.2's `GameIndex.yaml`.
- Assumed throughout: `racing` in all other games, and its PS1 and Wii buttons.

## Stopping
`run` and `open` start a guard process that owns everything the emulator starts,
even what detaches itself. On SIGTERM, SIGINT or SIGHUP, or when `zrn-games` is
killed, the guard asks each process once to end and kills what is left after
8 seconds. When the emulator ends by itself, leftovers go the same way.

## Logs
Games and emulators write to the journal as `zrn-app-rpcs3`, `zrn-app-pcsx2`,
`zrn-app-duckstation`, `zrn-app-dolphin` and `zrn-app-proton`, the title first:
`journalctl -t zrn-app-rpcs3 -f`. RPCS3 and PCSX2 are read from their log files, the
others from their output. Without a journal the output stays where it was.

`detail = detailed` in `~/.config/zrn-xmb/logscreen.conf` counts from the next start:

| | normal | detailed |
|---|---|---|
| RPCS3 | without its "notice" lines | everything |
| PCSX2 | its own level | debug level |
| DuckStation | its own level | the same: it has no switch outside its settings |
| Dolphin | warnings and up, main parts | info, more parts |
| Proton | umu's messages | `UMU_LOG=debug`, `PROTON_LOG=1` (slower) |

At most 20 lines a second pass (200 at once); detailed 200 (1000). The rest is
counted: "(N lines left out)". The emulator never waits for the journal.

## Limits
- No rumble on the keyboard's pad.
- RPCS3 has no clean shutdown on a signal: `kill` ends it at once. Save first.
- One emulated game has one keyboard player.

## Installing the emulators
`games/emulators.lock` pins version, address and SHA-256. DuckStation's address
always holds its newest build, so keep the downloaded file.

    games/fetch-emulators.sh DIR              resumable, two connections
    sudo games/install-emulators.sh DIR       in the target: checks, unpacks to /opt/zrn-emu
    sudo games/install-emulators.sh --check   starts each with --version, as nobody

## Tests
    meson test -C build padmap-logic padmap-cli padmap-devices
    games/test/test_games.py games/zrn-games build/src/padmap/zrn-padmap src/padmap/profiles
    src/padmap/vm-test.sh build/src/padmap src/padmap      in a VM without a desktop

`padmap-devices` makes its own keyboard and holds it and the virtual pad
exclusively, or skips. The VM script adds what needs keys nobody holds.

## Store

Game > Store lists games that may be shared freely, downloads them to `~/Games/<system>/<name>`
and adds them to the list. `games/zrn-store` does the work, `src/shell/store.c` shows it.
The catalogue is `/usr/share/zrn-xmb/store.json` (from `games/store.json`): items of the Internet
Archive that were checked one by one, since the licence an uploader ticks there says little.
Another one, a file or an https address in the same format, goes into
`~/.config/zrn-xmb/store.conf`:

    catalogue = https://example.org/store.json

Only https; every file must have the size and SHA-1 of the catalogue; `.zip` files are unpacked,
with `"as"` a file is taken as it is. Only add what its makers allow to be shared.
