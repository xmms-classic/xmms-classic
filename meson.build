# Meson definition for XMMS Classic (build migration: docs/BUILD-MIGRATION.md,
# ADR 0011). Autotools stays authoritative until cutover; every component that
# lands here keeps its Automake definition. Out-of-tree: generated headers and
# artifacts live under build/<profile>/, never in the source tree.
#   meson setup build/debug
#   meson setup build/release --buildtype=release
# No compile targets yet; components port in phase 2 (xmms-classic-9bj.3.*).
# Feature probes report three distinct negative states: absent (auto probe
# found nothing), disabled (explicit option), unsupported (prerequisite off,
# e.g. EGL without OpenGL). Enabled + missing fails setup.

project(
  'xmms-classic',
  'c',
  version: run_command('cat', 'VERSION', check: true).stdout().strip(),
  license: 'GPL-2.0-or-later',
  meson_version: '>= 1.3.2',
  default_options: [
    'c_std=gnu17',
    'warning_level=1',
    'wrap_mode=nodownload',
  ],
)

cc = meson.get_compiler('c')
fs = import('fs')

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

# Controlled warning policy (xmms-classic-9bj.7.3): warning_level=1 keeps
# -Wall from the legacy build, -Dwerror=true enforces it in controlled jobs
# (ci profile and tools/check-warning-policy.py), and every legacy category
# below is an explicit, reviewed suppression. Remove an entry once its
# category is fixed so new diagnostics stay visible.
legacy_warning_args = [
  '-Wpointer-arith',
  '-DGLIB_DISABLE_DEPRECATION_WARNINGS',
  '-Wno-deprecated-declarations',
  '-Wno-pointer-sign',
  '-Wno-unused-result',
  '-Wno-unused-but-set-variable',
  '-Wno-unused-variable',
  '-Wno-unused-function',
  '-Wno-unused-value',
  '-Wno-format-overflow',
]
if cc.get_id() == 'gcc'
  legacy_warning_args += [
    '-Wno-discarded-qualifiers',
    '-Wno-restrict',
  ]
elif cc.get_id() == 'clang'
  legacy_warning_args += [
    '-Wno-incompatible-pointer-types-discards-qualifiers',
  ]
endif
add_project_arguments(legacy_warning_args, language: 'c')

# xmms/i18n.h is generated into the build tree (subdir('xmms')), but
# headers under source xmms/ include it by bare name (util_menu.h ->
# "i18n.h"). The directory of the including file only resolves that in a
# worktree where Autotools configure has run, so every target needs the
# build tree's xmms/ directory on the include path to build from a clean
# checkout.
add_project_arguments(
  '-I' + (meson.project_build_root() / 'xmms'),
  language: 'c',
)

# System dependency discovery, pkg-config first (versions mirror configure.in).
gtk_dep = dependency('gtk4', version: '>= 4.10')
glib_dep = dependency('glib-2.0', version: '>= 2.66')
gmodule_dep = dependency('gmodule-2.0')
epoxy_dep = dependency('epoxy')
x11_dep = dependency('x11')
xext_dep = dependency('xext')
threads_dep = dependency('threads')
# The math library is part of libc on some systems; link it when present.
m_dep = cc.find_library('m', required: false)

# Feature probes (configure.in mappings).

# ALSA (AM_PATH_ALSA [0.9.0], graceful fallback).
alsa_opt = get_option('alsa')
alsa_dep = dependency('alsa', version: '>= 0.9.0', required: false)
have_alsa = alsa_dep.found() and not alsa_opt.disabled()
if alsa_opt.enabled() and not alsa_dep.found()
  error('ALSA output plugin requested (-Dalsa=enabled) but alsa >= 0.9.0 was not found')
endif

# OpenGL plugins: GL library plus GL/gl.h and GL/glx.h (dead MesaGL
# fallback dropped; pkg-config gl covers it).
opengl_opt = get_option('opengl')
gl_dep = dependency('gl', required: false)
have_opengl = not opengl_opt.disabled() \
  and gl_dep.found() \
  and cc.has_header('GL/gl.h') \
  and cc.has_header('GL/glx.h')
