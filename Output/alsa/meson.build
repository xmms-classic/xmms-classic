# ALSA output plugin; HAVE_ALSA guards it.
alsa_plugin = shared_module(
  'ALSA',
  files(
    'alsa.c',
    'about.c',
    'audio.c',
    'mixer.c',
    'pcm.c',
    'devices.c',
    'configure.c',
    'init.c',
    'notify.c',
  ),
  include_directories: include_directories('../..', '../core', '../../xmms'),
  dependencies: [gtk_dep, threads_dep, alsa_dep, m_dep],
  link_with: [outputcore, libxmms],
  c_args: output_c_args,
  link_args: output_plugin_link_args + (
    output_plugin_elf ? ['-Wl,-soname,libALSA.so'] : []),
  install: true,
  install_dir: output_plugin_install_dir,
)
alsa_stage = custom_target(
  'stage-libALSA',
  input: alsa_plugin,
  output: 'stage-libALSA.stamp',
  command: [
    'sh', '-c', stage_output_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Output'] / 'libALSA.so', '@OUTPUT@',
  ],
  build_by_default: true,
)
