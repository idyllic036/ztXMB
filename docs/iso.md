# The ISO

`iso/build.sh WORKDIR` makes it (as root on Arch Linux); the ISO job on GitHub
does the same, puts it in the release and tries it in a virtual machine
(`iso/test/test.py`): BIOS start, live system, a Windows game, the setup, and the
installed system.

| | |
|---|---|
| `iso/profile/` | archiso profile: packages, files, start menus |
| `iso/pkg/PKGBUILD` | packages for the pictures and sounds, the emulators and Proton |
| `src/shell/setup.c` | the setup: time zone, user, password, drive, progress |
| `ztxmb-install` | does the work: `drives` lists them, `run` installs (JSON lines) |

Start menu: "ztXMB" runs from the medium, "Install ztXMB on a drive" opens the
setup (`ztxmb.install` on the kernel command line); it is also in Settings >
System Settings. Installing needs UEFI and takes a whole drive of 16 GB or more.
The log is `/run/ztxmb-install.log`.

The live user is `xmb`, without a password. Settings and games of the live
system are in memory and gone after a restart. The first Windows game downloads
umu's runtime. BIOS files and the PS3 firmware are not included, see games.md.

A drive with Ventoy starts the ISO as a file.

## Drivers
| | |
|---|---|
| NVIDIA GTX 16, RTX 20 and newer | nvidia-open |
| older NVIDIA | nouveau, loaded by `ztxmb-gpu` when NVIDIA's driver has not taken the card |
| AMD, Intel | amdgpu, radeon, i915, xe with Mesa |
| no usable graphics chip | drawn by the processor |
| Wi-Fi, Bluetooth | firmware for Intel, Realtek, MediaTek, Atheros/Qualcomm, Broadcom, Marvell |
| Sound | all of the kernel, SOF firmware |
