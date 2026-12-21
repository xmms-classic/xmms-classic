# Meson definition for XMMS Classic.
#
# Introduced by the build migration (docs/BUILD-MIGRATION.md, ADR 0011).
# Autotools stays authoritative until cutover: every component that lands
# here keeps its Automake definition up to date until then.
#
# The build is out of tree. Generated headers and artifacts live under
# build/<profile>/ and the source tree is never written. Profiles map to
# the standard build types for now:
#
#   meson setup build/debug
#   meson setup build/release --buildtype=release
#
# debugoptimized, sanitizer, coverage, and CI profiles arrive with their own
# migration phases. No compile targets exist yet; components are ported in
# phase 2 (xmms-classic-9bj.3.*).

project(
  'xmms-classic',
  'c',
  version: '0.1.8',
  license: 'GPL-2.0-or-later',
  meson_version: '>= 1.3.2',
  default_options: [
    'c_std=gnu17',
    'warning_level=1',
    'wrap_mode=nodownload',
  ],
)

cc = meson.get_compiler('c')

if host_machine.system() != 'linux'
  warning(
    'Linux x86-64 is the supported platform (ADR 0005); ' +
    host_machine.system() + ' is untested.'
  )
endif

# AC_GNU_SOURCE: expose GNU and POSIX extensions in system headers before
# any system include, matching the Autotools-generated config.h.
if host_machine.system() == 'linux' or host_machine.system() == 'gnu'
  add_project_arguments('-D_GNU_SOURCE', language: 'c')
endif

# Warning set from the legacy build (-Wall -Wpointer-arith). Tighter levels
# are introduced across the migration once CI runs them clean.
add_project_arguments('-Wpointer-arith', language: 'c')

# System dependency discovery, pkg-config first. Versions mirror the floors
# in configure.in and libxmms/configure.in.
gtk_dep = dependency('gtk4', version: '>= 4.10')
glib_dep = dependency('glib-2.0', version: '>= 2.66')
gmodule_dep = dependency('gmodule-2.0')
epoxy_dep = dependency('epoxy')
x11_dep = dependency('x11')
threads_dep = dependency('threads')

# The math library is part of libc on some systems; link it when present.
m_dep = cc.find_library('m', required: false)

# Generated headers stay in the build directory, isolated from the source
# tree, where the Autotools config.h remains authoritative until cutover.
# Feature probes extend this template in the next migration task.
conf_data = configuration_data()
conf_data.set_quoted('PACKAGE', 'xmms')
conf_data.set_quoted('PACKAGE_NAME', 'xmms')
conf_data.set_quoted('PACKAGE_TARNAME', 'xmms')
conf_data.set_quoted('PACKAGE_VERSION', meson.project_version())
conf_data.set_quoted('PACKAGE_STRING', 'xmms ' + meson.project_version())
conf_data.set_quoted('VERSION', meson.project_version())

config_h = configure_file(
  input: 'meson' / 'config.h.meson',
  output: 'config.h',
  configuration: conf_data,
)

summary(
  {
    'System': host_machine.system(),
    'CPU family': host_machine.cpu_family(),
    'C compiler': cc.get_id() + ' ' + cc.version(),
    'C standard': get_option('c_std'),
  },
  section: 'Platform',
)

summary(
  {
    'Build type': get_option('buildtype'),
    'Prefix': get_option('prefix'),
  },
  section: 'Build',
)

summary(
  {
    'GTK4': gtk_dep,
    'GLib': glib_dep,
    'GModule': gmodule_dep,
    'epoxy': epoxy_dep,
    'X11': x11_dep,
    'Threads': threads_dep,
    'libm': m_dep,
  },
  section: 'Required dependencies',
)
