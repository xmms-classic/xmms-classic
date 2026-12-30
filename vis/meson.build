# Visualization client host. Vis host plugins live in
# vis/plugins and port with the plugin task.
xmms_vis = executable(
  'xmms-vis',
  files(
    'main.c',
    'frame_poll.c',
    'vis_app.h',
    'vis_render.c',
    'vis_host.c',
    'vis_gl.c',
    'vis_window.c',
    'vis_window_icon.c',
    'vis_window_style.c',
    'vis_keep_awake.c',
    'vis_keep_awake_dbus.c',
    'vis_keep_awake_internal.h',
  ),
  include_directories: [
    include_directories('..', '../xmms', '../libxmms', '.'),
  ],
  dependencies: [gtk_dep, glib_dep, gmodule_dep, epoxy_dep, x11_dep, m_dep],
  link_with: [libxmms, gtktheme, xmms_trace],
  c_args: ['-DHAVE_CONFIG_H'] + xmms_defines,
  install_rpath: portable_install_rpath,
  install: true,
)

# Vis host plugin category entry point.
subdir('plugins')
