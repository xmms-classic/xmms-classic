# Input plugins stage modules into dev_plugin_dirs['Input'] and install them
# under plugindir/Input (or plugindir/Plugins with -Done-plugin-dir=true).
input_plugin_subdir = get_option('one-plugin-dir') ? 'Plugins' : 'Input'
input_plugin_install_dir = plugindir / input_plugin_subdir
input_include_dirs = include_directories('..')
input_c_args = ['-DHAVE_CONFIG_H']

# Input plugins export only get_iplugin_info (-export-symbols-regex) and
# carry the unversioned SONAME matching the installed module filename.
input_plugin_elf = host_machine.system() == 'linux'
input_plugin_link_args = []
if input_plugin_elf
  input_plugin_link_args += [
    '-Wl,--version-script=' + meson.current_source_dir() / 'input_plugin.map',
  ]
endif

gtk_compile_only = gtk_dep.partial_dependency(
  compile_args: true,
  includes: true,
  link_args: false,
  links: false,
)

audio_tags_helper = static_library(
  'input-audio-tags', files('audio-tags.c'),
  dependencies: [glib_dep],
  c_args: input_c_args + xmms_defines,
  include_directories: input_include_dirs, pic: true, install: false,
)
audio_tags_dep = declare_dependency(
  link_with: audio_tags_helper,
  dependencies: [glib_dep, gmodule_dep],
)

stage_input_plugin = '''
install -D -m 0755 "$1" "$2"
: > "$3"
'''

replaygain_tags_lib = static_library(
  'input-replaygain-tags',
  files('replaygain-tags.c'),
  dependencies: [glib_dep, m_dep],
  c_args: input_c_args,
  include_directories: input_include_dirs,
  pic: true,
  install: false,
)
replaygain_tags_dep = declare_dependency(
  link_with: replaygain_tags_lib,
  dependencies: [glib_dep, m_dep],
)

if have_oggvorbis_comments
  vorbis_comments_edit = static_library(
    'vorbis-comments-edit',
    files('vorbis/vcedit.c', 'vorbis/comments.c'),
    dependencies: [glib_dep, ogg_dep, vorbis_dep, replaygain_tags_dep],
    c_args: input_c_args,
    include_directories: input_include_dirs,
    pic: true,
    install: false,
  )
  vorbis_comments_dep = declare_dependency(
    link_with: vorbis_comments_edit,
    dependencies: [glib_dep, ogg_dep, vorbis_dep, replaygain_tags_dep],
  )
endif

# FFmpeg 6.1 API floors. Keep these exact: 6.1 ships libavformat 60.16.100,
# libavcodec 60.31.102, libavutil 58.29.100 and libswresample 4.12.100.
ffmpeg_deps = []
have_ffmpeg = false
if not get_option('aac').disabled() or not get_option('ffaudio').disabled()
  have_ffmpeg = true
  foreach name, minimum : {'libavformat': '60.16.100', 'libavcodec': '60.31.102', 'libavutil': '58.29.100', 'libswresample': '4.12.100'}
    dep = dependency(name, version: '>=' + minimum, method: 'pkg-config',
                     required: get_option('aac').enabled() or get_option('ffaudio').enabled())
    have_ffmpeg = have_ffmpeg and dep.found()
    ffmpeg_deps += [dep]
  endforeach
endif
have_aac = have_ffmpeg and not get_option('aac').disabled()
if get_option('aac').enabled() and not have_ffmpeg
  error('aac requires FFmpeg 6.1 or newer')
endif
if get_option('ffaudio').enabled() and not have_ffmpeg
  error('ffaudio requires FFmpeg 6.1 or newer')
endif
have_ffaudio = have_ffmpeg and not get_option('ffaudio').disabled()
# Ninja leaves outputs behind when reconfiguration drops a target.
if not have_aac
  run_command('rm', '-f', dev_plugin_dirs['Input'] / 'libaac.so',
              meson.current_build_dir() / 'stage-libaac.stamp',
              meson.current_build_dir() / 'libaac.so',
              meson.current_build_dir() / 'libaac-policy.a', check: true)
