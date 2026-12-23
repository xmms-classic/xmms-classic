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
