# Window Maker dock client.
wmxmms = executable(
  'wmxmms',
  files(
    'getopt.c',
    'getopt1.c',
    'async_client.c',
    'playback_client.c',
    'timeout.c',
    'wmxmms.c',
    'dock.c',
  ),
  include_directories: [
    include_directories('..', '.'),
  ],
  dependencies: [gtk_dep, glib_dep, x11_dep, xext_dep, m_dep],
  link_with: [libxmms, xmms_trace, xmms_trace_input],
  c_args: ['-DHAVE_CONFIG_H'] + xmms_defines,
  install_rpath: portable_install_rpath,
  install: true,
)

install_data('wmxmms.xpm', install_dir: xmms_datadir)
