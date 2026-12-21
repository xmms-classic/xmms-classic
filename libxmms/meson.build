# libxmms: installed client library and public headers.
# ABI version comes from libxmms/configure.in (LIBXMMS_*_VERSION, Libtool
# -version-info 4:1:3), not from the project VERSION. Libtool maps current,
# revision, age to file version (current-age).age.revision = 1.3.1 and SONAME
# major current-age = 1 (libxmms.so.1).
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
  'xmmsctrl.c',
  'xmmsctrl_commands.c',
  'xmmsctrl_eq.c',
  'xmmsctrl_internal.c',
  'visclient.c',
  'ctrlproto.c',
  'dirbrowser.c',
  'util.c',
  'formatter.c',
  'titlestring.c',
  'xentry.c',
  'xconvert.c',
  'charset.c',
)

libxmms = shared_library(
  'xmms',
  libxmms_sources,
  include_directories: [include_directories('..'), include_directories('.')],
  dependencies: [gtk_dep, glib_dep, gmodule_dep, m_dep] + posix_extra_libs,
  c_args: ['-DHAVE_CONFIG_H'],
  version: libxmms_version,
  soversion: libxmms_soversion,
  install: true,
)

# Public SDK headers: the eight libxmms headers declared in Makefile.am plus
# the two xmms headers installed under the same include/xmms directory.
# xentry.h is listed in Makefile.am even though the stale shipped Makefile.in
# omitted it; staging it keeps the declared public set complete.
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
