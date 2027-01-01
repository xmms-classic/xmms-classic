# Test registration. Suites and expected inventory live in tests/.

test_runner = find_program('meson/run-test.sh')
sh = find_program('sh')
python3 = find_program('python3')
ffmpeg_cli = find_program('ffmpeg', required: have_ffmpeg)

source_root = meson.project_source_root()
build_root = meson.project_build_root()
tests_source_dir = meson.current_source_dir()
tests_build_dir = meson.current_build_dir()

test_include_dirs = [
  include_directories('..'),
  include_directories('../libxmms'),
  include_directories('../xmms'),
  include_directories('../prefs'),
]
test_common_c_args = [
  '-I' + build_root,
  '-I' + (build_root / 'xmms'),
]
# The headless test environment keeps GTK_A11Y=none and disables
# MALLOC_PERTURB_ for the Santa DJ GL tests.
test_env = ['GTK_A11Y=none', 'MALLOC_PERTURB_=0', 'XMMS_TEST_ISOLATION=1', 'XMMS_CHANGE_AREAS=', 'XMMS_PR_REQUIRE_RESULTS=']
test_ui_representative_env = test_env + ['XMMS_UI_CASE_SET=representative']
test_timeout = 180
# Long tests keep their Meson budgets and matching runner deadlines, ten
# seconds earlier so the runner can clean up and emit diagnostics first.
test_timeout_long = 300
test_timeout_long_args = ['--timeout', '290']
test_timeout_extended = 240
test_timeout_extended_args = ['--timeout', '230']

# Audio selections nest: PR fast tests also run in the standard and full local
# suites. Real-device pacing and the bounded-read workload stay out of PR fast.
audio_fast_suites = ['audio', 'audio-fast', 'audio-standard', 'audio-full']
audio_standard_suites = ['audio', 'audio-standard', 'audio-full']
audio_full_suites = ['audio', 'audio-full']

have_config = ['-DHAVE_CONFIG_H']
ffs_args = ['-ffunction-sections', '-fdata-sections']
gc_args = ['-Wl,--gc-sections']
common_deps = [gtk_dep]
gtk_compile_only = gtk_dep.partial_dependency(
  compile_args: true,
  includes: true,
  link_args: false,
  links: false,
)

xtst_dep = dependency('xtst', required: false)
if not xtst_dep.found()
  xtst_dep = cc.find_library('Xtst', required: false)
endif
xtst_deps = xtst_dep.found() ? [xtst_dep] : []
gio_dep = dependency('gio-2.0')
dl_dep = cc.find_library('dl', required: false)
dl_deps = dl_dep.found() ? [dl_dep] : []
gl_test_deps = gl_dep.found() ? [gl_dep] : []
m_deps = m_dep.found() ? [m_dep] : []

xmms_binary = build_root / 'xmms' / 'xmms-classic'
prefs_binary = build_root / 'prefs' / 'xmms-prefs'
vis_binary = build_root / 'vis' / 'xmms-vis'
baseline_dir = source_root / 'tests' / 'baselines'

vis_client_plugin_dir = dev_plugin_dirs['VisClient']
visualization_plugin_dir = dev_plugin_dirs['Visualization']
output_plugin_dir = dev_plugin_dirs['Output']
santa_module = vis_client_plugin_dir / 'libchristmas_santa_dj_vis.so'
opengl_vis_module = vis_client_plugin_dir / 'libopengl_spectrum_vis.so'
opengl_module = visualization_plugin_dir / 'libogl_spectrum.so'
blur_scope_module = visualization_plugin_dir / 'libbscope.so'
alsa_module = output_plugin_dir / 'libALSA.so'

vis_scan_dir = tests_build_dir / 'vis-scan-plugins'
vis_scan_empty_dir = tests_build_dir / 'vis-scan-plugins-empty'
test_plugins_dir = tests_build_dir / 'test-plugins'
outputplugin_plugins_dir = tests_build_dir / 'test-outputplugin-plugins'

test_depends_alsa = []
test_depends_opengl = []
test_depends_opengl_vis = []
test_depends_santa = []
if have_alsa
  test_depends_alsa = [alsa_stage]
endif
if have_opengl
  test_depends_opengl = [opengl_spectrum_stage]
endif
if have_opengl_egl
  test_depends_opengl_vis = [opengl_spectrum_vis_stage]
  test_depends_santa = [christmas_santa_dj_vis_stage]
endif

