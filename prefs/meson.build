# Preferences client: talks to the player over the
# control socket; installed next to the player so helper discovery finds it.
xmms_prefs = executable(
  'xmms-prefs',
  files(
    'main.c',
    'prefplugin.c',
    'prefplugin_async.c',
    'prefs_about.c',
    'prefs_async_state.c',
    'prefs_client.c',
    'prefs_client_async.c',
    'prefs_client_config.c',
    'prefs_client_plugin.c',
    'prefs_client_transport.c',
    'prefs_equalizer.c',
    'prefs_font.c',
    'prefs_options.c',
    'prefs_options_async.c',
    'prefs_plugin.c',
    'prefs_plugin_ops.c',
    'prefs_vis.c',
    'prefs_window.c',
    'prefs_window_async.c',
  ),
  include_directories: [
    include_directories('..', '../xmms', '../libxmms', '.'),
  ],
  dependencies: [gtk_dep, glib_dep, m_dep, zlib_dep],
  link_with: [libxmms, bitmapfont, gtktheme, xmms_trace],
  c_args: ['-DHAVE_CONFIG_H'] + xmms_defines,
  install_rpath: portable_install_rpath,
  install: true,
)