if opengl_opt.enabled() and not have_opengl
  error('OpenGL plugins requested (-Dopengl=enabled) but the GL library or GL/gl.h + GL/glx.h were not found')
endif

# EGL and Wayland follow OpenGL, as in configure.in.
egl_dep = dependency('egl', required: false)
wayland_dep = dependency('wayland-client', required: false)
have_opengl_egl = have_opengl and egl_dep.found() and cc.has_header('EGL/egl.h')
have_wayland_client = have_opengl_egl and wayland_dep.found()

# mikmod (AM_PATH_LIBMIKMOD [3.1.5]); libmikmod-config is the fallback.
mikmod_opt = get_option('mikmod')
mikmod_dep = dependency('libmikmod', version: '>= 3.1.5', required: false)
mikmod_version = ''
if mikmod_dep.found()
  mikmod_version = mikmod_dep.version()
else
  mikmod_config = find_program('libmikmod-config', required: false)
  if mikmod_config.found()
    mikmod_result = run_command(mikmod_config, '--version', check: false)
    if mikmod_result.returncode() == 0
      mikmod_version = mikmod_result.stdout().strip()
    endif
    mikmod_cflags = run_command(mikmod_config, '--cflags', check: false)
    mikmod_libs = run_command(mikmod_config, '--libs', check: false)
    if mikmod_version != '' and mikmod_cflags.returncode() == 0 and mikmod_libs.returncode() == 0
      mikmod_link_args = mikmod_libs.stdout().strip().split()
      mikmod_ldadd = run_command(mikmod_config, '--ldadd', check: false)
      if mikmod_ldadd.returncode() == 0
        mikmod_link_args += mikmod_ldadd.stdout().strip().split()
      endif
      mikmod_dep = declare_dependency(
        compile_args: mikmod_cflags.stdout().strip().split(),
        link_args: mikmod_link_args,
      )
    endif
  endif
endif
have_mikmod = mikmod_dep.found() and not mikmod_opt.disabled()
if mikmod_opt.enabled() and not have_mikmod
  error('MikMod input plugin requested (-Dmikmod=enabled) but libmikmod >= 3.1.5 was not found')
endif

# Ogg Vorbis (XIPH_PATH_OGG + XIPH_PATH_VORBIS + ov_read_float probe).
# The >= 1.0 version floors carry the probe's guarantee: the four-argument
# ov_read_float call is vorbis 1.0+ API.
vorbis_opt = get_option('vorbis')
ogg_dep = dependency('ogg', required: false)
vorbis_dep = dependency('vorbis', version: '>= 1.0', required: false)
vorbisfile_dep = dependency('vorbisfile', version: '>= 1.0', required: false)
have_oggvorbis = not vorbis_opt.disabled() and ogg_dep.found() and vorbis_dep.found() and vorbisfile_dep.found()
if vorbis_opt.enabled() and not have_oggvorbis
  error('Ogg Vorbis input plugin requested (-Dvorbis=enabled) but ogg, vorbis >= 1.0, or vorbisfile >= 1.0 was not found')
endif

# zlib (AC_CHECK_LIB z inflate); targets keep the direct link when found.
zlib_dep = dependency('zlib', required: false)
have_zlib = zlib_dep.found()

# X11 session management (AC_CHECK_LIB SM SmcOpenConnection).
sm_dep = dependency('sm', required: false)
ice_dep = dependency('ice', required: false)
have_sm = sm_dep.found()

# XF86VidMode (AC_CHECK_LIB Xxf86vm, a link probe; keep that fallback).
xxf86vm_dep = dependency('xxf86vm', required: false)
if not xxf86vm_dep.found()
  xxf86vm_dep = cc.find_library('Xxf86vm', required: false)
endif
have_xf86vidmode = xxf86vm_dep.found()

