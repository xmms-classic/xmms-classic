# Generated localization header in the <xmms/i18n.h> build-tree layout used
# by libxmms's "../xmms/i18n.h" includes.
conf_nls = configuration_data()
if enable_nls
  conf_nls.set('ENABLE_NLS', 1)
endif
i18n_h = configure_file(
  input: '../meson/i18n.h.meson',
  output: 'i18n.h',
  configuration: conf_nls,
)

# Private static libraries linked directly into the player; prefs and vis
# reuse them. They compile without PIC, preserving the executable's copy
# relocations and exported host symbol list.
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

# Shared compile-time path definitions from the root meson.build, plus the
# build-tree helper paths.
xmms_prefs_build_path = meson.project_build_root() / 'prefs' / 'xmms-prefs'
xmms_vis_build_path = meson.project_build_root() / 'vis' / 'xmms-vis'

xmms_c_args = ['-DHAVE_CONFIG_H'] + xmms_defines + [
  '-DXMMS_PREFS_BUILD_PATH="' + xmms_prefs_build_path + '"',
  '-DXMMS_VIS_BUILD_PATH="' + xmms_vis_build_path + '"',
]

xmms_classic_sources = files(
  'bmp.c',
  'skin.c',
  'util_config.c',
  'instance_identity.c',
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
  'input_eq_db.c',
  'effect.c',
  'general.c',
  'visualization.c',
  'vis_frame.c',
  'vis_format.c',
  'vis_frame_request.c',
  'vis_stream_hub.c',
  'fullscreen.c',
  'pluginenum.c',
  'outputplugin.c',
  'playlist.c',
  'playlist_notify.c',
  'playlist_transition.c',
  'playback_notify.c',
  'playlist_playback.c',
  'playlist_persist.c',
  'playlist_load.c',
  'playlist_import.c',
  'playlist_dir.c',
  'playlist_sort.c',
  'playlist_info.c',
  'playlist_api.c',
  'controlsocket.c',
  'controlsocket_actions.c',
  'control_dispatch.c',
  'control_dispatch_commands.c',
  'control_server.c',
  'control_server_plugins.c',
  'control_registry.c',
  'control_reactor.c',
  'control_reactor_v2.c',
  'control_subscriptions.c',
  'control_outbox.c',
  'control_reply.c',
  'control_backend.c',
  'control_plugins.c',
  'vis_host_plugins.c',
  'vis_host_lifecycle.c',
  'vis_host_spawn.c',
  'vis_host_control.c',
  'dock.c',
  'dock_shape.c',
  'dock_snap.c',
  'resize_snap.c',
  'skinnedwin.c',
  'skinnedwin_paint.c',
  'skinnedwin_position.c',
  'skinnedwin_chrome.c',
  'skinnedwin_layout.c',
  'skinnedwin_align.c',
  'widget.c',
  'widget_coords.c',
  'sbutton.c',
  'pbutton.c',
  'tbutton.c',
  'textbox.c',
  'textbox_scroll.c',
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
  'eq_display.c',
  'eq_gain.c',
  'eq_graph.c',
  'eq_slider.c',
  'eq_state.c',
  'main.c',
  'mainwin_menu.c',
  'mainwin_menu_build.c',
  'mainwin_menu_table.c',
  'mainwin_config.c',
  'config_save.c',
  'config_merge.c',
  'config_merge_apply.c',
  'config_merge_state.c',
  'config_order.c',
  'config_journal.c',
  'config_eq.c',
  'config_eq_curve.c',
  'settings_sync.c',
  'config_save_ui.c',
  'eq_store_format.c',
  'config_persist.c',
  'config_persist_file.c',
  'cvr_default.c',
  'cvr_layout_common.c',
  'cvr_first_run_layout.c',
  'cvr_upgrade_layout.c',
  'window_geometry.c',
  'window_geometry_hint.c',
  'window_geometry_place.c',
  'window_layout.c',
  'window_layout_fit.c',
  'window_positions.c',
  'window_positions_config.c',
  'window_recovery.c',
  'window_recovery_search.c',
  'window_recovery_command.c',
  'window_recovery_monitor.c',
  'window_startup.c',
  'window_placement.c',
  'window_startup_layout.c',
  'mainwin_window.c',
  'mainwin_events.c',
  'mainwin_dialogs.c',
  'mainwin_list.c',
  'mainwin_playlist_dialog.c',
  'mainwin_jtf.c',
  'mainwin_queue.c',
  'jtf_search.c',
  'jtf_prepare.c',
  'jtf_result_model.c',
  'jtf_view.c',
  'mainwin_controls.c',
  'mainwin_menu_cb.c',
  'mainwin_icons.c',
  'mainwin_create.c',
  'mainwin_view.c',
  'mainwin_volume.c',
  'mainwin_idle.c',
  'mainwin_refresh.c',
  'cmdline.c',
  'cmdline_actions.c',
  'local_actions.c',
  'gtk_mcp.c',
  'skinwin.c',
  'prefs_config.c',
  'prefs_effects.c',
  'prefs_launch.c',
  'playlistwin.c',
  'playlistwin_content.c',
  'playlistwin_input.c',
  'playlistwin_resize.c',
  'playlistwin_dialogs.c',
  'playlistwin_menu.c',
  'playlistwin_delete.c',
  'eq_presets.c',
  'eq_presets_store.c',
  'eq_presets_store_io.c',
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

# Legacy plugins built with the old optimized flags can reference glibc
# vector math symbols that the debug profile does not otherwise use.
mvec_link_args = []
if cc.find_library('mvec', required: false).found()
  mvec_link_args += [
    '-Wl,--push-state,--no-as-needed',
    '-lmvec',
    '-Wl,--pop-state',
  ]
endif

xmms_classic = executable(
  'xmms-classic',
  xmms_classic_sources,
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: xmms_classic_deps,
  link_with: [libxmms, bitmapfont, gtktheme, xmms_trace, xmms_trace_input],
  c_args: xmms_c_args,
  export_dynamic: true,
  install_rpath: portable_install_rpath,
  link_args: mvec_link_args,
  install: true,
)
