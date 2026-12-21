# Effect plugin targets stage modules into dev_plugin_dirs['Effect'] and
# install them under plugindir/Effect (or plugindir/Plugins with
# -Done-plugin-dir=true).
effect_plugin_subdir = get_option('one-plugin-dir') ? 'Plugins' : 'Effect'
effect_plugin_install_dir = plugindir / effect_plugin_subdir
effect_include_dirs = include_directories('..')
effect_c_args = ['-DHAVE_CONFIG_H']

# Effect plugins export only get_eplugin_info (-export-symbols-regex) and
# carry the unversioned SONAME matching the installed module filename.
effect_plugin_elf = host_machine.system() == 'linux'
effect_plugin_link_args = []
if effect_plugin_elf
  effect_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'effect_plugin.map',
  ]
endif

stage_effect_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

# Echo effect plugin (Effect/echo_plugin/Makefile.am).
echo_plugin = shared_module(
  'echo',
  files('echo_plugin/echo.c', 'echo_plugin/gui.c'),
  include_directories: effect_include_dirs,
  dependencies: [gtk_dep],
  c_args: effect_c_args,
  link_args: effect_plugin_link_args + (
    effect_plugin_elf ? ['-Wl,-soname,libecho.so'] : []),
  install: true,
  install_dir: effect_plugin_install_dir,
)
custom_target(
  'stage-libecho',
  input: echo_plugin,
  output: 'stage-libecho.stamp',
  command: [
    'sh', '-c', stage_effect_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Effect'] / 'libecho.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# Extra stereo effect plugin (Effect/stereo_plugin/Makefile.am).
stereo_plugin = shared_module(
  'stereo',
  files('stereo_plugin/stereo.c'),
  include_directories: effect_include_dirs,
  dependencies: [gtk_dep],
  c_args: effect_c_args,
  link_args: effect_plugin_link_args + (
    effect_plugin_elf ? ['-Wl,-soname,libstereo.so'] : []),
  install: true,
  install_dir: effect_plugin_install_dir,
)
custom_target(
  'stage-libstereo',
  input: stereo_plugin,
  output: 'stage-libstereo.stamp',
  command: [
    'sh', '-c', stage_effect_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Effect'] / 'libstereo.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# Voice removal effect plugin (Effect/voice/Makefile.am).
voice_plugin = shared_module(
  'voice',
  files('voice/voice.c', 'voice/about.c'),
  include_directories: effect_include_dirs,
  dependencies: [gtk_dep],
  c_args: effect_c_args,
  link_args: effect_plugin_link_args + (
    effect_plugin_elf ? ['-Wl,-soname,libvoice.so'] : []),
  install: true,
  install_dir: effect_plugin_install_dir,
)
custom_target(
  'stage-libvoice',
  input: voice_plugin,
  output: 'stage-libvoice.stamp',
  command: [
    'sh', '-c', stage_effect_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Effect'] / 'libvoice.so', '@OUTPUT@',
  ],
  build_by_default: true,
)
