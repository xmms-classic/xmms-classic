# Vis host plugin targets stage modules into dev_plugin_dirs['VisClient']
# and install them flat under plugindir/VisClient.
vis_client_install_dir = plugindir / 'VisClient'
vis_client_c_args = ['-DHAVE_CONFIG_H'] + xmms_defines

# Vis host plugins export only xmms_vis_client_info and carry an unversioned
# SONAME matching the installed module filename (ADR 0009).
vis_client_plugin_elf = host_machine.system() == 'linux'
vis_client_plugin_link_args = []
if vis_client_plugin_elf
  vis_client_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'vis_client_plugin.map',
  ]
endif

stage_vis_client_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

vis_client_common_deps = [glib_dep, gl_dep, egl_dep, epoxy_dep, m_dep]
if have_wayland_client
  vis_client_common_deps += wayland_dep
endif

# Both vis host plugins compile the shared GL and offscreen EGL helpers into
# their own module (ADR 0009).
vis_plugin_sources = files(
  '../../libxmms/trace.c',
  '../vis_plugin_gl.c',
  '../vis_plugin_gl.h',
  '../vis_plugin_egl.c',
  '../vis_plugin_egl.h',
)

if have_opengl_egl
  # OpenGL Spectrum vis host plugin
  #.
  opengl_spectrum_vis = shared_module(
    'opengl_spectrum_vis',
    files(
      'opengl_spectrum/opengl_spectrum.c',
      'opengl_spectrum/bars.c',
      'opengl_spectrum/bars.h',
      'opengl_spectrum/direct_gl.c',
      'opengl_spectrum/direct_gl.h',
    ) + vis_plugin_sources,
    include_directories: include_directories(
      '../..',
      '../../libxmms',
      '../../xmms',
      '..',
      'opengl_spectrum',
    ),
    dependencies: vis_client_common_deps,
    c_args: vis_client_c_args,
    link_args: vis_client_plugin_link_args + (
      vis_client_plugin_elf ? ['-Wl,-soname,libopengl_spectrum_vis.so'] : []),
    install: true,
    install_dir: vis_client_install_dir,
  )
  opengl_spectrum_vis_stage = custom_target(
    'stage-libopengl_spectrum_vis',
    input: opengl_spectrum_vis,
    output: 'stage-libopengl_spectrum_vis.stamp',
    command: [
      'sh', '-c', stage_vis_client_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['VisClient'] / 'libopengl_spectrum_vis.so',
      '@OUTPUT@',
    ],
    build_by_default: true,
  )

  # Santa DJ Visualization vis host plugin
  #.
  christmas_santa_dj_vis = shared_module(
    'christmas_santa_dj_vis',
    files(
      'christmas_santa_dj/christmas_santa_dj.c',
      'christmas_santa_dj/dialogs.c',
      'christmas_santa_dj/dialogs.h',
      'christmas_santa_dj/gltf_loader.c',
      'christmas_santa_dj/gltf_loader.h',
      'christmas_santa_dj/direct_gl.c',
      'christmas_santa_dj/direct_gl.h',
      'christmas_santa_dj/direct_gl_sky.c',
      'christmas_santa_dj/direct_gl_sky.h',
      'christmas_santa_dj/render_quality.c',
      'christmas_santa_dj/render_quality.h',
      'christmas_santa_dj/shaders.c',
      'christmas_santa_dj/shaders.h',
      'christmas_santa_dj/gl_helpers.c',
      'christmas_santa_dj/gl_helpers.h',
      'christmas_santa_dj/audio_analysis.c',
      'christmas_santa_dj/audio_analysis.h',
      'christmas_santa_dj/scene_effects.c',
      'christmas_santa_dj/scene_effects.h',
      'christmas_santa_dj/placeholder.c',
      'christmas_santa_dj/placeholder.h',
      'christmas_santa_dj/placeholder_gl.c',
      'christmas_santa_dj/placeholder_gl.h',
    ) + vis_plugin_sources,
    include_directories: include_directories(
      '../..',
      '../../libxmms',
      '../../xmms',
      '..',
      'christmas_santa_dj',
      'christmas_santa_dj/third_party/cglm/include',
      'christmas_santa_dj/third_party/cgltf',
    ),
    dependencies: vis_client_common_deps + [gtk_dep],
    c_args: vis_client_c_args,
    link_args: vis_client_plugin_link_args + (
      vis_client_plugin_elf ? ['-Wl,-soname,libchristmas_santa_dj_vis.so'] : []),
    install: true,
    install_dir: vis_client_install_dir,
  )
  christmas_santa_dj_vis_stage = custom_target(
    'stage-libchristmas_santa_dj_vis',
    input: christmas_santa_dj_vis,
    output: 'stage-libchristmas_santa_dj_vis.stamp',
    command: [
      'sh', '-c', stage_vis_client_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['VisClient'] / 'libchristmas_santa_dj_vis.so',
      '@OUTPUT@',
    ],
    build_by_default: true,
  )

  # Exported runtime assets only; Blender sources and third-party headers are
  # not installed (ADR 0009).
  install_data(
    files(
      'christmas_santa_dj/assets/christmas_santa_dj.glb',
      'christmas_santa_dj/assets/christmas_santa_dj_icon.png',
    ),
    install_dir: get_option('datadir') / 'xmms' / 'christmas_santa_dj',
  )
endif
