# General plugin targets stage modules into dev_plugin_dirs['General'] and
# install them under plugindir/General (or plugindir/Plugins with
# -Done-plugin-dir=true).
general_plugin_subdir = get_option('one-plugin-dir') ? 'Plugins' : 'General'
general_plugin_install_dir = plugindir / general_plugin_subdir
general_include_dirs = include_directories('..')
general_c_args = ['-DHAVE_CONFIG_H']

# General plugins export get_gplugin_info (CoverViewerXP also exports its
# layout placement helpers) and carry the unversioned SONAME matching the
# installed module filename.
general_plugin_elf = host_machine.system() == 'linux'
general_plugin_link_args = []
if general_plugin_elf
  general_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'general_plugin.map',
  ]
endif

stage_general_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

# IRman General plugin.
if not get_option('ir').disabled()
  ir_plugin = shared_module(
    'ir',
    files(
      'ir/ir.c',
      'ir/ir.h',
      'ir/ir_config.c',
      'ir/irman.h',
      'ir/configure.c',
      'ir/about.c',
      'ir/irio.c',
      'ir/irfunc.c',
      'general_config.c',
      'general_config.h',
    ),
    include_directories: general_include_dirs,
    dependencies: [gtk_dep, threads_dep],
    c_args: general_c_args,
    link_args: general_plugin_link_args + (
      general_plugin_elf ? ['-Wl,-soname,libir.so'] : []),
    install: true,
    install_dir: general_plugin_install_dir,
  )
  custom_target(
    'stage-libir',
    input: ir_plugin,
    output: 'stage-libir.stamp',
    command: [
      'sh', '-c', stage_general_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['General'] / 'libir.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif

# Joystick General plugin; HAVE_LINUX_JOYSTICK
# guards it.
joystick_opt = get_option('joystick')
have_linux_joystick = have_headers.get('linux/joystick.h', false)
if joystick_opt.enabled() and not have_linux_joystick
  error('Joystick General plugin requested (-Djoystick=enabled) but linux/joystick.h was not found')
endif
if not joystick_opt.disabled() and have_linux_joystick
  joy_plugin = shared_module(
    'joy',
    files(
      'joystick/joy.c',
      'joystick/joy.h',
      'joystick/joy_config.c',
      'joystick/joy_config.h',
      'joystick/configure.c',
      'joystick/about.c',
      'general_config.c',
      'general_config.h',
    ),
    include_directories: general_include_dirs,
    dependencies: [gtk_dep, threads_dep],
    c_args: general_c_args,
    link_args: general_plugin_link_args + (
      general_plugin_elf ? ['-Wl,-soname,libjoy.so'] : []),
    install: true,
    install_dir: general_plugin_install_dir,
  )
  custom_target(
    'stage-libjoy',
    input: joy_plugin,
    output: 'stage-libjoy.stamp',
    command: [
      'sh', '-c', stage_general_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['General'] / 'libjoy.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif

# Song Change General plugin.
if not get_option('song_change').disabled()
  song_change_plugin = shared_module(
    'song_change',
    files(
      'song_change/song_change.c',
      'song_change/song_change_config.c',
      'song_change/song_change_config.h',
      'song_change/song_change_core.c',
      'song_change/song_change_core.h',
      'general_config.c',
      'general_config.h',
    ),
    include_directories: general_include_dirs,
    dependencies: [gtk_dep, threads_dep],
    c_args: general_c_args,
    link_args: general_plugin_link_args + (
      general_plugin_elf ? ['-Wl,-soname,libsong_change.so'] : []),
    install: true,
    install_dir: general_plugin_install_dir,
  )
  custom_target(
    'stage-libsong_change',
    input: song_change_plugin,
    output: 'stage-libsong_change.stamp',
    command: [
      'sh', '-c', stage_general_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['General'] / 'libsong_change.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif

# CoverViewerXP General plugin and runtime assets
#.
if not get_option('coverviewerxp').disabled()
  coverviewerxp_include_dirs = include_directories(
    'coverviewerxp',
    '..',
    '../libxmms',
    '../xmms',
  )
  coverviewerxp_plugin = shared_module(
    'coverviewerxp',
    files(
      'coverviewerxp/cvr_plugin.c',
      'coverviewerxp/cvr_ui.h',
      'coverviewerxp/cvr_config.c',
      'coverviewerxp/cvr_config.h',
      'coverviewerxp/cvr_paths.c',
      'coverviewerxp/cvr_paths.h',
      'coverviewerxp/cvr_lrc.c',
      'coverviewerxp/cvr_lrc.h',
      'coverviewerxp/cvr_metadata.c',
      'coverviewerxp/cvr_metadata.h',
      'coverviewerxp/cvr_id3.c',
      'coverviewerxp/cvr_ogg.c',
      'coverviewerxp/cvr_covers.c',
      'coverviewerxp/cvr_covers.h',
      'coverviewerxp/cvr_cache.c',
      'coverviewerxp/cvr_cache.h',
      'coverviewerxp/cvr_thumb_cache.c',
      'coverviewerxp/cvr_cover_ops.c',
      'coverviewerxp/cvr_load.c',
      'coverviewerxp/cvr_draw.c',
      'coverviewerxp/cvr_dirty.c',
      'coverviewerxp/cvr_dirty.h',
      'coverviewerxp/cvr_notify.c',
      'coverviewerxp/cvr_notify.h',
      'coverviewerxp/cvr_scale.c',
      'coverviewerxp/cvr_scale.h',
      'coverviewerxp/cvr_resize.c',
      'coverviewerxp/cvr_resize.h',
      'coverviewerxp/cvr_frame.c',
      'coverviewerxp/cvr_frame.h',
      'coverviewerxp/cvr_title.c',
      'coverviewerxp/cvr_title.h',
      'coverviewerxp/cvr_thumb.c',
      'coverviewerxp/cvr_thumb.h',
      'coverviewerxp/cvr_draw.h',
      'coverviewerxp/cvr_controls.c',
      'coverviewerxp/cvr_controls.h',
      'coverviewerxp/cvr_state.c',
      'coverviewerxp/cvr_positions.c',
      'coverviewerxp/cvr_window.c',
      'coverviewerxp/cvr_menu.c',
      'coverviewerxp/cvr_menu_model.c',
      'coverviewerxp/cvr_dialogs.c',
      'coverviewerxp/cvr_manager.c',
      'coverviewerxp/cvr_editor.c',
      'general_config.c',
      'general_config.h',
      '../xmms/window_geometry.c',
      '../xmms/window_geometry_hint.c',
    ),
    include_directories: coverviewerxp_include_dirs,
    dependencies: [gtk_dep, threads_dep, audio_tags_dep],
    c_args: general_c_args + xmms_defines,
    link_args: general_plugin_link_args + (
      general_plugin_elf ? ['-Wl,-soname,libcoverviewerxp.so'] : []),
    install: true,
    install_dir: general_plugin_install_dir,
  )
  coverviewerxp_stage = custom_target(
    'stage-libcoverviewerxp',
    input: coverviewerxp_plugin,
    output: 'stage-libcoverviewerxp.stamp',
    command: [
      'sh', '-c', stage_general_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['General'] / 'libcoverviewerxp.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )

  install_data(
    files(
      'coverviewerxp/assets/empty_cover.jpg',
      'coverviewerxp/assets/lyrics_yes.png',
      'coverviewerxp/assets/lyrics_no.png',
    ),
    install_dir: get_option('datadir') / 'xmms' / 'coverviewerxp',
  )
endif