# gtk-mcp debug agent, off by default (GTK_MCP_CFLAGS/GTK_MCP_LIBS from
# the environment still win, as in configure.in).
gtk_mcp_opt = get_option('gtk-mcp')
gtk_mcp_prefix = get_option('gtk-mcp-prefix')
have_gtk_mcp = false
gtk_mcp_dep = dependency('gtk-mcp-agent', version: '>= 0.3.1', required: false)
if not gtk_mcp_opt.disabled()
  if not gtk_mcp_dep.found() and gtk_mcp_prefix != ''
    gtk_mcp_include = gtk_mcp_prefix / 'include'
    gtk_mcp_lib = cc.find_library(
      'gtk_mcp_agent_capi',
      dirs: [gtk_mcp_prefix / 'lib'],
      has_headers: ['gtk-mcp-agent.h'],
      header_include_directories: include_directories(gtk_mcp_include),
      required: false,
    )
    if gtk_mcp_lib.found()
      gtk_mcp_dep = declare_dependency(
        dependencies: [gtk_mcp_lib],
        include_directories: include_directories(gtk_mcp_include),
      )
    endif
  endif
  # Normal search paths, matching configure.in's prefix-less fallback.
  if not gtk_mcp_dep.found() and gtk_mcp_prefix == ''
    gtk_mcp_dep = cc.find_library(
      'gtk_mcp_agent_capi',
      has_headers: ['gtk-mcp-agent.h'],
      required: false,
    )
  endif
  if gtk_mcp_dep.found()
    have_gtk_mcp = cc.links(
      '#include <gtk-mcp-agent.h>\n' +
      'int main (void) { gtk_mcp_agent_attach ((void *) 0); return 0; }',
      dependencies: [gtk_mcp_dep, gtk_dep],
    )
  endif
endif
if gtk_mcp_opt.enabled() and not have_gtk_mcp
  error('gtk-mcp agent requested (-Dgtk-mcp=enabled) but gtk-mcp-agent >= 0.3.1 was not found; install it or pass -Dgtk-mcp-prefix=DIR')
endif

# gettext (AM_GNU_GETTEXT + shipped intl/). glibc provides a complete
# gettext; the Meson build links libc's instead of compiling intl/.
# The po subdir compiles and installs the catalogs.
have_gettext = cc.has_function('gettext') \
  and cc.has_function('dgettext') \
  and cc.has_function('ngettext') \
  and cc.has_function('bind_textdomain_codeset')
enable_nls = have_gettext

# iconv (AM_ICONV).
have_iconv = cc.has_function('iconv', prefix: '#include <iconv.h>')
iconv_const = ''
if have_iconv and cc.compiles(
  '#include <iconv.h>\n' +
  'extern size_t iconv (iconv_t cd, const char **inbuf, size_t *inbytes, char **outbuf, size_t *outbytes);\n' +
  'int main (void) { return 0; }'
)
  iconv_const = 'const'
endif

# POSIX functions (XMMS_FUNC_POSIX with librt fallback; the libposix4
# branch is dead) plus AC_CHECK_FUNCS and AC_FUNC_MMAP.
posix_extra_libs = []
posix_functions = ['sched_setscheduler', 'nanosleep', 'mkdtemp', 'sched_get_priority_max']
have_functions = {}
foreach f : posix_functions
  found = cc.has_function(f)
  if not found
    rt_dep = cc.find_library('rt', required: false)
    if rt_dep.found() and cc.has_function(f, dependencies: rt_dep)
      found = true
      posix_extra_libs += rt_dep
    endif
  endif
  have_functions += {f: found}
endforeach
have_mmap = cc.has_function('mmap', prefix: '#include <sys/mman.h>')
have_functions += {'mmap': have_mmap}

# nl_langinfo(CODESET).
have_langinfo_h = cc.has_header('langinfo.h')
have_codeset = have_langinfo_h and cc.has_function('nl_langinfo')

# Installed player discovery (AC_PATH_PROG XMMS_PATH). A snap-shipped
# player is not an installation (configure.in guard).
installed_xmms_path = ''
installed_xmms_prog = find_program('xmms-classic', required: false)
if installed_xmms_prog.found() and not installed_xmms_prog.full_path().startswith('/snap/bin/')
  installed_xmms_path = installed_xmms_prog.full_path()
endif

# Thread-safe Xlib (AC_TRY_RUN with XInitThreads; cross builds assume yes).
xlib_threadsafe = meson.is_cross_build()
if not xlib_threadsafe
  xlib_probe = cc.run(
    '#include <X11/Xlib.h>\n' +
    'int main (void) { return XInitThreads () == 0 ? 1 : 0; }',
    dependencies: [x11_dep],
  )
  xlib_threadsafe = xlib_probe.returncode() == 0
