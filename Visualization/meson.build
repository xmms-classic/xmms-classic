# Visualization plugin targets stage modules into
# dev_plugin_dirs['Visualization'] and install them under
# plugindir/Visualization (or plugindir/Plugins with
# -Done-plugin-dir=true).
visualization_plugin_subdir = get_option('one-plugin-dir') ? 'Plugins' : 'Visualization'
visualization_plugin_install_dir = plugindir / visualization_plugin_subdir
visualization_include_dirs = include_directories('..')
visualization_c_args = ['-DHAVE_CONFIG_H']

# Visualization plugins export only get_vplugin_info
# (-export-symbols-regex) and carry the unversioned SONAME matching the
# installed module filename.
visualization_plugin_elf = host_machine.system() == 'linux'
visualization_plugin_link_args = []
if visualization_plugin_elf
  visualization_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'visualization_plugin.map',
  ]
endif

stage_visualization_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

# Blur Scope visualization plugin (Visualization/blur_scope/Makefile.am).
blur_scope_plugin = shared_module(
  'bscope',
  files('blur_scope/blur_scope.c', 'blur_scope/blur_scope.h', 'blur_scope/config.c'),
  include_directories: visualization_include_dirs,
  dependencies: [gtk_dep, threads_dep],
  c_args: visualization_c_args,
  link_args: visualization_plugin_link_args + (
    visualization_plugin_elf ? ['-Wl,-soname,libbscope.so'] : []),
  install: true,
  install_dir: visualization_plugin_install_dir,
)
blur_scope_stage = custom_target(
  'stage-libbscope',
  input: blur_scope_plugin,
  output: 'stage-libbscope.stamp',
  command: [
    'sh', '-c', stage_visualization_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Visualization'] / 'libbscope.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# Simple spectrum analyzer visualization plugin
# (Visualization/sanalyzer/Makefile.am).
sanalyzer_plugin = shared_module(
  'sanalyzer',
  files('sanalyzer/spectrum.c'),
  include_directories: visualization_include_dirs,
  dependencies: [gtk_dep],
  c_args: visualization_c_args,
  link_args: visualization_plugin_link_args + (
    visualization_plugin_elf ? ['-Wl,-soname,libsanalyzer.so'] : []),
  install: true,
  install_dir: visualization_plugin_install_dir,
)
custom_target(
  'stage-libsanalyzer',
  input: sanalyzer_plugin,
  output: 'stage-libsanalyzer.stamp',
  command: [
    'sh', '-c', stage_visualization_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Visualization'] / 'libsanalyzer.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# OpenGL spectrum analyzer visualization plugin
# (Visualization/opengl_spectrum/Makefile.am); HAVE_OPENGL guards it.
if have_opengl
  opengl_spectrum_plugin = shared_module(
    'ogl_spectrum',
    files(
      'opengl_spectrum/opengl_spectrum.c',
      'opengl_spectrum/opengl_spectrum.h',
      'opengl_spectrum/configure.c',
      'opengl_spectrum/window.c',
      'opengl_spectrum/runtime.h',
    ),
    include_directories: visualization_include_dirs,
    dependencies: [gtk_dep, gl_dep],
    c_args: visualization_c_args + xmms_defines,
    link_args: visualization_plugin_link_args + (
      visualization_plugin_elf ? ['-Wl,-soname,libogl_spectrum.so'] : []),
    install: true,
    install_dir: visualization_plugin_install_dir,
  )
  opengl_spectrum_stage = custom_target(
    'stage-libogl_spectrum',
    input: opengl_spectrum_plugin,
    output: 'stage-libogl_spectrum.stamp',
    command: [
      'sh', '-c', stage_visualization_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['Visualization'] / 'libogl_spectrum.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif
