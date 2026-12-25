audio_library_lib = static_library(
  'audio-library',
  files('audio-library.c', 'audio-library-child.c'),
  include_directories: [include_directories('..')],
  dependencies: [glib_dep, gmodule_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: true,
  install: false,
)

xmms_audio_library = executable(
  'xmms-audio-library',
  files('audio-library-main.c', 'bench-input-stubs.c'),
  include_directories: [include_directories('..')],
  dependencies: [glib_dep, gmodule_dep, gtk_dep],
  link_with: [audio_library_lib, libxmms],
  export_dynamic: true,
  install: false,
)

# Measurement helper: one control command per invocation, used by the
# Preferences measurement harness. Not installed and not a test.
xmms_prefs_trigger = executable(
  'xmms-prefs-trigger',
  files('prefs-trigger.c'),
  include_directories: [include_directories('..')],
  dependencies: [glib_dep],
  link_with: [libxmms],
  install: false,
)

# Measurement helper: one XTest pointer click per invocation. Not
# installed and not a test.
xtst_for_tools = dependency('xtst', required: false)
if not xtst_for_tools.found()
  xtst_for_tools = cc.find_library('Xtst', required: false)
endif
xmms_xtest_click = executable(
  'xmms-xtest-click',
  files('xtest-click.c'),
  include_directories: [include_directories('..')],
  dependencies: [glib_dep, x11_dep, xext_dep, xtst_for_tools],
  install: false,
)

# Measurement helper: one XTest key sequence per invocation. Not
# installed and not a test.
xmms_xtest_key = executable(
  'xmms-xtest-key',
  files('xtest-key.c'),
  include_directories: [include_directories('..')],
  dependencies: [glib_dep, x11_dep, xtst_for_tools],
  install: false,
)

shared_module('vis_sink', 'vis-sink.c', dependencies: [glib_dep], install: false)
executable(
  'vis-observe',
  'vis-observe.c',
  dependencies: [glib_dep, x11_dep],
  link_with: xmms_trace,
  install: false,
)