endif

# Paths.
prefix = get_option('prefix')
bindir = prefix / get_option('bindir')
libdir = prefix / get_option('libdir')
datadir = prefix / get_option('datadir')
includedir = prefix / get_option('includedir')
mandir = prefix / get_option('mandir')
plugindir = libdir / 'xmms'
xmms_datadir = datadir / 'xmms'
localedir = prefix / get_option('localedir')

portable = get_option('portable')
portable_install_rpath = ''
if portable
  portable_install_rpath = '$ORIGIN/' + fs.relative_to(libdir, bindir)
endif

# Category directories (PLUGINSUBS and the per-class plugin dirs).
if get_option('one-plugin-dir')
  plugin_subdirs = ['Plugins']
else
  plugin_subdirs = ['Output', 'Input', 'Effect', 'General', 'Visualization']
endif

# Development plugin root under the selected profile. Each category's
# build definition stages modules into dev_plugin_dirs[category]; the
# directories exist even before the category plugins port.
dev_plugin_dir = meson.project_build_root() / 'plugins'
dev_plugin_categories = [
  'Input',
  'Output',
  'Effect',
  'General',
  'Visualization',
  'VisClient',
]
dev_plugin_dirs = {}
foreach category : dev_plugin_categories
  category_dir = dev_plugin_dir / category
  dev_plugin_dirs += {category: category_dir}
  run_command('mkdir', '-p', category_dir, check: true)
endforeach

# Generated headers, isolated in the build directory.
conf_data = configuration_data()

conf_data.set_quoted('PACKAGE', 'xmms')
conf_data.set_quoted('PACKAGE_NAME', 'xmms')
conf_data.set_quoted('PACKAGE_TARNAME', 'xmms')
conf_data.set_quoted('PACKAGE_VERSION', meson.project_version())
conf_data.set_quoted('PACKAGE_STRING', 'xmms ' + meson.project_version())
conf_data.set_quoted('VERSION', meson.project_version())

# Platform checks (AC_C_BIGENDIAN, AC_CHECK_SIZEOF long, socklen_t).
if host_machine.endian() == 'big'
  conf_data.set('WORDS_BIGENDIAN', 1)
endif
conf_data.set('SIZEOF_LONG', cc.sizeof('long'))
have_socklen_t = cc.has_type(
  'socklen_t',
  prefix: '#include <sys/types.h>\n#include <sys/socket.h>',
)
if not have_socklen_t
  conf_data.set('socklen_t', 'int')
endif

# Header probes (AC_CHECK_HEADERS across both configure scripts).
headers = [
  'unistd.h', 'fcntl.h', 'sys/ioctl.h', 'fnmatch.h', 'limits.h',
  'sched.h', 'wchar.h', 'fts.h', 'sys/time.h', 'sys/sched.h',
  'linux/cdrom.h', 'linux/joystick.h', 'stdio.h', 'stdlib.h',
  'string.h', 'locale.h', 'langinfo.h',
]
have_headers = {}
foreach h : headers
  have_headers += {h: cc.has_header(h)}
  if have_headers.get(h, false)
    conf_data.set('HAVE_' + h.underscorify().to_upper(), 1)
  endif
endforeach
stdc_headers = have_headers.get('stdio.h', false) \
  and have_headers.get('stdlib.h', false) \
  and have_headers.get('string.h', false)
if stdc_headers
  conf_data.set('STDC_HEADERS', 1)
endif

# Function probes (XMMS_FUNC_POSIX, AC_CHECK_FUNCS, AC_FUNC_MMAP).
foreach f : have_functions.keys()
  if have_functions.get(f)
    conf_data.set('HAVE_' + f.to_upper(), 1)
  endif
endforeach

# gettext and iconv results.
if enable_nls
  conf_data.set('ENABLE_NLS', 1)
  conf_data.set('HAVE_GETTEXT', 1)
  conf_data.set('HAVE_DCGETTEXT', 1)
endif
if have_iconv
  conf_data.set('HAVE_ICONV', 1)
  conf_data.set('ICONV_CONST', iconv_const)
endif
if have_codeset
  conf_data.set('HAVE_CODESET', 1)