endif
if not have_ffaudio
  run_command('rm', '-f', dev_plugin_dirs['Input'] / 'libffaudio.so',
              meson.current_build_dir() / 'stage-libffaudio.stamp',
              meson.current_build_dir() / 'libffaudio.so', check: true)
endif
if not have_ffmpeg
  run_command('rm', '-f', meson.current_build_dir() / 'libinput-ffmpeg.a', check: true)
endif
if have_ffmpeg
  ffmpeg_helper = static_library(
    'input-ffmpeg',
    files(
      'ffmpeg/probe.c',
      'ffmpeg/file_info.c',
      'ffmpeg/local.c',
      'ffmpeg/decoder.c',
      'ffmpeg/log.c',
      'ffmpeg/tags.c',
    ),
    dependencies: ffmpeg_deps + [gtk_compile_only],
    include_directories: input_include_dirs,
    pic: true,
    install: false,
  )
  ffmpeg_input_dep = declare_dependency(
    link_with: ffmpeg_helper,
    dependencies: ffmpeg_deps,
  )
  ffmpeg_gio_dep = dependency('gio-2.0')
  ffmpeg_network = static_library(
    'input-ffmpeg-network',
    files(
      'ffmpeg/net.c',
      'ffmpeg/dns.c',
      'ffmpeg/tls.c',
      'ffmpeg/http.c',
      'ffmpeg/http_body.c',
      'ffmpeg/http_icy.c',
      'ffmpeg/http_request.c',
      'ffmpeg/stream.c',
    ),
    dependencies: [ffmpeg_input_dep, glib_dep, ffmpeg_gio_dep, gtk_compile_only],
    include_directories: input_include_dirs,
    pic: true,
    install: false,
  )
  ffmpeg_network_dep = declare_dependency(
    link_with: ffmpeg_network,
    dependencies: [ffmpeg_input_dep, ffmpeg_gio_dep],
  )
  audio_tags_provider = shared_module(
    'xmms-audio-tags',
    files('ffmpeg/audio-tags.c'),
    include_directories: input_include_dirs,
    dependencies: [ffmpeg_input_dep, glib_dep, gtk_compile_only],
    c_args: input_c_args,
    link_args: input_plugin_elf ? [
      '-Wl,-soname,libxmms-audio-tags.so',
      '-Wl,--version-script=' + meson.current_source_dir() / 'audio_tags_provider.map',
    ] : [],
    install: true,
    install_dir: plugindir,
  )
  if have_aac
    aac_policy = static_library(
      'aac-policy', files('aac/policy.c'),
      dependencies: [ffmpeg_input_dep, gtk_compile_only],
      include_directories: input_include_dirs, pic: true, install: false,
    )
    aac_plugin = shared_module(
      'aac', files('aac/plugin.c', 'file-info.c'),
      include_directories: input_include_dirs,
      dependencies: [gtk_dep, ffmpeg_input_dep],
      link_with: [aac_policy, libxmms],
      c_args: input_c_args,
      link_args: input_plugin_link_args + (
        input_plugin_elf ? ['-Wl,-soname,libaac.so'] : []),
      install: true, install_dir: input_plugin_install_dir,
    )
    aac_stage = custom_target(
      'stage-libaac', input: aac_plugin, output: 'stage-libaac.stamp',
      command: ['sh', '-c', stage_input_plugin, 'stage',
                '@INPUT@', dev_plugin_dirs['Input'] / 'libaac.so', '@OUTPUT@'],
      build_by_default: true,
    )
  endif
  if have_ffaudio
    ffaudio_plugin = shared_module(
      'ffaudio',
      files(
        'ffaudio/plugin.c',
        'ffaudio/plugin-utils.c',
        'ffaudio/eq_db.c',
        'ffaudio/network.c',
        'ffaudio/metadata.c',
        'ffaudio/config.c',
        'ffaudio/configure.c',
        'ffaudio/policy.c',
        'ffaudio/policy-ape.c',
        'ffaudio/policy-asf.c',
        'ffaudio/equalizer.c',
        'ffaudio/replaygain.c',
        'file-info.c',
        '../xmms/eq_gain.c',
      ),
      include_directories: input_include_dirs,
      dependencies: [
        gtk_dep,
        ffmpeg_network_dep,
        m_dep,
        replaygain_tags_dep,
      ],
      link_with: libxmms,
      c_args: input_c_args,
      link_args: input_plugin_link_args + (
        input_plugin_elf ? ['-Wl,-soname,libffaudio.so'] : []),
      install: true, install_dir: input_plugin_install_dir,
    )
    ffaudio_stage = custom_target(
      'stage-libffaudio', input: ffaudio_plugin, output: 'stage-libffaudio.stamp',
      command: ['sh', '-c', stage_input_plugin, 'stage',
                '@INPUT@', dev_plugin_dirs['Input'] / 'libffaudio.so', '@OUTPUT@'],
      build_by_default: true,
    )
  endif
