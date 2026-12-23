# zrn-xmb-shell: the menu. Reached from the top level by subdir().
shell_deps = [
  dependency('wayland-client'), dependency('wayland-cursor'), dependency('wayland-egl'),
  dependency('egl'), dependency('glesv2'), dependency('xkbcommon'),
  dependency('glib-2.0', version: '>=2.74'), dependency('pangocairo'), dependency('cairo'),
  dependency('fontconfig'), dependency('freetype2'), dependency('librsvg-2.0'), dependency('libjpeg'),
  dependency('libpipewire-0.3'),
  meson.get_compiler('c').find_library('m', required: false),
]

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
  'main.c', 'wl.c', 'offscreen.c', 'scene.c', 'boot.c', 'wave.c', 'gfx.c', 'text.c',
  'images.c', 'icons.c', 'icontheme.c', 'ui.c', 'ui_draw.c', 'audio.c', 'gamepad.c',
  'status.c', 'util.c', 'apps.c', 'media.c', 'games.c', 'padmap.c', 'running.c', 'users.c',
  'settings.c', 'set_sound.c', 'set_display.c', 'set_datetime.c', 'set_theme.c',
  'set_system.c', 'set_network.c', 'set_bluetooth.c', 'set_power.c',
  shell_generated,
  c_args: ['-D_GNU_SOURCE', '-DXMB_VERSION="' + meson.project_version() + '"'],
  dependencies: shell_deps, install: true)