endif

# X11 and optional-plugin results.
foreach entry : [
    ['WITH_SM', have_sm],
    ['XF86VIDMODE', have_xf86vidmode],
    ['HAVE_WAYLAND_CLIENT', have_wayland_client],
    ['HAVE_GTK_MCP', have_gtk_mcp],
    ['HAVE_LIBASOUND', have_alsa],
    ['HAVE_LIBZ', have_zlib],
    ['HAVE_GL_GL_H', have_opengl],
    ['HAVE_GL_GLX_H', have_opengl],
  ]
  if entry.get(1)
    conf_data.set(entry.get(0), 1)
  endif
endforeach

if get_option('ipv6')
  conf_data.set('USE_IPV6', 1)
endif
if not get_option('user-plugin-dir')
  conf_data.set('DISABLE_USER_PLUGIN_DIR', 1)
endif
if get_option('cdda-device') != ''
  conf_data.set_quoted('CDDA_DEVICE', get_option('cdda-device'))
endif
if get_option('cdda-dir') != ''
  conf_data.set_quoted('CDDA_DIRECTORY', get_option('cdda-dir'))
endif

config_h = configure_file(
  input: 'meson' / 'config.h.meson',
  output: 'config.h',
  configuration: conf_data,
)

# XMMS_DEFINES from configure.in, shared by the player and the helper
# programs.
plugin_subdirs_arg = ''
foreach dir : plugin_subdirs
  if plugin_subdirs_arg != ''
    plugin_subdirs_arg += ','
  endif
  plugin_subdirs_arg += '"' + dir + '"'
endforeach

xmms_defines = [
  '-DBINDIR="' + bindir + '"',
  '-DDATA_DIR="' + xmms_datadir + '"',
  '-DPLUGIN_DIR="' + plugindir + '"',
  '-DBUILD_PLUGIN_DIR="' + meson.project_build_root() + '"',
  '-DDEV_PLUGIN_DIR="' + dev_plugin_dir + '"',
  '-DXMMS_SOURCE_DIR="' + meson.project_source_root() + '"',
  '-DPLUGINSUBS=' + plugin_subdirs_arg,
  '-DLOCALEDIR="' + localedir + '"',
]
if portable
  xmms_defines += ['-DXMMS_PORTABLE']
endif

# xmms/i18n.h mirrors the AM_CONFIG_HEADER second header; the player and
# private libraries build after libxmms, and Output holds the plugin core.
subdir('libxmms')
subdir('Output')
subdir('Input')
subdir('Effect')
subdir('General')
subdir('Visualization')
subdir('xmms')
subdir('prefs')
subdir('vis')
subdir('wmxmms')
subdir('po')
subdir('tests')

# Desktop resources from packaging/: launcher entries and themed icons.
install_data(
  'packaging' / 'xmms.desktop',
  'packaging' / 'santa-dj-visualization.desktop',
  install_dir: get_option('datadir') / 'applications',
)

icon_sizes = [
  '16x16', '22x22', '24x24', '32x32', '36x36', '48x48',
  '64x64', '72x72', '96x96', '128x128', '192x192', '256x256', '512x512',
]
foreach size : icon_sizes
  icon_dir = get_option('datadir') / 'icons' / 'hicolor' / size / 'apps'
  install_data(
    'packaging' / 'icons' / 'hicolor' / size / 'apps' / 'xmms.png',
    install_dir: icon_dir,
  )
  install_data(
    'packaging' / 'icons' / 'hicolor' / size / 'apps' / 'santa-dj-visualization.png',
    install_dir: icon_dir,
  )
endforeach

# Manual pages (Makefile.am man_MANS), generated with the configured data root.
conf_man = configuration_data()
conf_man.set('VERSION', meson.project_version())
conf_man.set('datadir', datadir)
conf_man.set('datarootdir', datadir)
xmms_classic_man = configure_file(
  input: 'xmms-classic.1.in',
  output: 'xmms-classic.1',
  configuration: conf_man,
)
wmxmms_man = configure_file(
  input: 'wmxmms.1.in',
  output: 'wmxmms.1',
  configuration: conf_man,
)
install_data(
  xmms_classic_man,
  wmxmms_man,
  install_dir: get_option('mandir') / 'man1',
)