endif

# WAV input plugin.
wav_plugin = shared_module(
  'wav',
  files('wav/wav.c'),
  include_directories: input_include_dirs,
  dependencies: [gtk_compile_only],
  c_args: input_c_args,
  link_args: input_plugin_link_args + (
    input_plugin_elf ? ['-Wl,-soname,libwav.so'] : []),
  install: true,
  install_dir: input_plugin_install_dir,
)
wav_stage = custom_target(
  'stage-libwav',
  input: wav_plugin,
  output: 'stage-libwav.stamp',
  command: [
    'sh', '-c', stage_input_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Input'] / 'libwav.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# Tone generator input plugin.
tonegen_plugin = shared_module(
  'tonegen',
  files('tonegen/tonegen.c'),
  include_directories: input_include_dirs,
  dependencies: [gtk_compile_only],
  c_args: input_c_args,
  link_args: input_plugin_link_args + (
    input_plugin_elf ? ['-Wl,-soname,libtonegen.so'] : []),
  install: true,
  install_dir: input_plugin_install_dir,
)
custom_target(
  'stage-libtonegen',
  input: tonegen_plugin,
  output: 'stage-libtonegen.stamp',
  command: [
    'sh', '-c', stage_input_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Input'] / 'libtonegen.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# MPEG layer 1/2/3 input plugin.
mpg123_deps = [gtk_dep, threads_dep, m_dep]
if have_zlib
  mpg123_deps += zlib_dep
endif
mpg123_plugin = shared_module(
  'mpg123',
  files(
    'mpg123/mpg123.c',
    'mpg123/config.c',
    'mpg123/common.c',
    'mpg123/stream-position.c',
    'mpg123/tabinit.c',
    'mpg123/configure.c',
    'mpg123/fileinfo.c',
    'mpg123/fileinfo_probe.c',
    'id3-edit.c',
    'id3v2-write.c',
    'mpg123/decode_2to1.c',
    'mpg123/decode_4to1.c',
    'mpg123/layer1.c',
    'mpg123/layer2.c',
    'mpg123/layer3.c',
    'mpg123/equalizer.c',
    'mpg123/eq_db.c',
    '../xmms/eq_gain.c',
    'mpg123/http.c',
    'mpg123/dxhead.c',
    'mpg123/id3.c',
    'mpg123/id3_frame.c',
    'mpg123/id3_frame_content.c',
    'mpg123/id3_frame_text.c',
    'mpg123/id3_frame_url.c',
    'mpg123/id3_tag.c',
    'mpg123/unicode.c',
    'mpg123/decode.c',
    'mpg123/dct64.c',
  ),
  include_directories: input_include_dirs,
  dependencies: mpg123_deps,
  link_with: libxmms,
  c_args: input_c_args,
  link_args: input_plugin_link_args + (
    input_plugin_elf ? ['-Wl,-soname,libmpg123.so'] : []),
  install: true,
  install_dir: input_plugin_install_dir,
)
custom_target(
  'stage-libmpg123',
  input: mpg123_plugin,
  output: 'stage-libmpg123.stamp',
  command: [
    'sh', '-c', stage_input_plugin, 'stage',
    '@INPUT@', dev_plugin_dirs['Input'] / 'libmpg123.so', '@OUTPUT@',
  ],
  build_by_default: true,
)

# CD audio input plugin; HAVE_CDROM guards it.
if have_headers.get('linux/cdrom.h', false)
  cdaudio_plugin = shared_module(
    'cdaudio',
    files(
      'cdaudio/cdaudio.c',
      'cdaudio/cddb.c',
      'cdaudio/cdinfo.c',
      'cdaudio/config.c',
      'cdaudio/configure.c',
      'cdaudio/drive_probe.c',
      'cdaudio/http.c',
    ),
    include_directories: input_include_dirs,
    dependencies: [gtk_dep],
    link_with: libxmms,
    c_args: input_c_args,
    link_args: input_plugin_link_args + (
      input_plugin_elf ? ['-Wl,-soname,libcdaudio.so'] : []),
    install: true,
    install_dir: input_plugin_install_dir,
  )
  custom_target(
    'stage-libcdaudio',
    input: cdaudio_plugin,
    output: 'stage-libcdaudio.stamp',
    command: [
      'sh', '-c', stage_input_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['Input'] / 'libcdaudio.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif

# Ogg Vorbis input plugin.
if have_oggvorbis
  vorbis_plugin = shared_module(
    'vorbis',
    files(
      'vorbis/vorbis.c',
      'vorbis/config.c',
      'vorbis/configure.c',
      'vorbis/http.c',
      'vorbis/fileinfo.c',
      'vorbis/fileinfo_probe.c',
    ),
    include_directories: input_include_dirs,
    dependencies: [
      gtk_dep,
      threads_dep,
      ogg_dep,
      vorbis_dep,
      vorbisfile_dep,
      vorbis_comments_dep,
    ],
    link_with: libxmms,
    c_args: input_c_args,
    link_args: input_plugin_link_args + (
      input_plugin_elf ? ['-Wl,-soname,libvorbis.so'] : []),
    install: true,
    install_dir: input_plugin_install_dir,
  )
  custom_target(
    'stage-libvorbis',
    input: vorbis_plugin,
    output: 'stage-libvorbis.stamp',
    command: [
      'sh', '-c', stage_input_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['Input'] / 'libvorbis.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif

# MikMod input plugin.
if have_mikmod
  mikmod_c_args = input_c_args
  if cc.get_id() == 'gcc'
    mikmod_c_args += ['-Wno-error=incompatible-pointer-types']
  endif
  mikmod_plugin = shared_module(
    'mikmod',
    files('mikmod/config.c', 'mikmod/drv_xmms.c', 'mikmod/plugin.c'),
    include_directories: input_include_dirs,
    dependencies: [gtk_dep, threads_dep, mikmod_dep],
    c_args: mikmod_c_args,
    link_args: input_plugin_link_args + (
      input_plugin_elf ? ['-Wl,-soname,libmikmod.so'] : []),
    install: true,
    install_dir: input_plugin_install_dir,
  )
  custom_target(
    'stage-libmikmod',
    input: mikmod_plugin,
    output: 'stage-libmikmod.stamp',
    command: [
      'sh', '-c', stage_input_plugin, 'stage',
      '@INPUT@', dev_plugin_dirs['Input'] / 'libmikmod.so', '@OUTPUT@',
    ],
    build_by_default: true,
  )
endif
