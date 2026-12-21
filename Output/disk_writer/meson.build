# Disk writer output plugin (Output/disk_writer/Makefile.am).
disk_writer_plugin = shared_module(
  'disk_writer',
  files('disk_writer.c', 'disk_writer_naming.c'),
  include_directories: include_directories('../..', '../core'),
  dependencies: [gtk_dep, threads_dep],
  link_with: outputcore,
  c_args: output_c_args,
  link_args: output_plugin_link_args + (
    output_plugin_elf ? ['-Wl,-soname,libdisk_writer.so'] : []),
  install: true,
  install_dir: output_plugin_install_dir,
)
custom_target(
  'stage-libdisk_writer',
  input: disk_writer_plugin,
  output: 'stage-libdisk_writer.stamp',
  command: [
    'sh', '-c', stage_output_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Output'] / 'libdisk_writer.so', '@OUTPUT@',
  ],
  build_by_default: true,
)