# Plugin development kit: xmms-config, pkg-config metadata and the Autoconf
# macro (xmms-config.in, xmms-classic.pc.in, xmms.m4).
pkg_config = find_program('pkg-config')
gtk_cflags = run_command(
  pkg_config, '--cflags', 'gtk4 >= 4.10', check: true,
).stdout().strip()
gtk_libs = run_command(
  pkg_config, '--libs', 'gtk4 >= 4.10', check: true,
).stdout().strip()

conf_xmms_config = configuration_data()
conf_xmms_config.set('prefix', prefix)
conf_xmms_config.set('exec_prefix', '${prefix}')
conf_xmms_config.set('datarootdir', '${prefix}/' + get_option('datadir'))
conf_xmms_config.set('datadir', '${datarootdir}')
conf_xmms_config.set('PACKAGE', 'xmms')
conf_xmms_config.set('VERSION', meson.project_version())
conf_xmms_config.set('includedir', '${prefix}/' + get_option('includedir'))
conf_xmms_config.set('libdir', libdir)
conf_xmms_config.set('GTK_LIBS', gtk_libs)
conf_xmms_config.set('GTK_CFLAGS', gtk_cflags)
conf_xmms_config.set('plugindir', plugindir)
foreach category : [
    ['VISUALIZATION_PLUGIN_DIR', 'Visualization'],
    ['INPUT_PLUGIN_DIR', 'Input'],
    ['OUTPUT_PLUGIN_DIR', 'Output'],
    ['EFFECT_PLUGIN_DIR', 'Effect'],
    ['GENERAL_PLUGIN_DIR', 'General'],
  ]
  category_dir = get_option('one-plugin-dir') ? 'Plugins' : category.get(1)
  conf_xmms_config.set(category.get(0), category_dir)
endforeach
configure_file(
  input: 'xmms-config.in',
  output: 'xmms-config',
  configuration: conf_xmms_config,
  install: true,
  install_dir: get_option('bindir'),
  install_mode: 'rwxr-xr-x',
)

conf_pc = configuration_data()
conf_pc.set('prefix', prefix)
conf_pc.set('exec_prefix', '${prefix}')
conf_pc.set('libdir', libdir)
conf_pc.set('includedir', includedir)
conf_pc.set('VERSION', meson.project_version())
configure_file(
  input: 'xmms-classic.pc.in',
  output: 'xmms-classic.pc',
  configuration: conf_pc,
  install: true,
  install_dir: get_option('libdir') / 'pkgconfig',
)

install_data('xmms.m4', install_dir: get_option('datadir') / 'aclocal')

# Configuration summary.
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
    'Prefix': prefix,
    'Plugin directory': plugindir,
    'Development plugin directory': dev_plugin_dir,
    'Data directory': xmms_datadir,
    'Locale directory': localedir,
    'Manual directory': mandir / 'man1',
    'Category directories': ', '.join(plugin_subdirs),
    'User plugin directory': get_option('user-plugin-dir'),
    'Portable resources': portable,
    'VisClient directory': 'VisClient',
  },
  section: 'Paths',
)

summary(
  {
    'Sanitizers': get_option('b_sanitize') == '' ? 'none' : get_option(
      'b_sanitize',
    ),
    'Coverage': get_option('b_coverage') ? 'enabled' : 'disabled',
    'Warnings as errors': get_option('werror') ? 'enabled' : 'disabled',
  },
  section: 'Diagnostics',
)

summary(
  {
    'GTK4': gtk_dep,
    'GLib': glib_dep,
    'GModule': gmodule_dep,
    'epoxy': epoxy_dep,
    'X11': x11_dep,
    'Xext': xext_dep,
    'Threads': threads_dep,
    'libm': m_dep,
  },
  section: 'Required dependencies',
)

# Feature states, reported distinctly: yes (version), absent, disabled,
# unsupported (prerequisite feature off).
alsa_state = 'absent: alsa >= 0.9.0 not found'
if alsa_opt.disabled()
  alsa_state = 'disabled'
elif have_alsa
  alsa_state = 'yes ' + alsa_dep.version()
