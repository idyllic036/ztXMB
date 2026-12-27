# The menu on macOS

`meson.build` builds only `src/shell` there. The Linux build does not use any of
the files below.

| Linux | macOS |
|---|---|
| wl.c (Wayland, EGL) | sdl.c (SDL3): window, keyboard, mouse, frames |
| gamepad.c (evdev) | gamepad_sdl.c |
| audio.c, PipeWire part | audio.c, SDL part; the mixer is shared |
| gfx.c, EGL contexts | gfx_mac.c (CGL) |
| status.c, /proc and /sys | status_mac.c (IOKit, SystemConfiguration, sysctl) |
| EGL, GLES2 and GL headers, immintrin.h | mac/ (immintrin.h leads to sse2neon) |

## OpenGL 4.1
The wave's shaders ask for 4.3. `lowerToGl41()` in `wave-original/gui/small_gui.h`
takes `binding=` out of them, which `setBindings()` then sets through the API, and
adds `packHalf2x16()` and `unpackHalf2x16()`. Primitive restart uses the index
0xffff of OpenGL 3.1 instead of the fixed index of 4.3.

## Different from Linux
- It is a program among others: it cannot lie over a running game, and does not
  know which programs run. Without the keyboard focus it ignores controllers.
- Photos, music and videos open with the program set in the Finder
  (`photo_command`, `music_command` and `video_command` change that).
- Users has Standby Mode and Quit XMB. Network, Bluetooth, brightness, power and
  volume settings are missing.
- The sound device is closed after 20 silent seconds, or the Mac would not sleep.
- Assets: `ZRN_XMB_ASSETS`, `~/.local/share/zrn-xmb/assets`, `Resources/assets` of
  an application bundle, then `assets-extracted/` of the source it was built from.