# Fixture modules and layouts for the test inventory.
fixture_vis_client = shared_module(
  'fixture-vis-client',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_vis_client_invalid = shared_module(
  'fixture-vis-client-invalid',
  files('fixture-vis-client-invalid.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_vis_client_nosym = shared_module(
  'fixture-vis-client-nosym',
  files('fixture-vis-client-nosym.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)

fixture_vis_alpha = shared_module(
  'vis-scan-alpha',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DFIXTURE_NAME="Alpha fixture"',
    '-DFIXTURE_DESCRIPTION="Alpha fixture visualizer"',
  ],
  install: false,
  build_by_default: false,
)
fixture_vis_zulu = shared_module(
  'vis-scan-zulu',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DFIXTURE_NAME="Zulu fixture"',
    '-DFIXTURE_DESCRIPTION="Zulu fixture visualizer"',
  ],
  install: false,
  build_by_default: false,
)
fixture_vis_broken = shared_module(
  'vis-scan-broken',
  files('fixture-vis-client-invalid.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_vis_nosym = shared_module(
  'vis-scan-nosym',
  files('fixture-vis-client-nosym.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_vis_sys_alpha = shared_module(
  'vis-scan-system-alpha',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DFIXTURE_NAME="System alpha fixture"',
    '-DFIXTURE_DESCRIPTION="System alpha fixture visualizer"',
  ],
  install: false,
  build_by_default: false,
)
fixture_vis_system = shared_module(
  'vis-scan-system',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DFIXTURE_NAME="System fixture"',
    '-DFIXTURE_DESCRIPTION="System fixture visualizer"',
  ],
  install: false,
  build_by_default: false,
)
fixture_vis_home = shared_module(
  'vis-scan-home',
  files('fixture-vis-client.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DFIXTURE_NAME="Home fixture"',
    '-DFIXTURE_DESCRIPTION="Home fixture visualizer"',
  ],
  install: false,
  build_by_default: false,
)

vis_scan_layout = custom_target(
  'vis-scan-plugins-layout',
  input: [
    fixture_vis_alpha,
    fixture_vis_zulu,
    fixture_vis_broken,
    fixture_vis_nosym,
    fixture_vis_sys_alpha,
    fixture_vis_system,
    fixture_vis_home,
  ],
  output: 'vis-scan-plugins.stamp',
  command: [
    sh, '-c',
    '''set -eu
dest=$1
stamp=$2
shift 2
install -D -m 0755 "$1" "$dest/plugins/VisClient/libalpha.so"
install -D -m 0755 "$2" "$dest/plugins/VisClient/libzulu.so"
install -D -m 0755 "$3" "$dest/plugins/VisClient/libbroken.so"
install -D -m 0755 "$4" "$dest/plugins/VisClient/libnosym.so"
install -D -m 0755 "$5" "$dest/system/VisClient/libalpha.so"
install -D -m 0755 "$6" "$dest/system/VisClient/libsystem.so"
install -D -m 0755 "$7" "$dest/home/libhome.so"
mkdir -p "$dest/plugins/VisClient"
echo 'this is not a module' > "$dest/plugins/VisClient/garbage.so"
: > "$stamp"
''',
    'vis-scan-plugins-layout',
    vis_scan_dir,
    tests_build_dir / 'vis-scan-plugins.stamp',
    fixture_vis_alpha,
    fixture_vis_zulu,
    fixture_vis_broken,
    fixture_vis_nosym,
    fixture_vis_sys_alpha,
    fixture_vis_system,
    fixture_vis_home,
  ],
  build_by_default: false,
)

vis_scan_empty = custom_target(
  'vis-scan-plugins-empty-layout',
  output: 'vis-scan-plugins-empty.stamp',
  command: [
    sh, '-c',
    '''set -eu
dest=$1
stamp=$2
mkdir -p "$dest/plugins" "$dest/vis/plugins"
: > "$dest/.built"
: > "$stamp"
''',
    'vis-scan-plugins-empty-layout',
    vis_scan_empty_dir,
    tests_build_dir / 'vis-scan-plugins-empty.stamp',
  ],
  build_by_default: false,
)

fixture_audio_library_plugin = shared_module(
  'fixture-audio-library',
  files('fixture-audio-library-plugin.c'),
  name_prefix: '',
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
audio_library_fixture_dir = tests_build_dir / 'audio-library-plugins'
audio_library_fixture_stage = custom_target(
  'audio-library-fixture-stage',
  input: fixture_audio_library_plugin,
  output: 'audio-library-fixture.stamp',
  command: [
    sh,
    '-c',
    '''set -eu
mkdir -p "$1"
install -m 0755 "$2" "$1/libfixture-audio-library.so"
: > "$3"
''',
    'audio-library-fixture-stage',
    audio_library_fixture_dir,
    '@INPUT@',
    '@OUTPUT@',
  ],
  build_by_default: false,
)

fixture_input_plugin = shared_module(
  'fixture-input',
  files('fixture-input-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_eq_plugin = shared_module(
  'fixture-eq',
  files('fixture-eq-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_eq_legacy_plugin = shared_module(
  'fixture-eq-legacy',
  files('fixture-eq-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + ['-DFIXTURE_EQ_LEGACY_ONLY=1'],
  install: false,
  build_by_default: false,
)
fixture_output_plugin = shared_module(
  'fixture-output',
  files('fixture-output-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
cmdline_pacing_output = shared_module(
  'fixture-pacing-output',
  files('fixture-pacing-output-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_lifecycle_plugin = shared_module(
  'fixture-lifecycle',
  files('fixture-lifecycle-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
fixture_no_entry_plugin = shared_module(
  'fixture-no-entry',
  files('fixture-no-entry-plugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)

test_plugins_layout = custom_target(
  'test-plugins-layout',
  input: [
    fixture_input_plugin,
    fixture_output_plugin,
    fixture_lifecycle_plugin,
    fixture_no_entry_plugin,
  ],
  output: 'test-plugins.stamp',
  command: [
    sh, '-c',
    '''set -eu
dest=$1
stamp=$2
shift 2
mkdir -p "$dest/plugins/Input"
mkdir -p "$dest/plugins/Output"
mkdir -p "$dest/lifecycle/Input"
mkdir -p "$dest/errors/Input"
mkdir -p "$dest/empty-dev"
install -m 0755 "$1" "$dest/plugins/Input/libfixture-input.so"
install -m 0755 "$2" "$dest/plugins/Output/libfixture-output.so"
install -m 0755 "$3" "$dest/lifecycle/Input/liblifecycle.so"
install -m 0755 "$4" "$dest/errors/Input/libnoentry.so"
echo 'this is not a module' > "$dest/errors/Input/garbage.so"
: > "$stamp"
''',
    'test-plugins-layout',
    test_plugins_dir,
    tests_build_dir / 'test-plugins.stamp',
    fixture_input_plugin,
    fixture_output_plugin,
    fixture_lifecycle_plugin,
    fixture_no_entry_plugin,
  ],
  build_by_default: false,
)

outputplugin_plugins_layout = custom_target(
  'test-outputplugin-plugins-layout',
  output: 'test-outputplugin-plugins.stamp',
  command: [
    sh, '-c',
    '''set -eu
dest=$1
stamp=$2
mkdir -p "$dest/plugins/Output"
: > "$dest/plugins/Output/libALSA.so"
: > "$stamp"
''',
    'test-outputplugin-plugins-layout',
    outputplugin_plugins_dir,
    tests_build_dir / 'test-outputplugin-plugins.stamp',
  ],
  build_by_default: false,
)

mini_wm = executable(
  'mini-wm',
  files('mini-wm.c'),
  include_directories: test_include_dirs,
  dependencies: [gtk_compile_only, x11_dep],
  c_args: test_common_c_args + ['-DMINI_WM_STANDALONE'],
  install: false,
  build_by_default: false,
)

# Shared objects for equalizer preset and menu tests.
eq_objects = static_library(
  'test-eq-preset-objects',
  files(
    '../xmms/eq_presets.c',
    '../xmms/eq_presets_store.c',
    '../xmms/eq_presets_store_io.c',
    '../xmms/eq_presets_group.c',
    '../xmms/eq_presets_winamp.c',
    '../xmms/eq_gain.c',
    '../xmms/eq_store_format.c',
    '../xmms/config_eq.c',
    '../xmms/config_eq_curve.c',
    '../xmms/config_order.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + [
    '-DXMMS_EQ_STORE_TEST_HOOK',
    '-DXMMS_CONFIG_PERSIST_TEST_HOOK',
  ],
  install: false,
  build_by_default: false,
)
menu_objects = static_library(
  'test-menu-objects',
  files(
    '../xmms/util_menu.c',
    '../xmms/flyout_menu.c',
    '../xmms/flyout_menu_nav.c',
    '../xmms/widget.c',
    '../xmms/widget_coords.c',
  ),
  link_with: [xmms_trace, xmms_trace_input],
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
prefplugin_object = static_library(
  'test-prefplugin-object',
  files('../prefs/prefplugin.c', '../prefs/prefplugin_async.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test_spawn_objects = static_library(
  'test-spawn-objects',
  files('test-spawn-common.c', 'test-xvfb-spawn.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)

test_config_objects = static_library(
  'test-config-objects',
  files('../libxmms/configfile.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test_ctrlproto_objects = static_library(
  'test-ctrlproto-objects',
  files(
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test_ctrlclient_objects = static_library(
  'test-ctrlclient-objects',
  files(
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test_control_server_objects = static_library(
  'test-control-server-objects',
  files(
    '../xmms/control_server.c',
    '../xmms/control_server_plugins.c',
    '../xmms/control_registry.c',
    '../xmms/control_reactor.c',
    '../xmms/control_reactor_v2.c',
    '../xmms/control_subscriptions.c',
    '../xmms/control_outbox.c',
    '../xmms/control_reply.c',
    '../xmms/control_dispatch.c',
    '../xmms/control_dispatch_commands.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test_cvr_default_objects = static_library(
  'test-cvr-default-objects',
  files('../xmms/cvr_default.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test_window_geometry_objects = static_library(
  'test-window-geometry-objects',
  files(
    '../xmms/window_geometry.c',
    '../xmms/window_geometry_hint.c',
    '../xmms/window_layout.c',
    '../xmms/window_layout_fit.c',
    '../xmms/window_recovery.c',
    '../xmms/window_recovery_search.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
menu_test_support = static_library(
  'test-menu-support',
  files('menu-test-support.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
window_recovery_e2e_support = static_library(
  'test-window-recovery-e2e-support',
  files('window-recovery-e2e-support.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
  ],
  install: false,
  build_by_default: false,
)

cmdline_deny_socket = shared_library(
  'cmdline-deny-self-socket',
  files('cmdline-deny-self-socket.c'),
  include_directories: test_include_dirs,
  dependencies: dl_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)

audio_flags_fixture = executable(
  'fixture-audio-flags',
  files(
    'fixture-audio-flags.c',
    '../xmms/fft.c',
    '../xmms/vis_frame.c',
    '../xmms/vis_format.c',
    '../libxmms/trace.c',
    '../vis/plugins/christmas_santa_dj/audio_analysis.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../vis/plugins/christmas_santa_dj'),
  ],
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)

# Script-backed checks.
test(
  'test-bare-launch',
  test_runner,
  args: test_timeout_long_args + [
    '--xvfb',
    '--keep-wayland',
    tests_source_dir / 'pytest' / 'run-cases.sh',
    tests_source_dir / 'pytest' / 'test_bare_launch.py',
    tests_source_dir / 'pytest' / 'test_profile_launch.py',
  ],
  env: test_env + [
    'XMMS_CLASSIC_BIN=' + xmms_binary,
    'XMMS_BUILD_ROOT=' + build_root,
    'XMMS_SOURCE_ROOT=' + source_root,
  ],
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [xmms_classic],
  timeout: test_timeout_long,
)
test(
  'test-c-lint',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-c-lint.sh',
    source_root,
    build_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-comment-guard',
  test_runner,
  args: [tests_source_dir / 'test-comment-guard.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-build-target-audit',
  test_runner,
  args: [
    python3.full_path(),
    source_root / 'tools' / 'check-test-targets.py',
    tests_source_dir / 'meson.build',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-architecture-guard',
  test_runner,
  args: [
    python3.full_path(),
    tests_source_dir / 'test-architecture-guard.py',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-pytest-env-guard',
  test_runner,
  args: [
    python3.full_path(),
    tests_source_dir / 'test-pytest-env-guard.py',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-pytest-tap-mapping',
  test_runner,
  args: test_timeout_long_args + [
    python3.full_path(),
    tests_source_dir / 'test-pytest-tap-mapping.py',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-pytest-sample-cases',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'pytest' / 'run-cases.sh',
    '-k', 'passes or writes_wav or parametrized',
    tests_source_dir / 'pytest' / 'test-sample-cases.py',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-pytest-cli-cases',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'pytest' / 'run-cases.sh',
    '-k', 'help or version',
    tests_source_dir / 'pytest' / 'test_cli.py',
  ],
  env: test_env + ['XMMS_CLASSIC_BIN=' + xmms_binary],
  workdir: tests_build_dir,
  suite: ['unit', 'smoke'],
  depends: [xmms_classic],
  timeout: test_timeout,
)
test(
  'test-pytest-wiring',
  test_runner,
  args: test_timeout_long_args + [
    python3.full_path(),
    tests_source_dir / 'test-pytest-wiring.py',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-plugin-config-writer-guard',
  test_runner,
  args: [
    python3.full_path(),
    tests_source_dir / 'test-plugin-config-writer-guard.py',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-hook-no-build',
  test_runner,
  args: [tests_source_dir / 'test-hook-no-build.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['integration', 'portability'],
  timeout: test_timeout,
)
test(
  'test-cleanup-legacy-autotools',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-cleanup-legacy-autotools.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  timeout: test_timeout_long,
)
test(
  'test-cleanup-merged',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-cleanup-merged.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  timeout: test_timeout_long,
)
test(
  'test-dev-just',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-dev-just.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  timeout: test_timeout_long,
)
test(
  'test-dev-scheduler',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-dev-scheduler.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  timeout: test_timeout_long,
)
test(
  'test-diagnostics',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-diagnostics.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-verification-gates',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-verification-gates.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-ui-schedule',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-ui-schedule.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-quarantine-gates',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-quarantine.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-ci-wait',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-ci-wait.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-dual-ci',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-dual-ci.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-ffmpeg-builds',
  test_runner,
  args: [tests_source_dir / 'test-ffmpeg-builds.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: audio_full_suites + ['portability', 'unit'],
  timeout: test_timeout,
)
test(
  'test-build-parity',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-build-parity.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'packaging', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-file-length-guard',
  test_runner,
  args: [tests_source_dir / 'test-file-length-guard.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-intl-generated-sources',
  test_runner,
  args: [tests_source_dir / 'test-intl-generated-sources.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['packaging', 'portability'],
  timeout: test_timeout,
)
test(
  'test-audio-hardware',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-audio-hardware.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging', 'unit'],
  timeout: test_timeout_long,
)
test(
  'test-package-commands',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-package-commands.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout_long,
)
test(
  'test-package-ffaudio',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-package-ffaudio.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout_long,
)
test(
  'test-package-gate',
  test_runner,
  args: [tests_source_dir / 'test-package-gate.sh', source_root],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout,
)
test(
  'test-package-prereqs',
  test_runner,
  args: [tests_source_dir / 'test-package-prereqs.sh', source_root],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout,
)
test(
  'test-package-recipes',
  test_runner,
  args: [tests_source_dir / 'test-package-recipes.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout,
)
test(
  'test-plugin-linkage',
  test_runner,
  args: [tests_source_dir / 'test-plugin-linkage.sh', build_root],
  env: test_env, workdir: tests_build_dir,
  suite: audio_fast_suites + ['plugins'],
  timeout: test_timeout,
)
test(
  'test-quality-tools',
  test_runner,
  args: test_timeout_long_args + [
    tests_source_dir / 'test-quality-tools.sh',
    source_root,
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout_long,
)
test(
  'test-release-tools',
  test_runner,
  args: [tests_source_dir / 'test-release-tools.sh', source_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout,
)
test(
  'test-source-archive',
  test_runner,
  args: [tests_source_dir / 'test-source-archive.sh', source_root],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['packaging'],
  timeout: test_timeout,
)
test(
  'test-inventory',
  test_runner,
  args: [tests_source_dir / 'test-inventory.sh', source_root, build_root],
  env: test_env, workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)
test(
  'test-abi-compat',
  test_runner,
  args: [
    tests_source_dir / 'test-abi-compat.sh',
    build_root,
    have_ffaudio ? 'yes' : 'no',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_fast_suites + ['plugins', 'portability'],
  depends: [libxmms, xmms_classic] + (have_ffaudio ? [ffaudio_stage] : []),
  timeout: test_timeout,
)
test(
  'test-installed-headers',
  test_runner,
  args: [tests_source_dir / 'test-installed-headers.sh', build_root],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'portability'],
  depends: [libxmms],
  timeout: test_timeout,
)
test(
  'test-pixel-baselines',
  test_runner,
  args: [tests_source_dir / 'test-pixel-baselines.sh', baseline_dir],
  env: test_env, workdir: tests_build_dir,
  suite: ['pixel', 'portability'],
  timeout: test_timeout,
)

# Unit and component tests.
exe = executable(
  'test-xentry',
  files('test-xentry.c', '../libxmms/xentry.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-xentry', test_runner,
  args: [tests_build_dir / 'test-xentry'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-general-config',
  files(
    'test-general-config.c',
    '../General/general_config.c',
    '../General/coverviewerxp/cvr_config.c',
    '../General/coverviewerxp/cvr_paths.c',
    '../General/song_change/song_change_config.c',
    '../General/ir/ir_config.c',
    '../General/joystick/joy_config.c',
    '../libxmms/configupdate.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [test_window_geometry_objects, test_config_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-general-config',
  test_runner,
  args: [tests_build_dir / 'test-general-config'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

cvr_plugin_sources = files(
  '../libxmms/configupdate.c',
  '../libxmms/trace.c',
  '../libxmms/trace_input.c',
  '../General/general_config.c',
  '../General/general_config.h',
  '../General/coverviewerxp/cvr_lrc.c',
  '../General/coverviewerxp/cvr_paths.c',
  '../xmms/window_geometry.c',
  '../xmms/window_geometry_hint.c',
  '../General/coverviewerxp/cvr_config.c',
  '../General/coverviewerxp/cvr_metadata.c',
  '../General/coverviewerxp/cvr_id3.c',
  '../General/coverviewerxp/cvr_ogg.c',
  '../General/coverviewerxp/cvr_covers.c',
  '../General/coverviewerxp/cvr_cover_ops.c',
  '../General/coverviewerxp/cvr_load.c',
  '../General/coverviewerxp/cvr_draw.c',
  '../General/coverviewerxp/cvr_dirty.c',
  '../General/coverviewerxp/cvr_cache.c',
  '../General/coverviewerxp/cvr_thumb_cache.c',
  '../General/coverviewerxp/cvr_scale.c',
  '../General/coverviewerxp/cvr_frame.c',
  '../General/coverviewerxp/cvr_controls.c',
  '../General/coverviewerxp/cvr_title.c',
  '../General/coverviewerxp/cvr_thumb.c',
  '../General/coverviewerxp/cvr_state.c',
  '../General/coverviewerxp/cvr_positions.c',
  '../General/coverviewerxp/cvr_resize.c',
  '../xmms/resize_snap.c',
  '../xmms/instance_identity.c',
)
cvr_test_deps = common_deps + audio_tags_dep + m_deps
cvr_test_c_args = test_common_c_args + have_config + [
  '-DDATA_DIR="/fallback/data"',
  '-DXMMS_SOURCE_DIR="/fallback/source"',
  '-DBUILD_PLUGIN_DIR="' + build_root + '"',
]

exe = executable(
  'test-coverviewerxp',
  files(
    'test-coverviewerxp.c',
    'cvr_dirty_tests.c',
    'cvr_dirty_fixture.c',
    'cvr_clip_tests.c',
    'cvr_redraw_area_tests.c',
    'cvr_window_stubs.c',
    'cvr_draw_tests.c',
    'cvr_frame_tests.c',
    'cvr_extra_tests.c',
    'cvr_notify_tests.c',
    'cvr_cache_tests.c',
    'cvr_resize_tests.c',
    'cvr_resize_settle_tests.c',
    'cvr_resize_bench.c',
    'cvr_chrome_cache_tests.c',
    'cvr_chrome_tile_tests.c',
    'cvr_menu_tests.c',
    '../General/coverviewerxp/cvr_menu_model.c',
    'cvr_draw_work.c',
    'cvr_state_stubs.c',
    'cvr_stub_skin.c',
    '../libxmms/configfile.c',
    '../General/coverviewerxp/cvr_notify.c',
    '../General/coverviewerxp/cvr_window.c',
  ) + cvr_plugin_sources,
  include_directories: test_include_dirs,
  dependencies: cvr_test_deps,
  c_args: cvr_test_c_args,
  link_args: [
    '-Wl,--wrap=gdk_pixbuf_new_from_file',
    '-Wl,--wrap=gdk_pixbuf_scale_simple',
    '-Wl,--wrap=gdk_cairo_set_source_pixbuf',
    '-Wl,--wrap=cvr_window_title_text',
    '-Wl,--wrap=cvr_config_save',
    '-Wl,--wrap=cvr_window_apply_skin_size',
    '-Wl,--wrap=cvr_controls_paint',
    '-Wl,--wrap=cairo_image_surface_create',
    '-Wl,--wrap=cairo_surface_destroy',
    '-Wl,--wrap=gtk_widget_queue_draw',
    '-Wl,--wrap=gtk_widget_get_allocation',
    '-Wl,--wrap=gtk_widget_get_width',
    '-Wl,--wrap=gtk_widget_get_height',
    '-Wl,--wrap=cvr_title_draw_text',
    '-Wl,--wrap=cvr_cache_thumb',
    '-Wl,--wrap=gtk_widget_set_size_request',
    '-Wl,--wrap=cvr_window_apply_default_size',
    '-Wl,--wrap=gtk_widget_get_mapped',
    '-Wl,--wrap=gtk_widget_set_visible',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-coverviewerxp',
  test_runner,
  args: [tests_build_dir / 'test-coverviewerxp'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cvr-close-lifecycle',
  files(
    'cvr_lifecycle_tests.c',
    'cvr_window_stubs.c',
    'cvr_draw_work.c',
    'cvr_state_stubs.c',
    'cvr_stub_skin.c',
    '../libxmms/configfile.c',
    '../General/coverviewerxp/cvr_notify.c',
    '../General/coverviewerxp/cvr_window.c',
  ) + cvr_plugin_sources,
  include_directories: test_include_dirs,
  dependencies: cvr_test_deps,
  c_args: cvr_test_c_args,
  link_args: [
    '-Wl,--wrap=gdk_pixbuf_new_from_file',
    '-Wl,--wrap=gdk_pixbuf_scale_simple',
    '-Wl,--wrap=gdk_cairo_set_source_pixbuf',
    '-Wl,--wrap=cvr_window_title_text',
    '-Wl,--wrap=cvr_config_save',
    '-Wl,--wrap=cvr_window_apply_skin_size',
    '-Wl,--wrap=cvr_controls_paint',
    '-Wl,--wrap=cairo_image_surface_create',
    '-Wl,--wrap=cairo_surface_destroy',
    '-Wl,--wrap=gtk_widget_queue_draw',
    '-Wl,--wrap=gtk_widget_get_allocation',
    '-Wl,--wrap=gtk_widget_get_width',
    '-Wl,--wrap=gtk_widget_get_height',
    '-Wl,--wrap=cvr_title_draw_text',
    '-Wl,--wrap=cvr_cache_thumb',
    '-Wl,--wrap=gtk_widget_set_size_request',
    '-Wl,--wrap=cvr_window_apply_default_size',
    '-Wl,--wrap=gtk_widget_get_mapped',
    '-Wl,--wrap=gtk_widget_set_visible',
    '-Wl,--wrap=cvr_request_disable',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-close-lifecycle',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-cvr-close-lifecycle'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cvr-settings-dialog',
  files(
    'test-cvr-settings-dialog.c',
    'cvr_window_stubs.c',
    'cvr_draw_work.c',
    'cvr_state_stubs.c',
    'cvr_stub_skin.c',
    '../libxmms/configfile.c',
    '../General/coverviewerxp/cvr_dialogs.c',
    '../General/coverviewerxp/cvr_notify.c',
    '../General/coverviewerxp/cvr_window.c',
  ) + cvr_plugin_sources,
  include_directories: test_include_dirs,
  dependencies: cvr_test_deps,
  c_args: cvr_test_c_args,
  link_args: [
    '-Wl,--wrap=gdk_pixbuf_new_from_file',
    '-Wl,--wrap=gdk_pixbuf_scale_simple',
    '-Wl,--wrap=gdk_cairo_set_source_pixbuf',
    '-Wl,--wrap=cvr_window_title_text',
    '-Wl,--wrap=cvr_config_save',
    '-Wl,--wrap=cvr_window_apply_skin_size',
    '-Wl,--wrap=cvr_controls_paint',
    '-Wl,--wrap=cairo_image_surface_create',
    '-Wl,--wrap=cairo_surface_destroy',
    '-Wl,--wrap=gtk_widget_queue_draw',
    '-Wl,--wrap=gtk_widget_get_allocation',
    '-Wl,--wrap=gtk_widget_get_width',
    '-Wl,--wrap=gtk_widget_get_height',
    '-Wl,--wrap=cvr_title_draw_text',
    '-Wl,--wrap=cvr_cache_thumb',
    '-Wl,--wrap=gtk_widget_set_size_request',
    '-Wl,--wrap=cvr_window_apply_default_size',
    '-Wl,--wrap=gtk_widget_get_mapped',
    '-Wl,--wrap=gtk_widget_set_visible',
    '-Wl,--wrap=cvr_request_disable',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-settings-dialog',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-cvr-settings-dialog'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

cvr_manager_exe = executable(
  'test-cvr-manager',
  files(
    'test-cvr-manager.c',
    '../General/coverviewerxp/cvr_manager.c',
    '../General/coverviewerxp/cvr_thumb_cache.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-manager',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-cvr-manager'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [cvr_manager_exe],
  timeout: test_timeout,
)

menu_popover_exe = executable(
  'test-cvr-menu-popover',
  files(
    'test-cvr-menu-popover.c',
    '../General/coverviewerxp/cvr_menu.c',
    '../libxmms/trace.c',
    '../libxmms/trace_input.c',
    '../General/coverviewerxp/cvr_menu_model.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-menu-popover',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-cvr-menu-popover'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [menu_popover_exe],
  timeout: test_timeout,
)

bench_cvr_exe = executable(
  'bench-cvr-resize',
  files(
    'cvr_bench_main.c',
    'cvr_bench_stubs.c',
    'cvr_resize_bench.c',
    '../libxmms/configfile.c',
  ) + cvr_plugin_sources,
  include_directories: test_include_dirs,
  dependencies: cvr_test_deps,
  c_args: cvr_test_c_args,
  install: false,
  build_by_default: false,
)
benchmark(
  'cvr-resize',
  bench_cvr_exe,
  env: test_env,
  workdir: tests_build_dir,
  timeout: 120,
)

exe = executable(
  'test-util-header',
  files('test-util-header.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-util-header', test_runner,
  args: [tests_build_dir / 'test-util-header'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-xmms-paths',
  files('test-xmms-paths.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-xmms-paths', test_runner,
  args: [tests_build_dir / 'test-xmms-paths'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-trace',
  files('test-trace.c', '../libxmms/trace.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-trace',
  test_runner,
  args: [tests_build_dir / 'test-trace'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-xmms-paths-portable',
  files('test-xmms-paths-portable.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-xmms-paths-portable', test_runner,
  args: [tests_build_dir / 'test-xmms-paths-portable'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-output-core',
  files(
    'test-output-core.c',
    '../Output/core/output_core.c',
    '../Output/core/output_convert.c',
    '../Output/core/output_pump.c',
  ),
  include_directories: test_include_dirs + [include_directories('../Output/core')],
  dependencies: common_deps + [threads_dep],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-output-core', test_runner,
  args: [tests_build_dir / 'test-output-core'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['audio-output', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-output-coherence',
  files(
    'test-output-coherence.c',
    '../Output/core/output_core.c',
    '../Output/core/output_convert.c',
    '../Output/core/output_pump.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../Output/core'),
  ],
  dependencies: common_deps + [threads_dep],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-output-coherence',
  test_runner,
  args: [tests_build_dir / 'test-output-coherence'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['audio-output', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-output-drain',
  files(
    'test-output-drain.c',
    '../Output/core/output_core.c',
    '../Output/core/output_convert.c',
    '../Output/core/output_pump.c',
  ),
  include_directories: test_include_dirs + [include_directories('../Output/core')],
  dependencies: common_deps + [threads_dep],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-output-drain', test_runner,
  args: [tests_build_dir / 'test-output-drain'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['audio-output', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-output-convert',
  files(
    'test-output-convert.c',
    '../Output/core/output_core.c',
    '../Output/core/output_convert.c',
    '../Output/core/output_pump.c',
  ),
  include_directories: test_include_dirs + [include_directories('../Output/core')],
  dependencies: common_deps + [threads_dep],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-output-convert', test_runner,
  args: [tests_build_dir / 'test-output-convert'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-filebrowser',
  files(
    'test-filebrowser.c',
    '../xmms/util_filebrowser.c',
    '../xmms/util_addurl.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-filebrowser', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-filebrowser'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-font-load',
  files('test-font-load.c', '../xmms/util_font.c', '../xmms/bitmapfont.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep, zlib_dep] + m_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-font-load', test_runner,
  args: [tests_build_dir / 'test-font-load'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

eq_tests = [
  'test-equalizer-presets',
  'test-eq-preset-export',
  'test-eq-preset-incomplete',
  'test-eq-winamp-defaults',
  'test-eq-winamp-codec',
  'test-eq-preset-groups',
  'test-eq-preset-helpers',
]
foreach name : eq_tests
  exe = executable(
    name,
    files(name + '.c'),
    include_directories: test_include_dirs,
    dependencies: common_deps + [threads_dep] + m_deps,
    c_args: test_common_c_args,
    link_with: [eq_objects],
    install: false,
    build_by_default: false,
  )
  test(
    name, test_runner,
    args: [tests_build_dir / name],
    env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
  )
endforeach

exe = executable(
  'test-eq-store-migration',
  files(
    'test-eq-store-migration.c',
    'test-eq-store-migration-presets.c',
    'eq-store-migration-support.c',
    '../xmms/mainwin_config.c',
    '../xmms/config_save.c',
    '../xmms/config_merge.c',
    '../xmms/config_merge_apply.c',
    '../xmms/config_merge_state.c',
    '../xmms/config_order.c',
    '../xmms/config_journal.c',
    '../xmms/eq_state.c',
    '../xmms/window_positions_config.c',
    '../xmms/cvr_default.c',
    '../xmms/window_geometry.c',
    '../xmms/window_geometry_hint.c',
    '../xmms/window_layout.c',
    '../xmms/window_layout_fit.c',
    '../libxmms/trace.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_EQ_STORE_TEST_HOOK',
    '-DXMMS_CONFIG_PERSIST_TEST_HOOK',
  ],
  link_with: [eq_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-eq-store-migration',
  test_runner,
  args: [tests_build_dir / 'test-eq-store-migration'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-config-sync',
  files(
    'test-config-sync.c',
    'test-config-sync-eq.c',
    'test-config-sync-order.c',
    'test-config-sync-order-recovery.c',
    'test-config-sync-order-support.c',
    'test-config-sync-startup.c',
    'test-config-sync-updates.c',
    'test-config-general-updates.c',
    'test-config-sync-input-plugins.c',
    'test-config-sync-conflict.c',
    '../Input/ffaudio/config.c',
    '../Input/cdaudio/config.c',
    '../Input/mikmod/config.c',
    'eq-store-migration-support.c',
    '../General/general_config.c',
    '../General/coverviewerxp/cvr_config.c',
    '../General/coverviewerxp/cvr_paths.c',
    '../General/song_change/song_change_config.c',
    '../General/ir/ir_config.c',
    '../General/joystick/joy_config.c',
    '../xmms/mainwin_config.c',
    '../xmms/config_save.c',
    '../xmms/vis_host_lifecycle.c',
    '../xmms/vis_host_spawn.c',
    '../xmms/config_merge.c',
    '../xmms/config_merge_apply.c',
    '../xmms/config_merge_state.c',
    '../xmms/config_order.c',
    '../xmms/config_journal.c',
    '../xmms/eq_state.c',
    '../xmms/window_positions_config.c',
    '../xmms/cvr_default.c',
    '../xmms/window_geometry.c',
    '../xmms/window_geometry_hint.c',
    '../xmms/window_layout.c',
    '../xmms/window_layout_fit.c',
    '../libxmms/trace.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_EQ_STORE_TEST_HOOK',
    '-DXMMS_CONFIG_PERSIST_TEST_HOOK',
    '-DXMMS_VIS_BUILD_PATH="' + vis_binary + '"',
  ],
  link_with: [eq_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-config-sync',
  test_runner,
  args: [tests_build_dir / 'test-config-sync'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe, xmms_vis],
  timeout: test_timeout,
)

exe = executable(
  'test-equalizer-window',
  files(
    'test-equalizer-window.c',
    '../xmms/eq_display.c',
    '../xmms/eq_slider.c',
    '../xmms/eq_state.c',
    '../xmms/eq_gain.c',
    '../xmms/equalizer_keys.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + m_deps,
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-equalizer-window', test_runner,
  args: [tests_build_dir / 'test-equalizer-window'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-eq-state',
  files(
    'test-eq-state.c',
    '../xmms/eq_state.c',
    '../xmms/eq_gain.c',
    '../xmms/eq_store_format.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-eq-state', test_runner,
  args: [tests_build_dir / 'test-eq-state'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-eq-display',
  files(
    'test-eq-display.c',
    '../xmms/eq_display.c',
    '../xmms/eq_gain.c',
    '../xmms/eq_graph.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + ffs_args + [
    '-DEQ_TEST_SOURCE_DIR="' + source_root + '"',
  ],
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-eq-display',
  test_runner,
  args: [tests_build_dir / 'test-eq-display'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-skinnedwin-chrome',
  files('test-skinnedwin-chrome.c', '../xmms/skinnedwin_chrome.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-skinnedwin-chrome', test_runner,
  args: [tests_build_dir / 'test-skinnedwin-chrome'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefplugin',
  files(
    'test-prefplugin.c',
    'test-prefplugin-status.c',
    'test-prefplugin-dropdown.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  link_with: [prefplugin_object],
  install: false,
  build_by_default: false,
)
test(
  'test-prefplugin', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefplugin'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefplugin-vis-client',
  files('test-prefplugin-vis-client.c', '../prefs/prefs_vis.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  link_with: [prefplugin_object],
  install: false,
  build_by_default: false,
)
test(
  'test-prefplugin-vis-client', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefplugin-vis-client'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'plugins'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefs-general-reload',
  files(
    'test-prefs-general-reload.c',
    '../prefs/prefs_plugin.c',
    '../prefs/prefs_plugin_ops.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  link_with: [prefplugin_object],
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-general-reload',
  test_runner,
  args: [
    '--xvfb',
    tests_build_dir / 'test-prefs-general-reload',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: [
    'ui',
    'plugins',
  ],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefs-plugin-watch',
  files(
    'test-prefs-plugin-watch.c',
    '../prefs/prefs_plugin_watch.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [xmms_trace],
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-plugin-watch',
  test_runner,
  args: [tests_build_dir / 'test-prefs-plugin-watch'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefplugin-poll',
  files('test-prefplugin-poll.c', 'test-prefplugin-poll-async.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  link_with: [prefplugin_object],
  install: false,
  build_by_default: false,
)
test(
  'test-prefplugin-poll', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefplugin-poll'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefplugin-buttons',
  files('test-prefplugin-buttons.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  link_with: [prefplugin_object],
  install: false,
  build_by_default: false,
)
test(
  'test-prefplugin-buttons', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefplugin-buttons'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-file-info-async',
  files('test-file-info-async.c', '../Input/file-info.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  link_with: libxmms,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-file-info-async',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-file-info-async'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-plugin-dialog',
  files('test-plugin-dialog.c', 'test-plugin-dialog-trace.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  link_with: [libxmms, xmms_trace],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-plugin-dialog',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-plugin-dialog'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefsclient',
  files(
    'test-prefsclient.c',
    'test-prefsclient-async.c',
    'test-prefsclient-batch.c',
    'test-prefsclient-reconcile.c',
    'test-prefsclient-reconcile-faults.c',
    'test-prefsclient-support.c',
    'prefs-client-fake-batch.c',
    'prefs-fake-server.c',
    'prefs-fake-server-batch.c',
    'prefs-fake-server-apply.c',
    '../prefs/prefs_client.c',
    '../prefs/prefs_client_apply.c',
    '../prefs/prefs_client_async.c',
    '../prefs/prefs_client_config.c',
    '../prefs/prefs_client_snapshot.c',
    '../prefs/prefs_client_plugin.c',
    '../prefs/prefs_client_plugin_batch.c',
    '../prefs/prefs_client_plugin_identity.c',
    '../prefs/prefs_client_transport.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefsclient', test_runner,
  args: [tests_build_dir / 'test-prefsclient'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefs-config',
  files(
    'test-prefs-config.c',
    'test-prefs-config-config-stubs.c',
    '../xmms/prefs_config.c',
    '../xmms/prefs_effects.c',
    '../libxmms/trace.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-config', test_runner,
  args: [tests_build_dir / 'test-prefs-config'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-prefs-config-sync',
  files(
    'test-prefs-config-sync.c',
    '../xmms/prefs_config.c',
    '../xmms/prefs_effects.c',
    '../libxmms/trace.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-config-sync',
  test_runner,
  args: [tests_build_dir / 'test-prefs-config-sync'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-config-persist',
  files(
    'test-config-persist.c',
    'test-config-persist-order.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../xmms/config_eq.c',
    '../xmms/config_eq_curve.c',
    '../xmms/config_order.c',
    '../xmms/eq_store_format.c',
    '../xmms/eq_gain.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-config-persist',
  test_runner,
  args: [tests_build_dir / 'test-config-persist'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)
exe = executable(
  'test-config-eq',
  files(
    'test-config-eq.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../xmms/config_eq.c',
    '../xmms/config_eq_curve.c',
    '../xmms/config_order.c',
    '../xmms/eq_store_format.c',
    '../xmms/eq_gain.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-config-eq',
  test_runner,
  args: [tests_build_dir / 'test-config-eq'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-config-persist-recovery',
  files(
    'test-config-persist-recovery.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-config-persist-recovery',
  test_runner,
  args: [tests_build_dir / 'test-config-persist-recovery'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefsclient-baseline',
  files(
    'test-prefsclient-baseline.c',
    'prefs-fake-server.c',
    'prefs-fake-server-batch.c',
    'prefs-fake-server-apply.c',
    '../prefs/prefs_client.c',
    '../prefs/prefs_client_apply.c',
    '../prefs/prefs_client_async.c',
    '../prefs/prefs_client_config.c',
    '../prefs/prefs_client_snapshot.c',
    '../prefs/prefs_client_plugin.c',
    '../prefs/prefs_client_plugin_batch.c',
    '../prefs/prefs_client_plugin_identity.c',
    '../prefs/prefs_client_transport.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefsclient-baseline',
  test_runner,
  args: [tests_build_dir / 'test-prefsclient-baseline'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefs-save-trace',
  files(
    'test-prefs-save-trace.c',
    'prefs-fake-server.c',
    'prefs-fake-server-batch.c',
    'prefs-fake-server-apply.c',
    '../prefs/prefs_window.c',
    '../prefs/prefs_window_async.c',
    '../prefs/prefs_about.c',
    '../prefs/prefs_async_state.c',
    '../prefs/prefs_equalizer.c',
    '../prefs/prefs_plugin.c',
    '../prefs/prefs_plugin_ops.c',
    '../prefs/prefs_plugin_watch.c',
    '../prefs/prefs_vis.c',
    '../prefs/prefplugin.c',
    '../prefs/prefplugin_async.c',
    '../prefs/prefs_options.c',
    '../prefs/prefs_options_async.c',
    '../prefs/prefs_font.c',
    '../prefs/prefs_client.c',
    '../prefs/prefs_client_apply.c',
    '../prefs/prefs_client_async.c',
    '../prefs/prefs_client_config.c',
    '../prefs/prefs_client_snapshot.c',
    '../prefs/prefs_client_plugin.c',
    '../prefs/prefs_client_plugin_batch.c',
    '../prefs/prefs_client_plugin_identity.c',
    '../prefs/prefs_client_transport.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
    '../libxmms/titlestring.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  link_with: [bitmapfont],
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-save-trace',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefs-save-trace'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-prefs-save-local',
  files(
    'test-prefs-save-local.c',
    'test-prefs-save-local-slow.c',
    'test-prefs-save-local-reconcile.c',
    'prefs-fake-server.c',
    'prefs-fake-server-batch.c',
    'prefs-fake-server-apply.c',
    '../prefs/prefs_window.c',
    '../prefs/prefs_window_async.c',
    '../prefs/prefs_about.c',
    '../prefs/prefs_async_state.c',
    '../prefs/prefs_equalizer.c',
    '../prefs/prefs_plugin.c',
    '../prefs/prefs_plugin_ops.c',
    '../prefs/prefs_plugin_watch.c',
    '../prefs/prefs_vis.c',
    '../prefs/prefplugin.c',
    '../prefs/prefplugin_async.c',
    '../prefs/prefs_options.c',
    '../prefs/prefs_options_async.c',
    '../prefs/prefs_font.c',
    '../prefs/prefs_client.c',
    '../prefs/prefs_client_apply.c',
    '../prefs/prefs_client_async.c',
    '../prefs/prefs_client_config.c',
    '../prefs/prefs_client_snapshot.c',
    '../prefs/prefs_client_plugin.c',
    '../prefs/prefs_client_plugin_batch.c',
    '../prefs/prefs_client_plugin_identity.c',
    '../prefs/prefs_client_transport.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
    '../libxmms/titlestring.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  link_with: [bitmapfont],
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-save-local',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefs-save-local'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cvr-default',
  files(
    'test-cvr-default-config.c',
    '../xmms/mainwin_config.c',
    '../xmms/config_save.c',
    '../xmms/config_merge.c',
    '../xmms/config_merge_apply.c',
    '../xmms/config_merge_state.c',
    '../xmms/config_order.c',
    '../xmms/config_journal.c',
    '../xmms/eq_state.c',
    '../xmms/config_eq.c',
    '../xmms/config_eq_curve.c',
    '../xmms/eq_store_format.c',
    '../xmms/eq_gain.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../xmms/window_positions_config.c',
    '../xmms/cvr_default.c',
    '../xmms/window_geometry.c',
    '../xmms/window_geometry_hint.c',
    '../xmms/window_layout.c',
    '../xmms/window_layout_fit.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
    '../libxmms/trace.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-default',
  test_runner,
  args: [
    tests_build_dir / 'test-cvr-default',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cvr-default-layout',
  files(
    'test-cvr-default-layout.c',
    '../xmms/cvr_default.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-default-layout',
  test_runner,
  args: [
    tests_build_dir / 'test-cvr-default-layout',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cvr-upgrade',
  files(
    'test-cvr-upgrade.c',
    '../xmms/mainwin_config.c',
    '../xmms/config_eq.c',
    '../xmms/config_eq_curve.c',
    '../xmms/config_order.c',
    '../xmms/eq_store_format.c',
    '../xmms/config_persist.c',
    '../xmms/config_persist_file.c',
    '../xmms/eq_gain.c',
    '../xmms/window_positions_config.c',
    '../xmms/cvr_default.c',
    '../xmms/window_geometry.c',
    '../xmms/window_geometry_hint.c',
    '../xmms/window_layout.c',
    '../xmms/window_layout_fit.c',
    '../libxmms/configfile.c',
    '../libxmms/trace.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-cvr-upgrade',
  test_runner,
  args: [
    tests_build_dir / 'test-cvr-upgrade',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-window-geometry',
  files(
    'test-window-geometry.c',
    '../xmms/window_geometry_place.c',
    '../xmms/window_positions_config.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [test_window_geometry_objects, test_config_objects, xmms_trace],
  install: false,
  build_by_default: false,
)
test(
  'test-window-geometry',
  test_runner,
  args: [
    tests_build_dir / 'test-window-geometry',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-window-layout',
  files(
    'test-window-layout.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [test_window_geometry_objects, test_config_objects, xmms_trace],
  install: false,
  build_by_default: false,
)
test(
  'test-window-layout',
  test_runner,
  args: [
    tests_build_dir / 'test-window-layout',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-window-recovery',
  files(
    'test-window-recovery.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [test_window_geometry_objects, test_config_objects, xmms_trace],
  install: false,
  build_by_default: false,
)
test(
  'test-window-recovery',
  test_runner,
  args: [
    tests_build_dir / 'test-window-recovery',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

if not get_option('coverviewerxp').disabled()
  cvr_plugin_path = dev_plugin_dirs['General'] / 'libcoverviewerxp.so'
  exe = executable(
    'test-cvr-default-e2e',
    files(
      'test-cvr-default-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-cvr-default-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-cvr-default-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-cvr-default-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-cvr-upgrade-e2e',
    files(
      'test-cvr-upgrade-e2e.c',
      'test-cvr-upgrade-e2e-common.c',
      'test-cvr-upgrade-e2e-scale.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-cvr-upgrade-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-cvr-upgrade-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-cvr-upgrade-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-cvr-default-layout-e2e',
    files(
      'test-cvr-default-layout-e2e.c',
      'test-cvr-default-layout-e2e-scale1.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-cvr-default-layout-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-cvr-default-layout-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-cvr-default-layout-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-cvr-default-layout-e2e-representative',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-cvr-default-layout-e2e-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-cvr-default-layout-e2e',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-placement-cancel-e2e',
    files(
      'test-placement-cancel-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-placement-cancel-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-placement-cancel-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-placement-cancel-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-placement-cancel-e2e-representative',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-placement-cancel-e2e-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-placement-cancel-e2e',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-first-drag-e2e',
    files(
      'test-first-drag-e2e.c',
      '../libxmms/configfile.c',
      '../libxmms/ctrlproto.c',
      '../libxmms/ctrlproto_v2.c',
      '../libxmms/ctrlproto_v2_client.c',
      '../libxmms/ctrlproto_v2_session.c',
      '../libxmms/ctrlproto_v2_reader.c',
      '../libxmms/xmmsctrl.c',
      '../libxmms/xmmsctrl_commands.c',
      '../libxmms/xmmsctrl_internal.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-first-drag-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-first-drag-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-first-drag-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
      'pr-deferred',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-first-drag-e2e-representative',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-first-drag-e2e-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-first-drag-e2e',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-recovery-e2e',
    files(
      'test-window-recovery-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
      window_recovery_e2e_support,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-recovery-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-recovery-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-recovery-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
  exe = executable(
    'test-window-recovery-behavior-e2e',
    files(
      'test-window-recovery-behavior-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
      window_recovery_e2e_support,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-recovery-behavior-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-recovery-behavior-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-recovery-behavior-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-scale-seams',
    files(
      'test-scale-seams.c',
      'test-scale-seams-support.c',
      'test-sync-gate-support.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-scale-seams',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-scale-seams: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-scale-seams',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
      'pr-deferred',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-scale-layout-restart',
    files(
      'test-scale-layout-restart.c',
      'test-scale-layout-restart-fresh.c',
      'test-scale-layout-policy.c',
      'test-scale-seams-support.c',
      'test-sync-gate-support.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-scale-layout-restart',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-scale-layout-restart: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-scale-layout-restart',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-enlarge-wm-layout',
    files(
      'test-enlarge-wm-layout.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-enlarge-wm-layout',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '6144x3456x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-enlarge-wm-layout: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-enlarge-wm-layout',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      mini_wm,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-positions',
    files(
      'test-window-positions.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
      test_cvr_default_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-positions',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-positions: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-positions',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-startup-e2e',
    files(
      'test-window-startup-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-startup-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-startup-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-startup-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-window-startup-e2e-representative',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-startup-e2e-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-startup-e2e',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-monitor-recovery-e2e',
    files(
      'test-window-monitor-recovery-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-monitor-recovery-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1280x1024x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-monitor-recovery-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-monitor-recovery-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-startup-scale-e2e',
    files(
      'test-window-startup-scale-e2e.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
    link_with: [
      test_spawn_objects,
      test_ctrlproto_objects,
      test_ctrlclient_objects,
      test_config_objects,
    ],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-startup-scale-e2e',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1280x1024x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-startup-scale-e2e: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-startup-scale-e2e',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-window-cover-drag',
    files('test-window-drag.c', 'test-x11-capture.c'),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
      '-DTEST_COVER_ONLY=1',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-window-cover-drag',
    test_runner,
    args: [
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-window-cover-drag: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-window-cover-drag',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    depends: [exe, xmms_classic, coverviewerxp_stage],
    timeout: test_timeout,
    is_parallel: false,
  )

  exe = executable(
    'test-scale-manual-match',
    files(
      'test-scale-manual-match.c',
      'test-scale-seams-support.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-scale-manual-match',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '2560x1440x24',
      '--require',
      cvr_plugin_path,
      '--skip-message',
      'test-scale-manual-match: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-scale-manual-match',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: [
      'ui',
      'integration',
    ],
    depends: [
      exe,
      xmms_classic,
      coverviewerxp_stage,
    ],
    timeout: test_timeout,
    is_parallel: false,
  )
else
  foreach cvr_e2e_name : [
    'test-cvr-default-e2e',
    'test-cvr-upgrade-e2e',
    'test-cvr-default-layout-e2e',
    'test-cvr-default-layout-e2e-representative',
    'test-first-drag-e2e',
    'test-first-drag-e2e-representative',
    'test-placement-cancel-e2e',
    'test-placement-cancel-e2e-representative',
    'test-scale-manual-match',
    'test-scale-seams',
    'test-scale-layout-restart',
    'test-enlarge-wm-layout',
    'test-window-monitor-recovery-e2e',
    'test-window-recovery-e2e',
    'test-window-recovery-behavior-e2e',
    'test-window-positions',
    'test-window-startup-e2e',
    'test-window-startup-e2e-representative',
    'test-window-startup-scale-e2e',
    'test-window-cover-drag',
  ]
    deferred = cvr_e2e_name in [
      'test-first-drag-e2e',
      'test-scale-seams',
    ]
    test(
      cvr_e2e_name,
      test_runner,
      args: [
        '--skip',
        cvr_e2e_name + ': SKIP (coverviewerxp plugin not built)',
      ],
      env: test_env,
      workdir: tests_build_dir,
      suite: ['ui', 'integration'] + (deferred ? ['pr-deferred'] : []),
      timeout: test_timeout,
    )
  endforeach
endif

exe = executable(
  'test-prefs-launch',
  files(
    'test-prefs-launch.c',
    'test-prefs-launch-batch.c',
    'test-prefs-launch-conflict.c',
    'test-prefs-launch-present.c',
    'test-prefs-launch-shutdown.c',
    'prefs-fake-server.c',
    'prefs-fake-server-batch.c',
    'prefs-fake-server-apply.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
    '-DPREFS_BINARY="' + prefs_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-launch', test_runner,
  args: [tests_build_dir / 'test-prefs-launch'],
  env: test_env, workdir: tests_build_dir, suite: ['integration', 'ui'],
  depends: [exe, xmms_classic, xmms_prefs], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-prefs-preset-live',
  files(
    'test-prefs-preset-live.c',
    '../prefs/prefs_client.c',
    '../prefs/prefs_client_apply.c',
    '../prefs/prefs_client_async.c',
    '../prefs/prefs_client_config.c',
    '../prefs/prefs_client_snapshot.c',
    '../prefs/prefs_client_plugin.c',
    '../prefs/prefs_client_plugin_batch.c',
    '../prefs/prefs_client_plugin_identity.c',
    '../prefs/prefs_client_transport.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_eq.c',
    '../libxmms/xmmsctrl_internal.c',
    '../libxmms/configfile.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
    '-DPRESET_PACING_OUTPUT="' + cmdline_pacing_output.full_path() + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-prefs-preset-live',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-prefs-preset-live'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, xmms_classic, cmdline_pacing_output],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-cmdline-launch',
  files('test-cmdline-launch.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [libxmms, test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
    '-DCMDLINE_DENY_SOCKET_LIB="' + cmdline_deny_socket.full_path() + '"',
    '-DCMDLINE_PACING_OUTPUT="' + cmdline_pacing_output.full_path() + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-cmdline-launch',
  test_runner,
  args: [tests_build_dir / 'test-cmdline-launch'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, xmms_classic, cmdline_deny_socket, cmdline_pacing_output],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-prefs-trace',
  files(
    'test-prefs-trace.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
exe = executable(
  'test-two-core-launch',
  files(
    'test-two-core-launch.c',
    'test-two-core-order.c',
    'test-two-core-enlarge.c',
    'test-two-core-launch-support.c',
    'test-two-core-config-support.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + [threads_dep] + m_deps,
  link_with: [libxmms, test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-two-core-launch',
  test_runner,
  args: [tests_build_dir / 'test-two-core-launch'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)
profile_client = executable(
  'test-profile-client',
  files('test-profile-client.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [m_deps],
  link_with: [libxmms],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-profile-coexistence',
  test_runner,
  args: test_timeout_extended_args + [
    '--xvfb',
    tests_source_dir / 'test-profile-coexistence.sh',
    source_root,
    build_root,
    tests_build_dir / 'test-profile-client',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [profile_client, xmms_classic],
  timeout: test_timeout_extended,
  is_parallel: false,
)

test(
  'test-pytest-enqueue-cases',
  test_runner,
  args: test_timeout_long_args + [
    '--xvfb',
    tests_source_dir / 'pytest' / 'run-cases.sh',
    tests_source_dir / 'pytest' / 'test_remote_enqueue.py',
  ],
  env: test_env + [
    'XMMS_CLASSIC_BIN=' + xmms_binary,
    'XMMS_PROFILE_CLIENT=' + (tests_build_dir / 'test-profile-client'),
    'XMMS_PACING_OUTPUT=' + (tests_build_dir / 'libfixture-pacing-output.so'),
  ],
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [profile_client, cmdline_pacing_output, xmms_classic],
  timeout: test_timeout_long,
  is_parallel: false,
)

test(
  'test-prefs-trace',
  test_runner,
  args: [tests_build_dir / 'test-prefs-trace'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, xmms_classic, xmms_prefs],
  timeout: test_timeout,
  is_parallel: false,
)

test(
  'test-prefs-isolation', test_runner,
  args: [
    'sh',
    '-c',
    '''srcdir=$1
! grep -R -E 'xmms_cfg_|configfile\\.h|fopen\\(|g_file_set_contents' "$srcdir/prefs" --include='*.c' --include='*.h' || exit 1
! grep -R -E '#include.*"(xmms\\.h|main\\.h|prefs_config\\.h)"' "$srcdir/prefs" --include='*.c' --include='*.h' || exit 1''',
    'test-prefs-isolation', source_root,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'portability'], timeout: test_timeout,
)

test(
  'test-eq-presets-isolation', test_runner,
  args: [
    'sh',
    '-c',
    '''srcdir=$1
! grep -Eq '#include.*(<gtk|<gdk|<cairo|X11/|"xmms\\.h"|"widget\\.h"|"eq_slider\\.h")' "$srcdir/xmms/eq_presets.c" "$srcdir/xmms/eq_presets.h" || exit 1
"${CC:-cc}" -I"$srcdir" -I"$srcdir/libxmms" $(pkg-config --cflags glib-2.0) -fsyntax-only "$srcdir/xmms/eq_presets.c"''',
    'test-eq-presets-isolation', source_root,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'portability'], timeout: test_timeout,
)

exe = executable(
  'test-ctrlserver',
  files(
    'test-ctrlserver.c',
    'test-ctrlserver-batch.c',
    'test-ctrlserver-flow.c',
    'test-ctrlserver-order.c',
    'test-ctrlserver-wake.c',
    'test-ctrlserver-dispatch.c',
    'test-ctrlserver-callback.c',
    'test-ctrlserver-v2-overlap.c',
    'test-ctrlserver-plugin-ids.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlserver', test_runner,
  args: [tests_build_dir / 'test-ctrlserver'],
  env: test_env, workdir: tests_build_dir, suite: ['integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-ctrlserver-vis',
  files(
    'test-ctrlserver-vis.c',
    '../xmms/vis_frame_request.c',
    '../xmms/vis_stream_hub.c',
    '../xmms/vis_frame.c',
    '../xmms/vis_format.c',
    '../xmms/fft.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlserver-vis', test_runner,
  args: [tests_build_dir / 'test-ctrlserver-vis'],
  env: test_env, workdir: tests_build_dir, suite: ['integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-ctrlserver-registry',
  files(
    'test-ctrlserver-registry.c',
    'test-ctrlserver-registry-client.c',
    'test-ctrlserver-dispatch.c',
    'test-ctrlserver-v2.c',
    'test-ctrlserver-subscriptions.c',
    'test-ctrlserver-plugin-state.c',
    'test-ctrlsubscription-client.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlserver-registry', test_runner,
  args: [tests_build_dir / 'test-ctrlserver-registry'],
  env: test_env, workdir: tests_build_dir, suite: ['integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-vis-frame',
  files(
    'test-vis-frame.c',
    '../xmms/vis_frame.c',
    '../xmms/vis_format.c',
    '../libxmms/trace.c',
    '../xmms/fft.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-vis-frame', test_runner,
  args: [tests_build_dir / 'test-vis-frame'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-ctrlsocket-address',
  files(
    'test-ctrlsocket-address.c',
    'test-ctrlsocket-v2.c',
    'test-ctrlsocket-v2-peer.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlsocket-address', test_runner,
  args: [tests_build_dir / 'test-ctrlsocket-address'],
  env: test_env, workdir: tests_build_dir, suite: ['integration', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-ctrlsocket',
  files(
    'test-ctrlsocket.c',
    '../xmms/controlsocket.c',
    '../xmms/eq_gain.c',
    '../xmms/vis_stream_hub.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlsocket',
  test_runner,
  args: [tests_build_dir / 'test-ctrlsocket'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-controlsocket-eq',
  files(
    'test-controlsocket-eq.c',
    '../xmms/controlsocket.c',
    '../xmms/controlsocket_actions.c',
    '../xmms/eq_state.c',
    '../xmms/eq_gain.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  link_with: [libxmms, xmms_trace, test_control_server_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-controlsocket-eq',
  test_runner,
  args: [tests_build_dir / 'test-controlsocket-eq'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-cmdline-local',
  files(
    'test-cmdline-local.c',
    '../xmms/cmdline.c',
    '../xmms/cmdline_actions.c',
    '../xmms/local_actions.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-cmdline-local',
  test_runner,
  args: [tests_build_dir / 'test-cmdline-local'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-visclient',
  files(
    'test-visclient.c',
    'test-vis-server.c',
    '../vis/frame_poll.c',
    '../libxmms/trace.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-visclient', test_runner,
  args: [tests_build_dir / 'test-visclient'],
  env: test_env, workdir: tests_build_dir, suite: ['integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-wmxmms-playback',
  files(
    'test-wmxmms-playback.c',
    '../wmxmms/playback_client.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-wmxmms-playback',
  test_runner,
  args: [tests_build_dir / 'test-wmxmms-playback'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-wmxmms-async',
  files(
    'test-wmxmms-async.c',
    'wmx-fake-server.c',
    'wmx-fake-v1.c',
    'wmx-fake-subscribe.c',
    '../wmxmms/async_client.c',
    '../wmxmms/playback_client.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/ctrlproto_v2_subscription.c',
    '../libxmms/ctrlproto_v2_subscribe.c',
    '../libxmms/xmmsctrl.c',
    '../libxmms/xmmsctrl_commands.c',
    '../libxmms/xmmsctrl_internal.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [threads_dep] + m_deps,
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-wmxmms-async',
  test_runner,
  args: [tests_build_dir / 'test-wmxmms-async'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-wmxmms-dock',
  files(
    'test-wmxmms-dock.c',
    'wmx-fake-server.c',
    'wmx-fake-v1.c',
    'wmx-fake-subscribe.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [libxmms, test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DWMXMMS_BINARY="' + (build_root / 'wmxmms' / 'wmxmms') + '"',
    '-DWMXMMS_ICON="' + (source_root / 'wmxmms' / 'wmxmms.xpm') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-wmxmms-dock',
  test_runner,
  args: [tests_build_dir / 'test-wmxmms-dock'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, wmxmms],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-vis-host-plugin',
  files(
    'test-vis-host-plugin.c',
    '../vis/vis_host.c',
    '../libxmms/visclient.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  c_args: test_common_c_args + have_config + [
    '-DVIS_FIXTURE="' + (tests_build_dir / 'fixture-vis-client.so') + '"',
    '-DVIS_INVALID_FIXTURE="' + (tests_build_dir / 'fixture-vis-client-invalid.so') + '"',
    '-DVIS_NOSYM_FIXTURE="' + (tests_build_dir / 'fixture-vis-client-nosym.so') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-plugin', test_runner,
  args: [tests_build_dir / 'test-vis-host-plugin'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'unit'],
  depends: [exe, fixture_vis_client, fixture_vis_client_invalid, fixture_vis_client_nosym],
  timeout: test_timeout,
)

exe = executable(
  'test-vis-host-plugins',
  files(
    'test-vis-host-plugins.c',
    '../xmms/vis_host_plugins.c',
    '../libxmms/visclient.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  c_args: test_common_c_args + have_config + [
    '-DBUILD_PLUGIN_DIR="' + vis_scan_dir + '"',
    '-DDEV_PLUGIN_DIR="' + (vis_scan_dir / 'plugins') + '"',
    '-DPLUGIN_DIR="/nonexistent"',
    '-DSCAN_FIXTURE="' + (vis_scan_dir / 'home' / 'libhome.so') + '"',
    '-DSCAN_SYSTEM_DIR="' + (vis_scan_dir / 'system') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-plugins', test_runner,
  args: [tests_build_dir / 'test-vis-host-plugins'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'unit'],
  depends: [exe, vis_scan_layout], timeout: test_timeout,
)

exe = executable(
  'test-vis-host-plugins-empty',
  files(
    'test-vis-host-plugins-empty.c',
    '../xmms/vis_host_plugins.c',
    '../libxmms/visclient.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  c_args: test_common_c_args + have_config + [
    '-DBUILD_PLUGIN_DIR="' + vis_scan_empty_dir + '"',
    '-DDEV_PLUGIN_DIR="' + (vis_scan_empty_dir / 'plugins') + '"',
    '-DPLUGIN_DIR="/nonexistent"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-plugins-empty', test_runner,
  args: [tests_build_dir / 'test-vis-host-plugins-empty'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'unit'],
  depends: [exe, vis_scan_empty], timeout: test_timeout,
)

exe = executable(
  'test-vis-host-lifecycle',
  files(
    'test-vis-host-lifecycle.c',
    '../xmms/vis_host_lifecycle.c',
    '../xmms/vis_host_spawn.c',
    '../libxmms/trace.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_VIS_BUILD_PATH="' + vis_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-lifecycle', test_runner,
  args: [tests_build_dir / 'test-vis-host-lifecycle'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-vis-host-restore',
  files(
    'test-vis-host-restore.c',
    '../xmms/vis_host_lifecycle.c',
    '../xmms/vis_host_spawn.c',
    '../libxmms/trace.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_VIS_BUILD_PATH="' + vis_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-restore', test_runner,
  args: [tests_build_dir / 'test-vis-host-restore'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-vis-launch',
  files(
    'test-vis-launch.c',
    'test-vis-server.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DVIS_BINARY="' + vis_binary + '"',
    '-DVIS_FIXTURE="' + (tests_build_dir / 'fixture-vis-client.so') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-launch', test_runner,
  args: [tests_build_dir / 'test-vis-launch'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'integration', 'pixel'],
  depends: [exe, xmms_vis, fixture_vis_client], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-vis-host-toggle',
  files(
    'test-vis-host-toggle.c',
    'test-vis-server.c',
    'test-x11-capture.c',
    '../xmms/vis_host_lifecycle.c',
    '../xmms/vis_host_spawn.c',
    '../libxmms/trace.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DXMMS_VIS_BUILD_PATH="' + vis_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-toggle', test_runner,
  args: [tests_build_dir / 'test-vis-host-toggle'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'integration'],
  depends: [exe, xmms_vis, vis_scan_layout], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-vis-host-early-exit',
  files(
    'test-vis-host-early-exit.c',
    '../xmms/vis_host_lifecycle.c',
    '../xmms/vis_host_spawn.c',
    '../libxmms/trace.c',
    '../libxmms/configfile.c',
    '../libxmms/configupdate.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config + [
    '-DXMMS_VIS_BUILD_PATH="' + vis_binary + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-host-early-exit', test_runner,
  args: [tests_build_dir / 'test-vis-host-early-exit'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-vis-keep-awake',
  files(
    'test-vis-keep-awake.c',
    'vis-mock-service.c',
    '../vis/vis_keep_awake.c',
    '../vis/vis_keep_awake_dbus.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gio_dep],
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-vis-keep-awake', test_runner,
  args: [tests_build_dir / 'test-vis-keep-awake'],
  env: test_env, workdir: tests_build_dir, suite: ['integration'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-vis-window-keep-awake',
  files(
    'test-vis-window-keep-awake.c',
    'vis-mock-service.c',
    '../vis/vis_window.c',
    '../vis/vis_window_style.c',
    '../vis/vis_window_icon.c',
    '../vis/vis_gl.c',
    '../vis/vis_keep_awake.c',
    '../vis/vis_keep_awake_dbus.c',
    '../libxmms/trace.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gio_dep, epoxy_dep, x11_dep, m_deps],
  c_args: test_common_c_args + have_config,
  install: false,
  build_by_default: false,
)
test(
  'test-vis-window-keep-awake',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-vis-window-keep-awake'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe, mini_wm],
  timeout: test_timeout,
)

exe = executable(
  'test-vis-opengl',
  files(
    'test-vis-opengl.c',
    'test-vis-server.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DVIS_BINARY="' + vis_binary + '"',
    '-DVIS_OPENGL_MODULE="' + opengl_vis_module + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-opengl', test_runner,
  args: [
    '--require', opengl_vis_module,
    '--skip-message', 'test-vis-opengl: SKIP (EGL visualizer not built)',
    tests_build_dir / 'test-vis-opengl',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'],
  depends: [exe, xmms_vis] + test_depends_opengl_vis, timeout: test_timeout,
  is_parallel: false,
)

test(
  'test-vis-opengl-isolation', test_runner,
  args: [
    'sh',
    '-c',
    '''srcdir=$1
plugin=$2
! grep -R -E 'glX|GL/glx\\.h|X11/|Xlib\\.h|XF86VidMode|MESA_GLX_FX' "$srcdir/vis/plugins/opengl_spectrum" --include='*.c' --include='*.h' || exit 1
if [ -f "$plugin" ]; then
  nm -D --defined-only "$plugin" | grep -q ' get_vplugin_info$' || {
    echo "in-process OpenGL plugin is missing get_vplugin_info" >&2
    exit 1
  }
fi''',
    'test-vis-opengl-isolation', source_root, opengl_module,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'portability'],
  depends: test_depends_opengl, timeout: test_timeout,
)

if gl_dep.found()
  exe = executable(
    'test-opengl-resize',
    files(
      'test-opengl-resize.c',
      'test-x11-capture.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps + gl_test_deps + [gmodule_dep] + m_deps + [threads_dep],
    c_args: test_common_c_args + [
      '-DOPENGL_PLUGIN_PATH="' + opengl_module + '"',
    ],
    link_args: [
      '-Wl,--export-dynamic',
      '-Wl,--no-as-needed',
      '-L' + (build_root / 'libxmms'),
      '-lxmms',
    ],
    link_with: [libxmms, test_spawn_objects],
    install: false,
    build_by_default: false,
  )
  test(
    'test-opengl-resize', test_runner,
    args: [
      '--require', opengl_module,
      '--skip-message', 'test-opengl-resize: SKIP (in-process OpenGL plugin not built)',
      tests_build_dir / 'test-opengl-resize',
    ],
    env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'],
    depends: [exe] + test_depends_opengl, timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-opengl-resize', test_runner,
    args: ['--skip', 'test-opengl-resize: SKIP (GL library not available)'],
    env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'], timeout: test_timeout,
  )
endif

test(
  'test-opengl-quit', test_runner,
  args: [
    '--xvfb',
    '--require',
    opengl_module,
    '--skip-message',
    'test-opengl-quit: SKIP (in-process OpenGL plugin not built)',
    tests_source_dir / 'test-opengl-quit.sh',
    build_root,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'integration'],
  depends: [xmms_classic] + test_depends_opengl, timeout: test_timeout,
)

exe = executable(
  'test-christmas-tree-gltf',
  files(
    'test-christmas-tree-gltf.c',
    '../vis/plugins/christmas_santa_dj/gltf_loader.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../vis/plugins/christmas_santa_dj'),
    include_directories('../vis/plugins/christmas_santa_dj/third_party/cglm/include'),
    include_directories('../vis/plugins/christmas_santa_dj/third_party/cgltf'),
  ],
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + [
    '-DMODEL_PATH="' + (source_root / 'vis' / 'plugins' / 'christmas_santa_dj' / 'assets' / 'christmas_santa_dj.glb') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-christmas-tree-gltf', test_runner,
  args: [tests_build_dir / 'test-christmas-tree-gltf'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-christmas-tree-effects',
  files(
    'test-christmas-tree-effects.c',
    '../vis/plugins/christmas_santa_dj/gltf_loader.c',
    '../vis/plugins/christmas_santa_dj/audio_analysis.c',
    '../vis/plugins/christmas_santa_dj/scene_effects.c',
    '../vis/plugins/christmas_santa_dj/placeholder.c',
    '../vis/plugins/christmas_santa_dj/render_quality.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../vis/plugins/christmas_santa_dj'),
    include_directories('../vis/plugins/christmas_santa_dj/third_party/cglm/include'),
    include_directories('../vis/plugins/christmas_santa_dj/third_party/cgltf'),
  ],
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args + [
    '-DMODEL_PATH="' + (source_root / 'vis' / 'plugins' / 'christmas_santa_dj' / 'assets' / 'christmas_santa_dj.glb') + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-christmas-tree-effects', test_runner,
  args: [tests_build_dir / 'test-christmas-tree-effects'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-christmas-tree-audio',
  files(
    'test-christmas-tree-audio.c',
    '../vis/plugins/christmas_santa_dj/audio_analysis.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../vis/plugins/christmas_santa_dj'),
  ],
  dependencies: common_deps + m_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-christmas-tree-audio', test_runner,
  args: [tests_build_dir / 'test-christmas-tree-audio'],
  env: test_env, workdir: tests_build_dir, suite: ['unit'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-christmas-tree-fallback',
  files(
    'test-christmas-tree-fallback.c',
    '../vis/plugins/christmas_santa_dj/placeholder.c',
    '../vis/plugins/christmas_santa_dj/render_quality.c',
    '../vis/plugins/christmas_santa_dj/audio_analysis.c',
    '../libxmms/visclient.c',
  ),
  include_directories: test_include_dirs + [
    include_directories('../vis/plugins/christmas_santa_dj'),
  ],
  dependencies: common_deps + [gmodule_dep] + m_deps,
  c_args: test_common_c_args + [
    '-DVIS_CHRISTMAS_TREE_MODULE="' + santa_module + '"',
  ],
  link_args: [
    '-Wl,--push-state,--no-as-needed',
    '-lpangocairo-1.0',
    '-Wl,--pop-state',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-christmas-tree-fallback', test_runner,
  args: [
    '--require', santa_module,
    '--skip-message', 'test-christmas-tree-fallback: SKIP (Santa DJ visualizer not built)',
    tests_build_dir / 'test-christmas-tree-fallback',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'pixel'],
  depends: [exe] + test_depends_santa, timeout: test_timeout,
)

exe = executable(
  'test-vis-christmas-tree',
  files(
    'test-vis-christmas-tree.c',
    'test-vis-server.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
    '../libxmms/visclient.c',
    '../xmms/vis_host_plugins.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep, x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DBUILD_PLUGIN_DIR="' + build_root + '"',
    '-DPLUGIN_DIR="/nonexistent"',
    '-DVIS_BINARY="' + vis_binary + '"',
    '-DVIS_CHRISTMAS_TREE_MODULE="' + santa_module + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-christmas-tree',
  test_runner,
  args: test_timeout_long_args + [
    '--require',
    santa_module,
    '--skip-message',
    'test-vis-christmas-tree: SKIP (Santa DJ visualizer not built)',
    tests_build_dir / 'test-vis-christmas-tree',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['plugins', 'ui', 'pixel', 'integration'],
  depends: [exe, xmms_vis] + test_depends_santa,
  timeout: test_timeout_long,
  is_parallel: false,
)

exe = executable(
  'test-vis-christmas-tree-fallback',
  files(
    'test-vis-christmas-tree-fallback.c',
    'test-vis-server.c',
    'test-x11-capture.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DVIS_BINARY="' + vis_binary + '"',
    '-DVIS_CHRISTMAS_TREE_MODULE="' + santa_module + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-christmas-tree-fallback', test_runner,
  args: [
    '--require', santa_module,
    '--skip-message', 'test-vis-christmas-tree-fallback: SKIP (Santa DJ visualizer not built)',
    tests_build_dir / 'test-vis-christmas-tree-fallback',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'],
  depends: [exe, xmms_vis] + test_depends_santa, timeout: test_timeout,
  is_parallel: false,
)

test(
  'test-vis-christmas-tree-isolation', test_runner,
  args: [
    'sh',
    '-c',
    '''srcdir=$1
plugin=$2
! grep -R -E 'glX|GL/glx\\.h|X11/|Xlib\\.h|XF86VidMode|MESA_GLX_FX' --exclude-dir=third_party "$srcdir/vis/plugins/christmas_santa_dj" --include='*.c' --include='*.h' || exit 1
if [ -f "$plugin" ]; then
  if nm -D --undefined-only "$plugin" | grep -E ' (glX|XOpenDisplay|Xrm|XCreate)' >/dev/null; then
    echo "Santa DJ module references X11/GLX symbols" >&2
    exit 1
  fi
fi''',
    'test-vis-christmas-tree-isolation', source_root, santa_module,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'portability'],
  depends: test_depends_santa, timeout: test_timeout,
)

exe = executable(
  'test-vis-christmas-dialogs',
  files('test-vis-christmas-dialogs.c', '../libxmms/visclient.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  c_args: test_common_c_args + have_config + [
    '-DVIS_CHRISTMAS_TREE_MODULE="' + santa_module + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-christmas-dialogs', test_runner,
  args: [
    '--xvfb',
    '--require', santa_module,
    '--skip-message', 'test-vis-christmas-dialogs: SKIP (Santa DJ visualizer not built)',
    tests_build_dir / 'test-vis-christmas-dialogs',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui'],
  depends: [exe] + test_depends_santa, timeout: test_timeout,
)

exe = executable(
  'test-vis-app-icon',
  files(
    'test-vis-app-icon.c',
    'test-vis-server.c',
    '../libxmms/ctrlproto.c',
    '../libxmms/ctrlproto_v2.c',
    '../libxmms/ctrlproto_v2_client.c',
    '../libxmms/ctrlproto_v2_session.c',
    '../libxmms/ctrlproto_v2_reader.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [threads_dep] + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + have_config + [
    '-DVIS_BINARY="' + vis_binary + '"',
    '-DVIS_CHRISTMAS_TREE_MODULE="' + santa_module + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-vis-app-icon', test_runner,
  args: [
    '--require', santa_module,
    '--skip-message', 'test-vis-app-icon: SKIP (Santa DJ visualizer not built)',
    tests_build_dir / 'test-vis-app-icon',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'],
  depends: [exe, xmms_vis] + test_depends_santa, timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-app-icon',
  files('test-app-icon.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-app-icon', test_runner,
  args: [tests_build_dir / 'test-app-icon'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'pixel', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-golden-parity',
  files(
    'test-golden-parity.c',
    'test-golden-capture.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + [
    '-DXMMS_BINARY="' + xmms_binary + '"',
    '-DGOLDEN_BASELINE_DIR="' + baseline_dir + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-golden-parity',
  test_runner,
  args: test_timeout_long_args + [tests_build_dir / 'test-golden-parity'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['pixel', 'ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout_long,
  is_parallel: false,
)

exe = executable(
  'test-hidpi-startup',
  files(
    'test-hidpi-startup.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-hidpi-startup', test_runner,
  args: [tests_build_dir / 'test-hidpi-startup'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-skinnedwin-layout',
  files('test-skinnedwin-layout.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep, xext_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-skinnedwin-layout', test_runner,
  args: [tests_build_dir / 'test-skinnedwin-layout'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-dock-move',
  files('test-dock-move.c', '../xmms/dock.c', '../xmms/widget.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep, xext_dep],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-dock-move',
  test_runner,
  args: ['--xvfb', tests_build_dir / 'test-dock-move'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-resize-snap',
  files('test-resize-snap.c', '../xmms/resize_snap.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-resize-snap',
  test_runner,
  args: [tests_build_dir / 'test-resize-snap'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-dock-resnap',
  files(
    'test-dock-resnap.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-dock-resnap', test_runner,
  args: [tests_build_dir / 'test-dock-resnap'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-window-drag',
  files('test-window-drag.c', 'test-x11-capture.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-window-drag',
  test_runner,
  args: [tests_build_dir / 'test-window-drag'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-playlist-snap',
  files(
    'test-playlist-snap.c',
    'resize-snap-fixture.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-playlist-snap',
  test_runner,
  args: [
    '--xvfb',
    '--geometry',
    '1920x1600x24',
    tests_build_dir / 'test-playlist-snap',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)

if not get_option('coverviewerxp').disabled()
  cvr_snap_e2e_exe = executable(
    'test-coverviewerxp-snap',
    files(
      'test-coverviewerxp-snap.c',
      'resize-snap-fixture.c',
      'test-x11-capture.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    link_with: [test_spawn_objects],
    c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
    install: false,
    build_by_default: false,
  )
  cvr_snap_plugin_path = dev_plugin_dirs['General'] / 'libcoverviewerxp.so'
  test(
    'test-coverviewerxp-snap',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1920x1600x24',
      '--require',
      cvr_snap_plugin_path,
      '--skip-message',
      'test-coverviewerxp-snap: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-coverviewerxp-snap',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    depends: [cvr_snap_e2e_exe, xmms_classic, coverviewerxp_stage],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-coverviewerxp-snap-representative',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1920x1600x24',
      '--require',
      cvr_snap_plugin_path,
      '--skip-message',
      'test-coverviewerxp-snap-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-coverviewerxp-snap',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    depends: [cvr_snap_e2e_exe, xmms_classic, coverviewerxp_stage],
    timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-coverviewerxp-snap',
    test_runner,
    args: [
      '--skip',
      'test-coverviewerxp-snap: SKIP (coverviewerxp plugin not built)',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    timeout: test_timeout,
  )
  test(
    'test-coverviewerxp-snap-representative',
    test_runner,
    args: [
      '--skip',
      'test-coverviewerxp-snap-representative: SKIP (coverviewerxp plugin not built)',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    timeout: test_timeout,
  )
endif

exe = executable(
  'test-playlist-wheel',
  files(
    'test-playlist-wheel.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-playlist-wheel', test_runner,
  args: [tests_build_dir / 'test-playlist-wheel'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'pixel', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout, is_parallel: false,
)

if have_ffaudio
  exe = executable(
    'test-skin-paint',
    files(
      'test-skin-paint.c',
      'test-x11-capture.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep, xtst_deps, threads_dep] + m_deps,
    link_with: [libxmms, test_spawn_objects],
    c_args: test_common_c_args + have_config + [
      '-DXMMS_BINARY="' + xmms_binary + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-skin-paint',
    test_runner,
    args: [tests_build_dir / 'test-skin-paint'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'pixel', 'integration'],
    depends: [exe, xmms_classic, disk_writer_plugin, ffaudio_stage],
    timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-skin-paint',
    test_runner,
    args: ['--skip', 'test-skin-paint: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'pixel', 'integration'],
    timeout: test_timeout,
    is_parallel: false,
  )
endif

exe = executable(
  'test-jtf-search-ui',
  files('test-jtf-search-ui.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  link_with: [libxmms, test_spawn_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-jtf-search-ui',
  test_runner,
  args: [tests_build_dir / 'test-jtf-search-ui'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)
test(
  'test-jtf-search-ui-representative',
  test_runner,
  args: [tests_build_dir / 'test-jtf-search-ui'],
  env: test_ui_representative_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)

if not get_option('coverviewerxp').disabled()
  cvr_resize_e2e_exe = executable(
    'test-coverviewerxp-resize',
    files(
      'test-coverviewerxp-resize.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + xtst_deps,
    c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
    link_with: [libxmms, test_spawn_objects],
    install: false,
    build_by_default: false,
  )
  cvr_resize_plugin_path = dev_plugin_dirs['General'] / 'libcoverviewerxp.so'
  test(
    'test-coverviewerxp-resize',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1920x1200x24',
      '--require',
      cvr_resize_plugin_path,
      '--skip-message',
      'test-coverviewerxp-resize: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-coverviewerxp-resize',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    depends: [cvr_resize_e2e_exe, xmms_classic, coverviewerxp_stage],
    timeout: test_timeout,
    is_parallel: false,
  )
  test(
    'test-coverviewerxp-resize-representative',
    test_runner,
    args: [
      '--xvfb',
      '--geometry',
      '1920x1200x24',
      '--require',
      cvr_resize_plugin_path,
      '--skip-message',
      'test-coverviewerxp-resize-representative: SKIP (coverviewerxp plugin not built)',
      tests_build_dir / 'test-coverviewerxp-resize',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    depends: [cvr_resize_e2e_exe, xmms_classic, coverviewerxp_stage],
    timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-coverviewerxp-resize',
    test_runner,
    args: [
      '--skip',
      'test-coverviewerxp-resize: SKIP (coverviewerxp plugin not built)',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    timeout: test_timeout,
  )
  test(
    'test-coverviewerxp-resize-representative',
    test_runner,
    args: [
      '--skip',
      'test-coverviewerxp-resize-representative: SKIP (coverviewerxp plugin not built)',
    ],
    env: test_ui_representative_env,
    workdir: tests_build_dir,
    suite: ['ui', 'integration'],
    timeout: test_timeout,
  )
endif

exe = executable(
  'test-bitmap-font',
  files('test-bitmap-font.c', '../xmms/bitmapfont.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [zlib_dep, x11_dep] + m_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-bitmap-font', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-bitmap-font'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-playlist-font-scale',
  files(
    'test-playlist-font-scale.c',
    '../xmms/playlist_list.c',
    '../xmms/playlist.c',
    '../xmms/playlist_persist.c',
    '../xmms/playlist_load.c',
    '../xmms/playlist_import.c',
    '../xmms/playlist_dir.c',
    '../xmms/playlist_sort.c',
    '../xmms/playlist_playback.c',
    '../xmms/playlist_api.c',
    '../libxmms/work.c',
    '../libxmms/work_dialog.c',
    '../xmms/util_font.c',
    '../xmms/util_text.c',
    '../xmms/bitmapfont.c',
    '../libxmms/charset.c',
    '../xmms/util_config.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [zlib_dep, x11_dep] + m_deps,
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-playlist-font-scale', test_runner,
  args: [tests_build_dir / 'test-playlist-font-scale'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

# Popup, menu, and dialog tests.
exe = executable(
  'test-popup-position',
  files('test-popup-position.c', 'mini-wm.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep],
  c_args: test_common_c_args,
  link_with: [menu_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-popup-position', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-popup-position'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-menu-popup',
  files('test-menu-popup.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep],
  c_args: test_common_c_args,
  link_with: [menu_objects, menu_test_support],
  install: false,
  build_by_default: false,
)
test(
  'test-menu-popup', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-menu-popup'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-menu-flyout',
  files('test-menu-flyout.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep],
  c_args: test_common_c_args,
  link_with: [menu_objects, menu_test_support],
  install: false,
  build_by_default: false,
)
test(
  'test-menu-flyout', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-menu-flyout'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-menu-flyout-edge',
  files('test-menu-flyout-edge.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  c_args: test_common_c_args,
  link_with: [menu_objects, menu_test_support],
  install: false,
  build_by_default: false,
)
test(
  'test-menu-flyout-edge', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-menu-flyout-edge'],
  env: test_env, workdir: tests_build_dir, suite: ['ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-eq-presets-popup',
  files('test-eq-presets-popup.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-eq-presets-popup',
  test_runner,
  args: [tests_build_dir / 'test-eq-presets-popup'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['ui', 'integration'],
  depends: [exe, xmms_classic],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-popup-interaction',
  files(
    'test-popup-interaction.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-popup-interaction', test_runner,
  args: [tests_build_dir / 'test-popup-interaction'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'pixel', 'integration'],
  depends: [exe, mini_wm, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-save-dialog',
  files('test-save-dialog.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-save-dialog', test_runner,
  args: [tests_build_dir / 'test-save-dialog'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'integration'],
  depends: [exe, mini_wm, xmms_classic], timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-menu-declaration',
  files('test-menu-declaration.c', '../xmms/mainwin_menu_table.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-menu-declaration', test_runner,
  args: [tests_build_dir / 'test-menu-declaration'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-keyboard-shortcuts',
  files('test-keyboard-shortcuts.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps,
  link_with: libxmms,
  c_args: test_common_c_args + ['-DXMMS_BINARY="' + xmms_binary + '"'],
  install: false,
  build_by_default: false,
)
test(
  'test-keyboard-shortcuts', test_runner,
  args: ['--xvfb', tests_build_dir / 'test-keyboard-shortcuts'],
  env: test_env, workdir: tests_build_dir, suite: ['ui', 'integration'],
  depends: [exe, xmms_classic], timeout: test_timeout,
)

# Plugin discovery and audio tests.
exe = executable(
  'test-pluginenum',
  files('test-pluginenum.c', '../xmms/pluginenum.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  link_with: libxmms,
  c_args: test_common_c_args + ffs_args + [
    '-DBUILD_PLUGIN_DIR="' + test_plugins_dir + '"',
    '-DDEV_PLUGIN_DIR="' + (test_plugins_dir / 'plugins') + '"',
    '-DPLUGIN_DIR="/nonexistent"',
    '-DPLUGINSUBS="Output","Input"',
  ],
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-runner-env',
  test_runner,
  args: [tests_source_dir / 'test-runner-env.sh'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)

test(
  'test-runner-temp',
  test_runner,
  args: [tests_source_dir / 'test-runner-temp.sh'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'portability'],
  timeout: test_timeout,
)

test(
  'test-runner-xvfb',
  test_runner,
  args: [tests_source_dir / 'test-runner-xvfb.sh'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  timeout: test_timeout,
  is_parallel: false,
)

test(
  'test-runner-timeout',
  test_runner,
  args: [tests_source_dir / 'test-runner-timeout.sh'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-xvfb-lifecycle',
  files('test-xvfb-lifecycle.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + m_deps,
  link_with: [test_spawn_objects],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-xvfb-lifecycle',
  test_runner,
  args: [tests_build_dir / 'test-xvfb-lifecycle'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['integration', 'ui'],
  depends: [exe],
  timeout: test_timeout,
  is_parallel: false,
)

test(
  'test-pluginenum', test_runner,
  args: [tests_build_dir / 'test-pluginenum'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'unit', 'integration'],
  depends: [exe, test_plugins_layout], timeout: test_timeout,
)

exe = executable(
  'test-outputplugin',
  files('test-outputplugin.c', '../xmms/outputplugin.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + [
    '-DBUILD_PLUGIN_DIR="' + outputplugin_plugins_dir + '"',
    '-DDEV_PLUGIN_DIR="' + (outputplugin_plugins_dir / 'plugins') + '"',
    '-DPLUGIN_DIR="/nonexistent"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-outputplugin', test_runner,
  args: [tests_build_dir / 'test-outputplugin'],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'unit'],
  depends: [exe, outputplugin_plugins_layout], timeout: test_timeout,
)

exe = executable(
  'test-output-pacing',
  files('test-output-pacing.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + dl_deps,
  c_args: test_common_c_args,
  link_args: [
    '-Wl,--export-dynamic',
    '-Wl,--no-as-needed',
    '-L' + (build_root / 'libxmms'),
    '-lxmms',
  ],
  link_with: [libxmms],
  install: false,
  build_by_default: false,
)
test(
  'test-output-pacing', test_runner,
  args: [
    '--require',
    alsa_module,
    '--skip-message',
    'test-output-pacing: SKIP (ALSA output plugin not built)',
    tests_build_dir / 'test-output-pacing',
    alsa_module,
  ],
  env: test_env, workdir: tests_build_dir, suite: ['audio', 'plugins'],
  depends: [exe] + test_depends_alsa, timeout: test_timeout,
)

if alsa_dep.found()
  alsa_include = alsa_dep.partial_dependency(compile_args: true, includes: true)
  exe = executable(
    'test-alsa-volume',
    files(
      'test-alsa-volume.c',
      '../Output/alsa/mixer.c',
      '../Output/alsa/pcm.c',
      '../Output/core/output_core.c',
      '../Output/core/output_convert.c',
      '../Output/core/output_pump.c',
    ),
    include_directories: test_include_dirs + [include_directories('../Output/core')],
    dependencies: common_deps + [alsa_dep, threads_dep] + m_deps,
    c_args: test_common_c_args + ffs_args,
    link_args: gc_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-alsa-volume', test_runner,
    args: [tests_build_dir / 'test-alsa-volume'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_standard_suites + ['unit'],
    depends: [exe],
    timeout: test_timeout,
  )

  exe = executable(
    'test-alsa-mixer-probe',
    files('test-alsa-mixer-probe.c', '../Output/alsa/mixer.c'),
    include_directories: test_include_dirs,
    dependencies: common_deps + [alsa_include, threads_dep] + m_deps,
    c_args: test_common_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-alsa-mixer-probe', test_runner,
    args: [
      'sh',
      '-c',
      '''set -e
for path in /alsa-mixer-probe/missing-element /alsa-mixer-probe/reprobes-after-config-change /alsa-mixer-probe/keeps-hardware-volume /alsa-mixer-probe/falls-back-to-master
do
  "$1" -p "$path"
done''',
      'test-alsa-mixer-probe', tests_build_dir / 'test-alsa-mixer-probe',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_standard_suites + ['unit'],
    depends: [exe],
    timeout: test_timeout,
  )
else
  test(
    'test-alsa-volume', test_runner,
    args: ['--skip', 'test-alsa-volume: SKIP (ALSA development files not available)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_standard_suites + ['unit'],
    timeout: test_timeout,
  )
  test(
    'test-alsa-mixer-probe', test_runner,
    args: ['--skip', 'test-alsa-mixer-probe: SKIP (ALSA development files not available)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_standard_suites + ['unit'],
    timeout: test_timeout,
  )
endif

audio_fixture_sources = files(
  'audio-fixture.c',
  'audio-fixture-encode.c',
  'audio-fixture-decode.c',
  'audio-fixture-edit.c',
  'audio-fixture-apply.c',
)

exe = executable(
  'test-audio-library',
  files('test-audio-library.c', '../tools/bench-input-stubs.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep],
  link_with: [audio_library_lib, libxmms],
  export_dynamic: true,
  c_args: test_common_c_args + [
    '-DAUDIO_LIBRARY_FIXTURE_DIR="' + audio_library_fixture_dir + '"',
    '-DAUDIO_LIBRARY_REAL_PLUGIN_DIR="' + (build_root / 'plugins' / 'Input') + '"',
    '-DAUDIO_LIBRARY_BINARY="' + xmms_audio_library.full_path() + '"',
    '-DAUDIO_LIBRARY_HAVE_FFAUDIO=' + (have_ffaudio ? '1' : '0'),
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-audio-library',
  test_runner,
  args: [tests_build_dir / 'test-audio-library'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['unit'],
  depends: [exe, audio_library_fixture_stage] + (
    have_ffaudio ? [ffaudio_stage] : []
  ),
  timeout: test_timeout,
)

if have_ffaudio
  exe = executable(
    'test-ffaudio',
    files(
      'test-ffaudio.c',
      'test-ffaudio-edits.c',
      'test-ffaudio-flac.c',
      'test-ffaudio-fixture.c',
      'test-ffaudio-mp3.c',
      'test-ffaudio-vorbis.c',
      'test-ffaudio-opus.c',
      'test-ffaudio-opus-cases.c',
      'test-ffaudio-opus-effects.c',
      'test-ffaudio-wma.c',
      'test-ffaudio-wma-cases.c',
      'test-ffaudio-aac.c',
      'test-ffaudio-aac-cases.c',
      'test-ffaudio-wav.c',
      'test-ffaudio-replaygain.c',
      'test-ffaudio-replaygain-legacy.c',
      'test-ffaudio-eq.c',
      'test-ffaudio-eq-native.c',
      'test-ffaudio-eq-band.c',
      'test-ffaudio-config.c',
      'test-ffaudio-policy.c',
      'test-ffaudio-policy-coverage.c',
      'test-ffaudio-policy-expected.c',
      'test-ffaudio-policy-fixtures.c',
      'test-ffaudio-fixture-writers.c',
      'test-ffaudio-ape-fixture.c',
      'test-ffaudio-ape-formats.c',
      'test-ffaudio-ape.c',
      'test-ffaudio-formats.c',
      'test-ffaudio-seek.c',
      'test-ffaudio-output-eof.c',
      'input-harness.c',
      '../Input/ffaudio/config.c',
      '../Input/ffaudio/policy.c',
      '../Input/ffaudio/policy-ape.c',
      '../Input/ffaudio/policy-asf.c',
      '../Input/ffaudio/equalizer.c',
      '../xmms/input_eq_db.c',
      '../xmms/eq_gain.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [ffmpeg_input_dep, gmodule_dep] + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio',
    test_runner,
    args: [tests_build_dir / 'test-ffaudio'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'audio-output', 'integration'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
  exe = executable(
    'test-ffaudio-format-policy',
    files(
      'test-ffaudio-format-policy.c',
      'test-ffaudio-fixture.c',
      'test-ffaudio-policy.c',
      'test-ffaudio-policy-coverage.c',
      'test-ffaudio-policy-expected.c',
      'test-ffaudio-policy-fixtures.c',
      'test-ffaudio-fixture-writers.c',
      'test-ffaudio-ape-fixture.c',
      'test-ffaudio-ape-formats.c',
      'test-ffaudio-formats.c',
      '../Input/ffaudio/policy.c',
      '../Input/ffaudio/policy-ape.c',
      '../Input/ffaudio/policy-asf.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [ffmpeg_input_dep, gmodule_dep] + dl_deps + m_deps,
    link_with: libxmms,
    c_args: test_common_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-format-policy',
    test_runner,
    args: [tests_build_dir / 'test-ffaudio-format-policy'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    depends: [exe],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-format-policy',
    test_runner,
    args: [
      '--skip',
      'test-ffaudio-format-policy: SKIP (ffaudio plugin omitted)',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    timeout: test_timeout,
  )
  test(
    'test-ffaudio',
    test_runner,
    args: ['--skip', 'test-ffaudio: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'audio-output', 'integration'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-playlist',
    files(
      'test-ffaudio-playlist.c',
      'test-ffaudio-playlist-notify.c',
      'test-ffaudio-playlist-identity.c',
      'test-ffaudio-playlist-song-change.c',
      'test-ffaudio-playlist-eof.c',
      'test-ffaudio-playlist-import.c',
      'test-ffaudio-playlist-output.c',
      '../General/song_change/song_change_core.c',
      'test-ffaudio-fixture.c',
      'input-harness.c',
      '../xmms/input.c',
      '../xmms/output.c',
      '../xmms/vis_frame.c',
      '../xmms/vis_format.c',
      '../xmms/fft.c',
      '../xmms/mainwin_idle.c',
      '../xmms/playlist.c',
      '../xmms/playlist_persist.c',
      '../xmms/playlist_import.c',
      '../xmms/playlist_dir.c',
      '../xmms/playlist_sort.c',
      '../xmms/playlist_playback.c',
      '../xmms/playlist_api.c',
      '../xmms/playlist_notify.c',
      '../xmms/playlist_transition.c',
      '../xmms/playback_notify.c',
      '../libxmms/charset.c',
      '../xmms/instance_identity.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [x11_dep] + dl_deps + m_deps,
    link_with: [libxmms, xmms_trace],
    c_args: test_common_c_args + ffs_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    link_args: gc_args + [
      '-Wl,--export-dynamic-symbol=xmms_get_gentitle_format',
      '-Wl,--export-dynamic-symbol=playlist_notify_playback_identity',
      '-Wl,--export-dynamic-symbol=playlist_set_info_identity',
      '-Wl,--export-dynamic-symbol=util_dialog_keypress_cb',
      '-Wl,--export-dynamic-symbol=widget_connect_key',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-playlist',
    test_runner,
    args: [tests_build_dir / 'test-ffaudio-playlist'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'audio-output', 'integration'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-playlist',
    test_runner,
    args: ['--skip', 'test-ffaudio-playlist: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'audio-output', 'integration'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-bounded',
    files(
      'test-ffaudio-bounded.c',
      'test-ffaudio-fixture.c',
      'input-harness.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-bounded',
    test_runner,
    args: [tests_build_dir / 'test-ffaudio-bounded'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_full_suites + ['integration'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-bounded',
    test_runner,
    args: ['--skip', 'test-ffaudio-bounded: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_full_suites + ['integration'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-network',
    files(
      'test-ffaudio-network.c',
      'test-ffaudio-network-plugin.c',
      'test-ffaudio-network-save.c',
      'test-ffaudio-network-radio.c',
      'test-ffaudio-network-radio-plugin.c',
      'test-ffaudio-format-transition.c',
      'test-ffaudio-network-metadata.c',
      'test-ffaudio-network-reconnect.c',
      'test-ffaudio-network-tls.c',
      'test-ffaudio-network-stall.c',
      'ffaudio-http-fixture.c',
      'ffaudio-http-serve.c',
      'ffaudio-tls-fixture.c',
      'ffaudio-dns-fixture.c',
      'input-harness.c',
      '../Input/ffaudio/policy.c',
      '../Input/ffaudio/policy-ape.c',
      '../Input/ffaudio/policy-asf.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [ffmpeg_network_dep] + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-network',
    test_runner,
    args: [tests_build_dir / 'test-ffaudio-network'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-network',
    test_runner,
    args: ['--skip', 'test-ffaudio-network: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-variations',
    files(
      'test-ffaudio-variations.c',
      'test-ffaudio-fixture.c',
      'input-harness.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-variations',
    test_runner,
    args: ['--xvfb', tests_build_dir / 'test-ffaudio-variations'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'integration', 'ui'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-variations',
    test_runner,
    args: ['--skip', 'test-ffaudio-variations: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'integration', 'ui'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  audio_output_c_args = test_common_c_args + [
    '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
  ]
  exe = executable(
    'test-audio-output',
    files('test-audio-output.c', 'input-harness.c'),
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps,
    link_with: libxmms,
    export_dynamic: true,
    link_args: ['-Wl,--no-as-needed'],
    c_args: audio_output_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-output',
    test_runner,
    args: [tests_build_dir / 'test-audio-output'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-output', 'integration'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-audio-output',
    test_runner,
    args: ['--skip', 'test-audio-output: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-output', 'integration'],
    timeout: test_timeout,
  )
endif
if have_ffmpeg
  exe = executable(
    'test-audio-fixtures',
    files('test-audio-fixtures.c') + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + m_deps,
    c_args: test_common_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-fixtures',
    test_runner,
    args: [tests_build_dir / 'test-audio-fixtures'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'unit'],
    depends: [exe],
    timeout: test_timeout,
  )
else
  test(
    'test-audio-fixtures',
    test_runner,
    args: ['--skip', 'test-audio-fixtures: SKIP (FFmpeg unavailable)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'unit'],
    timeout: test_timeout,
  )
endif


vorbis_fileinfo_suites = audio_standard_suites + ['integration', 'ui']
if have_ffaudio and have_oggvorbis_comments
  exe = executable(
    'test-vorbis-fileinfo-async',
    files(
      'test-vorbis-fileinfo-async.c',
      'file-info-dialog-test.c',
      'input-harness.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-vorbis-fileinfo-async',
    test_runner,
    args: ['--xvfb', tests_build_dir / 'test-vorbis-fileinfo-async'],
    env: test_env,
    workdir: tests_build_dir,
    suite: vorbis_fileinfo_suites,
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  if have_ffaudio
    vorbis_fileinfo_skip = 'test-vorbis-fileinfo-async: SKIP (Vorbis editor unavailable)'
  else
    vorbis_fileinfo_skip = 'test-vorbis-fileinfo-async: SKIP (ffaudio plugin omitted)'
  endif
  test(
    'test-vorbis-fileinfo-async',
    test_runner,
    args: ['--skip', vorbis_fileinfo_skip],
    env: test_env,
    workdir: tests_build_dir,
    suite: vorbis_fileinfo_suites,
    timeout: test_timeout,
  )
endif

vorbis_comments_suites = audio_fast_suites + ['audio-corrupt', 'unit']
if have_oggvorbis_comments and have_ffmpeg
  exe = executable(
    'test-vorbis-comments',
    files('test-vorbis-comments.c', 'test-vorbis-probe.c') + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + m_deps + [
      vorbis_comments_dep,
      replaygain_tags_dep,
    ],
    link_with: libxmms,
    c_args: test_common_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-vorbis-comments',
    test_runner,
    args: [tests_build_dir / 'test-vorbis-comments'],
    env: test_env,
    workdir: tests_build_dir,
    suite: vorbis_comments_suites,
    depends: [exe],
    timeout: test_timeout,
  )
else
  if have_ffmpeg
    vorbis_comments_skip = 'test-vorbis-comments: SKIP (Vorbis comments unavailable)'
  else
    vorbis_comments_skip = 'test-vorbis-comments: SKIP (FFmpeg unavailable)'
  endif
  test(
    'test-vorbis-comments',
    test_runner,
    args: ['--skip', vorbis_comments_skip],
    env: test_env,
    workdir: tests_build_dir,
    suite: vorbis_comments_suites,
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-file-info',
    files(
      'test-ffaudio-file-info.c',
      'test-ffaudio-file-info-mp3.c',
      'test-ffaudio-file-info-ape.c',
      'test-ffaudio-wma-file-info.c',
      'test-ffaudio-fixture.c',
      'test-ffaudio-ape-fixture.c',
      'test-ffaudio-fixture-writers.c',
      'file-info-dialog-test.c',
      'input-harness.c',
      '../Input/file-info.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ] + (have_oggvorbis_comments ? ['-DHAVE_VORBIS_EDITOR=1'] : []),
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-file-info',
    test_runner,
    args: ['--xvfb', tests_build_dir / 'test-ffaudio-file-info'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-file-info',
    test_runner,
    args: ['--skip', 'test-ffaudio-file-info: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-configure',
    files('test-ffaudio-configure.c', 'input-harness.c'),
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps,
    link_with: libxmms,
    export_dynamic: true,
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-configure',
    test_runner,
    args: ['--xvfb', tests_build_dir / 'test-ffaudio-configure'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-configure',
    test_runner,
    args: ['--skip', 'test-ffaudio-configure: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    timeout: test_timeout,
  )
endif

if have_ffaudio
  exe = executable(
    'test-ffaudio-ownership',
    files(
      'test-ffaudio-ownership.c',
      'test-ffaudio-fixture.c',
      'input-harness.c',
      '../xmms/input.c',
      '../xmms/input_eq_db.c',
      '../xmms/eq_gain.c',
      '../xmms/vis_frame.c',
      '../xmms/vis_format.c',
      '../xmms/fft.c',
      '../xmms/pluginenum.c',
      '../Input/file-info.c',
      '../libxmms/charset.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + dl_deps + gmodule_dep + m_deps,
    link_with: [libxmms, xmms_trace],
    export_dynamic: true,
    c_args: test_common_c_args + ffs_args + [
      '-DFFAUDIO_MODULE="' + ffaudio_plugin.full_path() + '"',
      '-DPLUGIN_DIR="/nonexistent"',
      '-DDEV_PLUGIN_DIR="/nonexistent-dev"',
      '-DPLUGINSUBS="Output","Input"',
    ],
    link_args: gc_args + [
      '-Wl,--export-dynamic-symbol=xmms_get_gentitle_format',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-ffaudio-ownership',
    test_runner,
    args: ['--xvfb', tests_build_dir / 'test-ffaudio-ownership'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    depends: [exe, ffaudio_stage],
    timeout: test_timeout,
  )
else
  test(
    'test-ffaudio-ownership',
    test_runner,
    args: ['--skip', 'test-ffaudio-ownership: SKIP (ffaudio plugin omitted)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['integration', 'ui'],
    timeout: test_timeout,
  )
endif

if have_ffmpeg
  exe = executable(
    'test-audio-tags',
    files(
      'test-audio-tags.c',
      'test-audio-tags-asf.c',
      '../General/coverviewerxp/cvr_metadata.c',
      '../General/coverviewerxp/cvr_id3.c',
      '../General/coverviewerxp/cvr_ogg.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + audio_tags_dep + m_deps,
    c_args: test_common_c_args + [
      '-DBUILD_PLUGIN_DIR="' + build_root + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-tags', test_runner,
    args: [tests_build_dir / 'test-audio-tags'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'unit'],
    depends: [exe, audio_tags_provider], timeout: test_timeout,
  )
else
  test(
    'test-audio-tags', test_runner,
    args: ['--skip', 'test-audio-tags: SKIP (local tags provider unavailable)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['audio-corrupt', 'unit'],
    timeout: test_timeout,
  )
endif

if have_ffmpeg
  exe = executable(
    'test-audio-artwork',
    files(
      'test-audio-artwork.c',
      '../General/coverviewerxp/cvr_metadata.c',
      '../General/coverviewerxp/cvr_id3.c',
      '../General/coverviewerxp/cvr_ogg.c',
      '../General/coverviewerxp/cvr_covers.c',
    ),
    include_directories: test_include_dirs,
    dependencies: common_deps + audio_tags_dep + m_deps,
    c_args: test_common_c_args + have_config + [
      '-DBUILD_PLUGIN_DIR="' + build_root + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-artwork', test_runner,
    args: [tests_build_dir / 'test-audio-artwork'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['unit'],
    depends: [exe, audio_tags_provider], timeout: test_timeout,
  )
else
  test(
    'test-audio-artwork', test_runner,
    args: ['--skip', 'test-audio-artwork: SKIP (local audio artwork provider unavailable)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: audio_fast_suites + ['unit'],
    timeout: test_timeout,
  )
endif

foreach name : ['test-ffmpeg-probe', 'test-ffmpeg-decoder']
  probe_test = name == 'test-ffmpeg-probe'
  if have_ffmpeg
    probe_sources = files(name + '.c')
    if probe_test
      probe_sources += files(
        'test-ffmpeg-probe-bounds.c',
        '../Input/ffaudio/policy.c',
        '../Input/ffaudio/policy-ape.c',
        '../Input/ffaudio/policy-asf.c',
      )
    endif
    exe = executable(
      name,
      probe_sources + audio_fixture_sources,
      include_directories: test_include_dirs,
      dependencies: common_deps + [ffmpeg_input_dep] + m_deps,
      link_with: probe_test ? [libxmms] : [],
      c_args: test_common_c_args,
      install: false,
      build_by_default: false,
    )
    test(
      name,
      test_runner,
      args: [tests_build_dir / name],
      env: test_env,
      workdir: tests_build_dir,
      suite: audio_fast_suites + ['unit'],
      depends: [exe], timeout: test_timeout)
  else
    test(
      name,
      test_runner,
      args: ['--skip', name + ': SKIP (FFmpeg unavailable)'],
      env: test_env,
      workdir: tests_build_dir,
      suite: audio_fast_suites + ['unit'],
      timeout: test_timeout,
    )
  endif
endforeach

if have_ffmpeg
  exe = executable(
    'test-audio-stress',
    files(
      'test-audio-stress.c',
      '../Input/ffaudio/policy.c',
      '../Input/ffaudio/policy-ape.c',
      '../Input/ffaudio/policy-asf.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [ffmpeg_network_dep] + dl_deps + m_deps,
    link_with: libxmms,
    c_args: test_common_c_args,
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-stress',
    test_runner,
    args: [tests_build_dir / 'test-audio-stress'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    depends: [exe],
    timeout: test_timeout,
  )
else
  test(
    'test-audio-stress',
    test_runner,
    args: ['--skip', 'test-audio-stress: SKIP (FFmpeg unavailable)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    timeout: test_timeout,
  )
endif

if have_ffmpeg
  exe = executable(
    'test-audio-sanitizer',
    files(
      'test-audio-sanitizer.c',
      'ffaudio-http-fixture.c',
      'ffaudio-http-serve.c',
      'ffaudio-tls-fixture.c',
      'input-harness.c',
      '../Input/ffaudio/policy.c',
      '../Input/ffaudio/policy-ape.c',
      '../Input/ffaudio/policy-asf.c',
    ) + audio_fixture_sources,
    include_directories: test_include_dirs,
    dependencies: common_deps + [ffmpeg_network_dep] + dl_deps + m_deps,
    link_with: libxmms,
    export_dynamic: true,
    link_args: [
      '-Wl,--no-as-needed',
      '-Wl,--wrap=avio_alloc_context',
      '-Wl,--wrap=av_free',
    ],
    c_args: test_common_c_args + [
      '-DFFAUDIO_MODULE="' + (have_ffaudio ? ffaudio_plugin.full_path() : '') + '"',
    ],
    install: false,
    build_by_default: false,
  )
  test(
    'test-audio-sanitizer',
    test_runner,
    args: [tests_build_dir / 'test-audio-sanitizer'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    depends: [exe] + (have_ffaudio ? [ffaudio_stage] : []),
    timeout: test_timeout,
  )
else
  test(
    'test-audio-sanitizer',
    test_runner,
    args: ['--skip', 'test-audio-sanitizer: SKIP (FFmpeg unavailable)'],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['audio-stress'],
    timeout: test_timeout,
  )
endif

exe = executable(
  'test-input-plugin',
  files('test-input-plugin.c', 'input-harness.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + dl_deps,
  link_with: libxmms,
  export_dynamic: true,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-input-plugin', test_runner,
  args: [tests_build_dir / 'test-input-plugin'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_fast_suites + ['integration'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-input-eq-db',
  files(
    'test-input-eq-db.c',
    '../xmms/input_eq_db.c',
    '../xmms/eq_gain.c',
    'input-harness.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep] + dl_deps + m_deps,
  link_with: libxmms,
  export_dynamic: true,
  c_args: test_common_c_args + [
    '-DFIXTURE_EQ_MODULE="' + fixture_eq_plugin.full_path() + '"',
    '-DFIXTURE_EQ_LEGACY_MODULE="' + fixture_eq_legacy_plugin.full_path() + '"',
  ],
  install: false,
  build_by_default: false,
)
test(
  'test-input-eq-db',
  test_runner,
  args: [tests_build_dir / 'test-input-eq-db'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit', 'integration'],
  depends: [exe, fixture_eq_plugin, fixture_eq_legacy_plugin],
  timeout: test_timeout,
)

exe = executable(
  'test-id3-edit',
  files(
    'test-id3-edit.c',
    '../Input/id3-edit.c',
    '../Input/id3v2-write.c',
  ),
  include_directories: test_include_dirs,
  dependencies: [glib_dep],
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-id3-edit',
  test_runner,
  args: [tests_build_dir / 'test-id3-edit'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-hidpi-scale',
  files('test-hidpi-scale.c', '../xmms/util_scale.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep],
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-hidpi-scale', test_runner,
  args: [tests_build_dir / 'test-hidpi-scale'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-charset-repair',
  files('test-charset-repair.c', '../libxmms/charset.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-charset-repair', test_runner,
  args: [tests_build_dir / 'test-charset-repair'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-playlist-model',
  files(
    'test-playlist-model.c',
    'test-playlist-import.c',
    'test-playlist-import-anchor.c',
    'test-playlist-import-deferred.c',
    'test-playlist-import-search.c',
    'test-playlist-work.c',
    'test-playlist-persist.c',
    'test-playlist-notify.c',
    'test-playlist-notify-state.c',
    'test-playlist-notify-common.c',
    'test-playlist-notify-late.c',
    'test-playlist-identity-callbacks.c',
    '../xmms/playlist.c',
    '../xmms/urldecode.c',
    '../xmms/playlist_persist.c',
    '../xmms/playlist_load.c',
    '../xmms/playlist_import.c',
    '../xmms/playlist_dir.c',
    '../xmms/playlist_sort.c',
    '../xmms/playlist_playback.c',
    '../xmms/playlist_api.c',
    '../xmms/playlist_notify.c',
    '../xmms/playlist_transition.c',
    '../xmms/playback_notify.c',
    '../xmms/jtf_search.c',
    '../xmms/jtf_prepare.c',
    '../libxmms/charset.c',
    '../libxmms/work.c',
    '../libxmms/work_dialog.c',
    '../xmms/util_config.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + ffs_args + ['-DXMMS_PLAYLIST_PERSIST_TEST_HOOK'],
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-playlist-model', test_runner,
  args: [tests_build_dir / 'test-playlist-model'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_fast_suites + ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-playlist-identity',
  files(
    'test-playlist-identity.c',
    '../xmms/playlist.c',
    '../xmms/playlist_persist.c',
    '../xmms/playlist_load.c',
    '../xmms/playlist_import.c',
    '../xmms/playlist_dir.c',
    '../xmms/playlist_sort.c',
    '../xmms/playlist_playback.c',
    '../xmms/playlist_api.c',
    '../libxmms/charset.c',
    '../libxmms/work.c',
    '../libxmms/work_dialog.c',
    '../xmms/util_config.c',
    '../xmms/instance_identity.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-playlist-identity',
  test_runner,
  args: [tests_build_dir / 'test-playlist-identity'],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-text-filter',
  files('test-text-filter.c', '../xmms/util_text.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-text-filter', test_runner,
  args: [tests_build_dir / 'test-text-filter'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-jtf-search',
  files(
    'test-jtf-search.c',
    '../xmms/jtf_search.c',
    '../xmms/jtf_prepare.c',
    '../xmms/jtf_result_model.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-jtf-search', test_runner,
  args: [tests_build_dir / 'test-jtf-search'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-ctrlproto',
  files(
    'test-ctrlproto.c',
    'test-ctrlproto-wire.c',
    'test-ctrlproto-v2.c',
    'test-ctrlproto-v2-client.c',
    'test-ctrlproto-v2-stash.c',
    'test-ctrlproto-v2-subscription.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args + have_config,
  link_with: [test_ctrlproto_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-ctrlproto', test_runner,
  args: [tests_build_dir / 'test-ctrlproto'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'smoke'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-disk-writer-naming',
  files('test-disk-writer-naming.c', '../Output/disk_writer/disk_writer_naming.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-disk-writer-naming', test_runner,
  args: [tests_build_dir / 'test-disk-writer-naming'],
  env: test_env,
  workdir: tests_build_dir,
  suite: audio_standard_suites + ['unit'],
  depends: [exe],
  timeout: test_timeout,
)

exe = executable(
  'test-vis-redraw',
  files(
    'test-vis-redraw.c',
    '../xmms/vis.c',
    '../libxmms/trace.c',
    '../xmms/svis.c',
    '../xmms/widget.c',
    '../xmms/visualization.c',
    '../xmms/vis_frame.c',
    '../xmms/vis_format.c',
    '../xmms/fft.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep, threads_dep] + m_deps,
  c_args: test_common_c_args + ffs_args,
  link_args: gc_args,
  install: false,
  build_by_default: false,
)
test(
  'test-vis-redraw', test_runner,
  args: [tests_build_dir / 'test-vis-redraw'],
  env: test_env, workdir: tests_build_dir, suite: ['unit', 'ui'], depends: [exe], timeout: test_timeout,
)

exe = executable(
  'test-plugin-config-saves',
  files('test-plugin-config-saves.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep] + dl_deps,
  link_with: libxmms,
  export_dynamic: true,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
test(
  'test-plugin-config-saves',
  test_runner,
  args: [
    '--xvfb',
    tests_build_dir / 'test-plugin-config-saves',
    dev_plugin_dirs['Output'] / 'libdisk_writer.so',
    dev_plugin_dirs['Effect'] / 'libecho.so',
    dev_plugin_dirs['Effect'] / 'libstereo.so',
    dev_plugin_dirs['Visualization'] / 'libbscope.so',
  ],
  env: test_env,
  workdir: tests_build_dir,
  suite: ['plugins', 'ui'],
  depends: [exe, disk_writer_stage, echo_stage, stereo_stage, blur_scope_stage],
  timeout: test_timeout,
  is_parallel: false,
)

exe = executable(
  'test-plugin-config-saves-optional',
  files('test-plugin-config-saves-optional.c'),
  include_directories: test_include_dirs,
  dependencies: common_deps + [gmodule_dep] + dl_deps,
  link_with: libxmms,
  export_dynamic: true,
  c_args: test_common_c_args,
  install: false,
  build_by_default: false,
)
if have_alsa
  test(
    'test-plugin-config-saves-alsa',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      alsa_module,
      '--skip-message',
      'test-plugin-config-saves-alsa: SKIP (ALSA output plugin not built)',
      tests_build_dir / 'test-plugin-config-saves-optional',
      'alsa',
      alsa_module,
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['plugins', 'ui'],
    depends: [exe] + test_depends_alsa,
    timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-plugin-config-saves-alsa',
    test_runner,
    args: [
      '--skip',
      'test-plugin-config-saves-alsa: SKIP (ALSA output plugin not built)',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['plugins', 'ui'],
    timeout: test_timeout,
  )
endif
if have_opengl
  test(
    'test-plugin-config-saves-opengl',
    test_runner,
    args: [
      '--xvfb',
      '--require',
      opengl_module,
      '--skip-message',
      'test-plugin-config-saves-opengl: SKIP (in-process OpenGL plugin not built)',
      tests_build_dir / 'test-plugin-config-saves-optional',
      'opengl',
      opengl_module,
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['plugins', 'ui'],
    depends: [exe] + test_depends_opengl,
    timeout: test_timeout,
    is_parallel: false,
  )
else
  test(
    'test-plugin-config-saves-opengl',
    test_runner,
    args: [
      '--skip',
      'test-plugin-config-saves-opengl: SKIP (in-process OpenGL plugin not built)',
    ],
    env: test_env,
    workdir: tests_build_dir,
    suite: ['plugins', 'ui'],
    timeout: test_timeout,
  )
endif

exe = executable(
  'test-blur-scope-render',
  files(
    'test-blur-scope-render.c',
    'test-x11-capture.c',
  ),
  include_directories: test_include_dirs,
  dependencies: common_deps + [x11_dep] + xtst_deps + [gmodule_dep] + m_deps + [threads_dep],
  c_args: test_common_c_args + [
    '-DBLUR_SCOPE_PLUGIN_PATH="' + blur_scope_module + '"',
  ],
  link_args: [
    '-Wl,--export-dynamic',
    '-Wl,--no-as-needed',
    '-L' + (build_root / 'libxmms'),
    '-lxmms',
  ],
  link_with: [libxmms, test_spawn_objects],
  install: false,
  build_by_default: false,
)
test(
  'test-blur-scope-render', test_runner,
  args: [
    '--require', blur_scope_module,
    '--skip-message', 'test-blur-scope-render: SKIP (blur scope plugin not built)',
    tests_build_dir / 'test-blur-scope-render',
  ],
  env: test_env, workdir: tests_build_dir, suite: ['plugins', 'ui', 'pixel'],
  depends: [exe, blur_scope_stage], timeout: test_timeout,
  is_parallel: false,
)
