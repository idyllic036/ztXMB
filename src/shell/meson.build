# zrn-xmb-shell: the menu. Reached from the top level by subdir().
shell_deps = [
  dependency('wayland-client'), dependency('wayland-cursor'), dependency('wayland-egl'),
  dependency('egl'), dependency('glesv2'), dependency('xkbcommon'),
  dependency('glib-2.0', version: '>=2.74'), dependency('pangocairo'), dependency('cairo'),
  dependency('fontconfig'), dependency('freetype2'), dependency('librsvg-2.0'), dependency('libjpeg'),
  dependency('libpipewire-0.3'),
  meson.get_compiler('c').find_library('m', required: false),
]

# The original's background, from ps3-xmb (GPL-2.0-or-later, see wave-original/ORIGIN).
add_languages('cpp', native: false)
shell_scene = static_library('zrn-xmb-scene', 'wave_scene.cpp', 'wave_programs.cpp',
  'wave-original/RopeSolver.cpp', 'wave-original/ParticleLoop.cpp', 'wave-original/SurfaceEvaluator.cpp',
  'wave-original/GlProgram.cpp', 'wave-original/Renderer.cpp', 'wave-original/OriginalScene.cpp',
  'wave-original/OriginalSimulation.cpp',
  include_directories: include_directories('.', 'wave-original', 'wave-original/gui'),
  override_options: ['cpp_std=c++20', 'optimization=2'],
  # The arithmetic has to come out as on the console.
  cpp_args: ['-ffp-contract=off', '-fno-fast-math', '-fwrapv', '-fno-strict-aliasing',
    '-Wno-unused-parameter'] +
    # Qt's libraries refuse copy relocations, which a PIE would make otherwise.
    meson.get_compiler('cpp').get_supported_arguments('-fPIC', '-mno-direct-extern-access'),
  dependencies: [dependency('Qt6Core', method: 'pkg-config'), dependency('egl'), dependency('threads')])

shell_args = ['-D_GNU_SOURCE', '-DXMB_VERSION="' + meson.project_version() + '"']
systemd = dependency('libsystemd', required: false) # own names in the journal for started programs
if systemd.found()
  shell_deps += systemd
  shell_args += '-DHAVE_SYSTEMD'
endif

shell_scanner = find_program(dependency('wayland-scanner', native: true).get_variable('wayland_scanner'))
shell_protocols = [
  meson.project_source_root() / 'protocol/wlr-layer-shell-unstable-v1.xml',
  meson.project_source_root() / 'protocol/zrn-xmb-v1.xml',
  # wlr-layer-shell refers to xdg_popup.
  dependency('wayland-protocols').get_variable('pkgdatadir') / 'stable/xdg-shell/xdg-shell.xml',
]
shell_generated = []
foreach xml : shell_protocols
  shell_generated += custom_target(input: xml, output: 'shell-@BASENAME@-client.h',
    command: [shell_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
  shell_generated += custom_target(input: xml, output: 'shell-@BASENAME@.c',
    command: [shell_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
endforeach

executable('zrn-xmb-shell',
  'main.c', 'wl.c', 'offscreen.c', 'scene.c', 'boot.c', 'gameboot.c', 'wave.c', 'ribbon.c', 'gfx.c', 'text.c',
  'images.c', 'icons.c', 'icontheme.c', 'ui.c', 'ui_draw.c', 'audio.c', 'gamepad.c',
  'status.c', 'util.c', 'apps.c', 'media.c', 'games.c', 'stream.c', 'drives.c', 'gamescan.c', 'store.c', 'update.c', 'setup.c', 'files.c', 'pages.c', 'pages_draw.c', 'padmap.c', 'running.c', 'users.c',
  'settings.c', 'set_sound.c', 'set_display.c', 'set_datetime.c', 'set_theme.c',
  'set_system.c', 'set_network.c', 'set_bluetooth.c', 'set_power.c',
  shell_generated,
  c_args: shell_args,
  link_with: shell_scene, dependencies: shell_deps, install: true)
