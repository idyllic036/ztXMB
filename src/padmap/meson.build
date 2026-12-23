# zrn-padmap: the keyboard as an Xbox 360 pad. Reached through subdir().
padmap_evdev = dependency('libevdev')
padmap_data = get_option('prefix') / get_option('datadir') / 'zrn-xmb' / 'padmap'
padmap_args = ['-D_GNU_SOURCE', '-DDATA_DIR="@0@"'.format(padmap_data)]
padmap_core = static_library('padmap-core', 'names.c', 'ini.c', 'engine.c', 'profile.c',
  c_args: padmap_args, dependencies: padmap_evdev)
padmap_exe = executable('zrn-padmap', 'main.c', 'run.c', link_with: padmap_core,
  c_args: padmap_args, dependencies: padmap_evdev, install: true)

install_data('profiles/racing.ini', 'profiles/nfs-mw.ini', 'profiles/nfs-mw-2012.ini',
  'profiles/nfs-mw-keys.ini', 'profiles/gamepad.ini', 'profiles/none.ini', 'profiles/match.conf',
  install_dir: padmap_data)
install_data('70-zrn-padmap.rules',
  install_dir: get_option('prefix') / 'lib' / 'udev' / 'rules.d')
install_data('zrn-padmap.conf',
  install_dir: get_option('prefix') / 'lib' / 'modules-load.d')

test('padmap-logic', executable('padmap-test', 'test/logic.c', link_with: padmap_core,
  include_directories: '.', c_args: padmap_args, dependencies: padmap_evdev),
  args: [meson.current_source_dir() / 'profiles', meson.current_source_dir() / 'profiles/match.conf'])
test('padmap-cli', find_program('test/cli.sh'), args: [padmap_exe, meson.current_source_dir() / 'profiles'])
# Needs /dev/uinput; exits 77 (skipped) when it cannot run without touching
# the desktop. See the comment in the file.
test('padmap-devices', executable('padmap-devtest', 'test/devices.c',
  c_args: padmap_args, dependencies: padmap_evdev),
  args: [padmap_exe, meson.current_source_dir() / 'profiles'], is_parallel: false, timeout: 60)
