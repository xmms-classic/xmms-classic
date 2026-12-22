# Preferences client (prefs/Makefile.am): talks to the player over the
# control socket; installed next to the player so helper discovery finds it.
xmms_prefs = executable(
  'xmms-prefs',
  files(
    'main.c',
    'prefplugin.c',
    'prefs_about.c',
    'prefs_client.c',
    'prefs_equalizer.c',
    'prefs_font.c',
    'prefs_options.c',
    'prefs_plugin.c',
    'prefs_vis.c',
    'prefs_window.c',
  ),
  include_directories: [
    include_directories('..', '../xmms', '../libxmms', '.'),
  ],
  dependencies: [gtk_dep, glib_dep, m_dep, zlib_dep],
  link_with: [libxmms, bitmapfont, gtktheme],
  c_args: ['-DHAVE_CONFIG_H'] + xmms_defines,
  install_rpath: portable_install_rpath,
  install: true,
)
