# Shared output pipeline, linked into the output plugins. Private static
# static helper library shared by the output adapters.
outputcore = static_library(
  'outputcore',
  files(
    'output_core.c',
    'output_convert.c',
    'output_pause.c',
    'output_pump.c',
    'output_wake.c',
  ),
  include_directories: include_directories('.'),
  dependencies: [glib_dep, threads_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: true,
  install: false,
)
