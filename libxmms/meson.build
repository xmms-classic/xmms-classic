# libxmms: installed client library and public headers.
# The library ABI version is independent of the project VERSION: 4:1:3
# maps to file version 1.3.1 and SONAME major 1 (libxmms.so.1).
libxmms_current = 4
libxmms_revision = 1
libxmms_age = 3
libxmms_soversion = (libxmms_current - libxmms_age).to_string()
libxmms_version = '@0@.@1@.@2@'.format(
  libxmms_current - libxmms_age,
  libxmms_age,
  libxmms_revision,
)

libxmms_sources = files(
  'configfile.c',
  'configupdate.c',
  'xmmsctrl.c',
  'xmmsctrl_commands.c',
  'xmmsctrl_eq.c',
  'xmmsctrl_internal.c',
  'visclient.c',
  'ctrlproto.c',
  'ctrlproto_v2.c',
  'ctrlproto_v2_client.c',
  'ctrlproto_v2_reader.c',
  'ctrlproto_v2_session.c',
  'ctrlproto_v2_subscribe.c',
  'ctrlproto_v2_subscription.c',
  'dirbrowser.c',
  'util.c',
  'formatter.c',
  'titlestring.c',
  'xentry.c',
  'xconvert.c',
  'charset.c',
  'work.c',
  'work_dialog.c',
)

libxmms = both_libraries(
  'xmms',
  libxmms_sources,
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: [gtk_dep, glib_dep, gmodule_dep, threads_dep, m_dep] + posix_extra_libs,
  c_args: ['-DHAVE_CONFIG_H'],
  version: libxmms_version,
  soversion: libxmms_soversion,
  install: true,
)

# Opt-in responsiveness tracing: linked into the player, the prefs
# client, and tests that compile trace-emitting sources. Not part of
# the installed libxmms ABI.
xmms_trace = static_library(
  'xmms-trace',
  'trace.c',
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: [glib_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: false,
  install: false,
)

# Opt-in input tracing: arrival watcher, input age, callback spans.
# Needs GTK and X11; linked into the player, wmxmms, and tests that
# compile trace-emitting input sources.
xmms_trace_input = static_library(
  'xmms-trace-input',
  'trace_input.c',
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: [glib_dep, gtk_dep, x11_dep],
  c_args: ['-DHAVE_CONFIG_H'],
  pic: false,
  install: false,
)

# Public SDK headers: the eight libxmms headers plus the two xmms headers
# installed under the same include/xmms directory.
libxmms_headers = files(
  'configfile.h',
  'xmmsctrl.h',
  'dirbrowser.h',
  'util.h',
  'formatter.h',
  'titlestring.h',
  'xentry.h',
  'visclient.h',
  '../xmms/plugin.h',
  '../xmms/fullscreen.h',
)

install_headers(libxmms_headers, subdir: 'xmms')
