# Generated localization header in the <xmms/i18n.h> build-tree layout used by
# the Autotools build and by libxmms's "../xmms/i18n.h" includes.
conf_nls = configuration_data()
if enable_nls
  conf_nls.set('ENABLE_NLS', 1)
endif
i18n_h = configure_file(
  input: '../meson/i18n.h.meson',
  output: 'i18n.h',
  configuration: conf_nls,
)

# Private static libraries (noinst_LIBRARIES in xmms/Makefile.am). The
# player links them directly; prefs and vis reuse them in later ports.
# noinst_LIBRARIES compile without PIC; pic: false preserves the executable's
# copy relocations and the exported host symbol list.
if not have_zlib
  error('The xmms-classic player requires zlib')
endif

bitmapfont = static_library(
  'bitmapfont',
  'bitmapfont.c',
  dependencies: [glib_dep, gtk_dep, zlib_dep, m_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: false,
  install: false,
)

gtktheme = static_library(
  'gtktheme',
  'gtktheme.c',
  dependencies: [gtk_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: false,
  install: false,
)

# XMMS_DEFINES from configure.in, plus the build-tree helper paths that
# xmms/Makefile.am adds to INCLUDES.
plugin_subdirs_arg = ''
foreach dir : plugin_subdirs
  if plugin_subdirs_arg != ''
    plugin_subdirs_arg += ','
  endif
  plugin_subdirs_arg += '"' + dir + '"'
endforeach

xmms_prefs_build_path = meson.project_build_root() / 'prefs' / 'xmms-prefs'
xmms_vis_build_path = meson.project_build_root() / 'vis' / 'xmms-vis'

xmms_c_args = [
  '-DHAVE_CONFIG_H',
  '-DDATA_DIR="' + xmms_datadir + '"',
  '-DPLUGIN_DIR="' + plugindir + '"',
  '-DBUILD_PLUGIN_DIR="' + meson.project_build_root() + '"',
  '-DXMMS_SOURCE_DIR="' + meson.project_source_root() + '"',
  '-DPLUGINSUBS=' + plugin_subdirs_arg,
  '-DLOCALEDIR="' + localedir + '"',
  '-DXMMS_PREFS_BUILD_PATH="' + xmms_prefs_build_path + '"',
  '-DXMMS_VIS_BUILD_PATH="' + xmms_vis_build_path + '"',
]

xmms_classic_sources = files(
  'bmp.c',
  'skin.c',
  'util_config.c',
  'util_text.c',
  'util_font.c',
  'util_scale.c',
  'util_menu.c',
  'flyout_menu.c',
  'flyout_menu_nav.c',
  'util_dialog.c',
  'util_addurl.c',
  'util_filebrowser.c',
  'output.c',
  'fft.c',
  'input.c',
  'effect.c',
  'general.c',
  'visualization.c',
  'vis_frame.c',
  'fullscreen.c',
  'pluginenum.c',
  'outputplugin.c',
  'playlist.c',
  'playlist_notify.c',
  'playlist_playback.c',
  'playlist_load.c',
  'playlist_sort.c',
  'playlist_info.c',
  'playlist_api.c',
  'controlsocket.c',
  'controlsocket_actions.c',
  'control_server.c',
  'control_backend.c',
  'vis_host_plugins.c',
  'vis_host_lifecycle.c',
  'vis_host_control.c',
  'dock.c',
  'skinnedwin.c',
  'skinnedwin_chrome.c',
  'skinnedwin_layout.c',
  'widget.c',
  'sbutton.c',
  'pbutton.c',
  'tbutton.c',
  'textbox.c',
  'menurow.c',
  'hslider.c',
  'monostereo.c',
  'vis.c',
  'svis.c',
  'number.c',
  'playstatus.c',
  'playlist_list.c',
  'playlist_slider.c',
  'playlist_popup.c',
  'eq_graph.c',
  'eq_slider.c',
  'eq_state.c',
  'main.c',
  'mainwin_menu.c',
  'mainwin_menu_build.c',
  'mainwin_menu_table.c',
  'mainwin_config.c',
  'mainwin_window.c',
  'mainwin_events.c',
  'mainwin_dialogs.c',
  'mainwin_list.c',
  'mainwin_playlist_dialog.c',
  'mainwin_jtf.c',
  'mainwin_queue.c',
  'jtf_search.c',
  'mainwin_controls.c',
  'mainwin_menu_cb.c',
  'mainwin_icons.c',
  'mainwin_create.c',
  'mainwin_view.c',
  'mainwin_volume.c',
  'mainwin_idle.c',
  'cmdline.c',
  'gtk_mcp.c',
  'skinwin.c',
  'prefs_config.c',
  'prefs_launch.c',
  'playlistwin.c',
  'playlistwin_content.c',
  'playlistwin_input.c',
  'playlistwin_dialogs.c',
  'playlistwin_menu.c',
  'playlistwin_delete.c',
  'eq_presets.c',
  'eq_presets_winamp.c',
  'eq_presets_group.c',
  'eq_presets_ui.c',
  'eq_presets_dialog.c',
  'eq_presets_manage.c',
  'eq_presets_files.c',
  'eq_presets_group_list.c',
  'equalizer.c',
  'equalizer_window.c',
  'equalizer_keys.c',
  'hints.c',
  'sm.c',
  'getopt.c',
  'getopt1.c',
  'urldecode.c',
  'dnd.c',
  'mkdtemp.c',
)

xmms_classic_deps = [
  gtk_dep,
  glib_dep,
  gmodule_dep,
  threads_dep,
  x11_dep,
  xext_dep,
  m_dep,
  zlib_dep,
] + posix_extra_libs
if have_sm
  xmms_classic_deps += sm_dep
  if ice_dep.found()
    xmms_classic_deps += ice_dep
  endif
endif
if have_xf86vidmode
  xmms_classic_deps += xxf86vm_dep
endif
if have_gtk_mcp
  xmms_classic_deps += gtk_mcp_dep
endif

xmms_classic = executable(
  'xmms-classic',
  xmms_classic_sources,
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: xmms_classic_deps,
  link_with: [libxmms, bitmapfont, gtktheme],
  c_args: xmms_c_args,
  export_dynamic: true,
  install: true,
)