endif
mikmod_state = 'absent: libmikmod >= 3.1.5 not found'
if mikmod_opt.disabled()
  mikmod_state = 'disabled'
elif have_mikmod
  mikmod_state = 'yes ' + mikmod_version
endif
vorbis_state = 'absent: ogg / vorbis >= 1.0 not found'
if vorbis_opt.disabled()
  vorbis_state = 'disabled'
elif have_oggvorbis
  vorbis_state = 'yes ' + vorbisfile_dep.version()
endif
opengl_state = 'absent: GL library or headers not found'
if opengl_opt.disabled()
  opengl_state = 'disabled'
elif have_opengl
  opengl_state = 'yes'
endif
egl_state = 'absent: EGL not found'
if not have_opengl
  egl_state = 'unsupported: requires OpenGL plugins'
elif have_opengl_egl
  egl_state = 'yes'
endif
wayland_state = 'absent: wayland-client not found'
if not have_opengl_egl
  wayland_state = 'unsupported: requires the EGL vis client'
elif have_wayland_client
  wayland_state = 'yes'
endif
iconv_state = 'absent: iconv not found'
if have_iconv
  iconv_state = 'yes'
  if iconv_const == 'const'
    iconv_state += ' (const declarations)'
  endif
endif
gtk_mcp_state = 'absent: gtk-mcp-agent >= 0.3.1 not found'
if gtk_mcp_opt.disabled()
  gtk_mcp_state = 'disabled'
elif have_gtk_mcp
  gtk_mcp_state = 'yes'
endif

# yes/absent probes without option handling.
simple_probes = {
  'X11 session management': [have_sm, 'yes', 'absent: libSM not found'],
  'XF86VidMode extension': [have_xf86vidmode, 'yes', 'absent: libXxf86vm not found'],
  'zlib': [have_zlib, 'yes ' + zlib_dep.version(), 'absent: zlib not found'],
  'gettext (libc)': [have_gettext, 'yes', 'absent: libc gettext not found'],
  'mmap': [have_mmap, 'yes', 'absent: no working mmap'],
}
features = {
  'ALSA output plugin': alsa_state,
  'MikMod input plugin': mikmod_state,
  'Ogg Vorbis input plugin': vorbis_state,
  'FFmpeg helper': have_ffmpeg,
  'AAC input plugin': have_aac,
  'OpenGL plugins': opengl_state,
  'OpenGL EGL vis client': egl_state,
  'Wayland EGL in vis client': wayland_state,
  'iconv': iconv_state,
  'gtk-mcp debug agent': gtk_mcp_state,
}
foreach name : simple_probes.keys()
  probe = simple_probes.get(name)
  if probe.get(0)
    features += {name: probe.get(1)}
  else
    features += {name: probe.get(2)}
  endif
endforeach
summary(features, section: 'Feature probes')

# Explicitly disabled features, listed on their own.
feature_labels = {
  'aac': 'AAC input plugin',
  'alsa': 'ALSA output plugin',
  'mikmod': 'MikMod input plugin',
  'vorbis': 'Ogg Vorbis input plugin',
  'ir': 'IRman General plugin',
  'joystick': 'Joystick General plugin',
  'song_change': 'Song Change General plugin',
  'coverviewerxp': 'CoverViewerXP General plugin',
  'opengl': 'OpenGL plugins',
  'gtk-mcp': 'gtk-mcp debug agent',
}
disabled = {}
foreach o : feature_labels.keys()
  if get_option(o).disabled()
    disabled += {feature_labels.get(o): 'disabled'}
  endif
endforeach
if disabled.keys().length() > 0
  summary(disabled, section: 'Explicitly disabled')
endif

notes = {}
if installed_xmms_path != ''
  notes += {'Installed player': installed_xmms_path}
  if installed_xmms_path != prefix / 'bin' / 'xmms-classic'
    notes += {'Prefix mismatch': 'the installed player is not under the configured prefix'}
  endif
endif
if not xlib_threadsafe
  notes += {'Thread-safe Xlib': 'not detected; player may misbehave with threads'}
endif
if posix_extra_libs.length() > 0
  notes += {'POSIX libraries': 'linking librt for POSIX functions'}
endif
if notes.keys().length() > 0
  summary(notes, section: 'Notes')
endif
