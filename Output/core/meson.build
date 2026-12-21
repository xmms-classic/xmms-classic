# Shared output pipeline, linked into the output plugins. Private static
# library matching the noinst libtool convenience library in Makefile.am.
outputcore = static_library(
  'outputcore',
  files(
    'output_core.c',
    'output_convert.c',
    'output_pump.c',
  ),
  include_directories: include_directories('.'),
  dependencies: [glib_dep, threads_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: true,
  install: false,
)
