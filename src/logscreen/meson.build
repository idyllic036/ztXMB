# zrn-xmb-log: the log on the internal panel. Reached through subdir().
log_args = ['-D_GNU_SOURCE', '-Wno-unused-parameter',
  '-Wno-missing-field-initializers']

executable('zrn-xmb-log',
  files('main.c', 'kms.c', 'screen.c', 'light.c', 'journal.c', 'text.c',
    'logic.c'),
  c_args: log_args,
  dependencies: [dependency('libdrm'), dependency('freetype2'),
    dependency('fontconfig'), dependency('libsystemd', version: '>=254')],
  install: true)

test('logscreen', executable('zrn-xmb-log-test',
  files('test/log_test.c', 'text.c', 'logic.c'),
  c_args: log_args, build_by_default: false))
