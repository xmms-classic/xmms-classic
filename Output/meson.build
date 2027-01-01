# Output plugins stage modules into dev_plugin_dirs['Output'] and install them
# under plugindir/Output (or plugindir/Plugins with -Done-plugin-dir=true).
output_plugin_subdir = get_option('one-plugin-dir') ? 'Plugins' : 'Output'
output_plugin_install_dir = plugindir / output_plugin_subdir
output_c_args = ['-DHAVE_CONFIG_H']

# Output plugins export get_oplugin_info and the optional notification
# extension get_oplugin_notify_v1, with the unversioned SONAME matching the
# installed module filename.
output_plugin_elf = host_machine.system() == 'linux'
output_plugin_link_args = []
if output_plugin_elf
  output_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'output_plugin.map',
  ]
endif

stage_output_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

subdir('core')
subdir('disk_writer')
if have_alsa
  subdir('alsa')
endif
