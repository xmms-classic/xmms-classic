srcdir ?= .
top_srcdir ?= ..
top_builddir ?= $(top_srcdir)

export GTK_A11Y ?= none

CPPFLAGS += -I$(top_builddir) -I$(top_builddir)/xmms -I$(top_srcdir) -I$(top_srcdir)/libxmms -I$(top_srcdir)/xmms -I$(top_srcdir)/prefs
gtk_cflags := $(shell pkg-config --cflags gtk4)
gtk_libs := $(shell pkg-config --libs gtk4)
override CFLAGS += $(gtk_cflags)
LDLIBS += $(gtk_libs)

# The inventory is the single source of truth for `make test-local`
# (tools/dev-container.sh): requested names are resolved against
# $(check_prereqs), and the smoke suite is the short documented default.
check_prereqs := test-bare-launch test-xentry test-coverviewerxp test-util-header test-xmms-paths test-xmms-paths-portable test-output-core test-output-drain test-output-convert test-filebrowser test-font-load test-equalizer-presets test-eq-preset-incomplete test-eq-winamp-defaults test-eq-preset-groups test-eq-preset-helpers test-equalizer-window test-eq-state test-skinnedwin-chrome test-prefplugin test-prefplugin-vis-client test-prefplugin-poll test-prefplugin-buttons test-prefsclient test-prefs-config test-prefs-launch test-prefs-isolation test-eq-presets-isolation test-ctrlserver test-ctrlserver-vis test-ctrlserver-registry test-vis-frame test-ctrlsocket-address test-visclient test-vis-host-plugin test-vis-host-plugins test-vis-host-plugins-empty test-vis-host-lifecycle test-vis-host-restore test-vis-launch test-vis-host-toggle test-vis-host-early-exit test-vis-keep-awake test-vis-opengl test-vis-opengl-isolation test-opengl-resize test-opengl-quit test-christmas-tree-gltf test-christmas-tree-effects test-christmas-tree-audio test-christmas-tree-fallback test-vis-christmas-tree test-vis-christmas-tree-fallback test-vis-christmas-tree-isolation test-vis-christmas-dialogs test-vis-app-icon test-bitmap-font test-playlist-font-scale test-popup-position test-popup-interaction test-save-dialog test-menu-popup test-menu-flyout test-menu-flyout-edge test-menu-declaration test-keyboard-shortcuts test-pluginenum test-outputplugin test-output-pacing test-alsa-volume test-alsa-mixer-probe test-ffmpeg-probe test-ffmpeg-decoder test-aac test-codec-file-info test-input-plugin test-mpg123-file-duration test-mpg123-fileinfo test-mpg123-stream-position test-hidpi-scale test-hidpi-startup test-dock-resnap test-playlist-wheel test-skinnedwin-layout test-app-icon test-golden-parity test-charset-repair test-playlist-model test-text-filter test-jtf-search test-ctrlproto test-disk-writer-naming test-vis-redraw test-blur-scope-render test-c-lint test-comment-guard test-hook-no-build test-dev-just test-dev-scheduler test-file-length-guard test-intl-generated-sources test-package-commands test-package-recipes test-plugin-linkage test-release-tools test-source-archive test-inventory test-abi-compat test-pixel-baselines test-diagnostics test-verification-gates test-dual-ci test-build-parity test-quality-tools test-audio-tags test-audio-artwork test-ffaudio

# Smoke suite for `make test-local` with no TESTS: fast, headless, no
# fixture plugins, no golden baselines — a change-sanity check, not the
# full suite (tests needing the ALSA plugin or visualizer modules are
# deliberately left out; run them by name).
smoke_tests := test-xentry test-util-header test-xmms-paths test-charset-repair \
	test-ctrlproto test-ctrlsocket-address test-text-filter test-jtf-search \
	test-eq-state test-vis-frame

.PHONY: check clean inventory inventory-smoke test-coverviewerxp test-bare-launch test-c-lint test-comment-guard test-hook-no-build test-dev-just test-dev-scheduler test-file-length-guard test-intl-generated-sources test-package-commands test-package-recipes test-plugin-linkage test-release-tools test-source-archive test-xmms-paths test-xmms-paths-portable test-prefplugin test-prefplugin-buttons test-prefplugin-poll test-prefsclient test-prefs-config test-prefs-launch test-prefs-isolation test-visclient test-vis-launch test-vis-opengl test-vis-opengl-isolation test-opengl-resize test-opengl-quit test-christmas-tree-gltf test-christmas-tree-effects test-christmas-tree-audio test-christmas-tree-fallback test-vis-christmas-tree test-vis-christmas-tree-fallback test-vis-christmas-tree-isolation test-vis-christmas-dialogs test-vis-app-icon test-eq-presets-isolation test-eq-preset-incomplete test-vis-redraw test-blur-scope-render test-menu-declaration test-vis-host-plugin test-vis-host-plugins test-vis-host-plugins-empty test-prefplugin-vis-client test-vis-host-lifecycle test-vis-host-restore test-vis-host-toggle test-vis-host-early-exit test-vis-keep-awake test-inventory test-abi-compat test-pixel-baselines test-diagnostics test-verification-gates test-dual-ci test-build-parity test-quality-tools test-audio-artwork

check: $(check_prereqs)
	./test-xentry
	./test-util-header
	./test-coverviewerxp
	./test-xmms-paths
	./test-xmms-paths-portable
	./test-output-core
	./test-output-drain
	./test-output-convert
	./test-filebrowser
	./test-font-load
	./test-equalizer-presets
	./test-eq-preset-incomplete
	./test-eq-winamp-defaults
	./test-eq-preset-groups
	./test-eq-preset-helpers
	./test-equalizer-window
	./test-eq-state
	./test-prefplugin
	./test-prefplugin-vis-client
	./test-prefplugin-poll
	./test-prefplugin-buttons
	./test-prefsclient
	./test-prefs-config
	./test-prefs-launch
	./test-bitmap-font
	./test-playlist-font-scale
	./test-popup-position
	./test-popup-interaction
	./test-save-dialog
	./test-menu-popup
	./test-menu-flyout
	./test-menu-flyout-edge
	./test-menu-declaration
	./test-keyboard-shortcuts
	./test-pluginenum
	./test-outputplugin
	@if [ -f "$(top_builddir)/Output/alsa/.libs/libALSA.so" ]; then \
		./test-output-pacing "$(top_builddir)/Output/alsa/.libs/libALSA.so"; \
	else \
		echo "test-output-pacing: SKIP (ALSA output plugin not built)"; \
	fi
	./test-alsa-volume
	./test-alsa-mixer-probe -p /alsa-mixer-probe/missing-element
	./test-alsa-mixer-probe -p /alsa-mixer-probe/reprobes-after-config-change
	./test-alsa-mixer-probe -p /alsa-mixer-probe/keeps-hardware-volume
	./test-alsa-mixer-probe -p /alsa-mixer-probe/falls-back-to-master
	./test-input-plugin
	./test-ffmpeg-probe
	./test-ffmpeg-decoder
	./test-aac
	./test-codec-file-info
	./test-audio-tags
	./test-audio-artwork
	./test-ffaudio
	./test-mpg123-file-duration
	./test-mpg123-fileinfo
	./test-mpg123-stream-position
	./test-hidpi-scale
	./test-hidpi-startup
	./test-dock-resnap
	./test-playlist-wheel
	./test-skinnedwin-layout
	./test-app-icon
	./test-golden-parity
	./test-charset-repair
	./test-playlist-model
	./test-text-filter
	./test-jtf-search
	./test-ctrlproto
	./test-ctrlsocket-address
	./test-ctrlserver
	./test-ctrlserver-vis
	./test-ctrlserver-registry
	./test-vis-frame
	./test-visclient
	./test-vis-host-plugin
	./test-vis-host-plugins
	./test-vis-host-plugins-empty
	./test-vis-host-lifecycle
	./test-vis-host-restore
	./test-vis-launch
	./test-vis-host-toggle
	./test-vis-host-early-exit
	./test-vis-keep-awake
	@if [ -f "$(top_builddir)/vis/plugins/opengl_spectrum/.libs/libopengl_spectrum_vis.so" ]; then \
		./test-vis-opengl; \
	else \
		echo "test-vis-opengl: SKIP (EGL visualizer not built)"; \
	fi
	./test-christmas-tree-gltf
	./test-christmas-tree-effects
	./test-christmas-tree-audio
	@if [ -f "$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so" ]; then \
		./test-christmas-tree-fallback; \
	else \
		echo "test-christmas-tree-fallback: SKIP (Santa DJ visualizer not built)"; \
	fi
	@if [ -f "$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so" ]; then \
		./test-vis-christmas-tree; \
		./test-vis-christmas-tree-fallback; \
		./test-vis-christmas-dialogs; \
		./test-vis-app-icon; \
	else \
		echo "test-vis-christmas-tree: SKIP (Santa DJ visualizer not built)"; \
		echo "test-vis-christmas-tree-fallback: SKIP (Santa DJ visualizer not built)"; \
		echo "test-vis-christmas-dialogs: SKIP (Santa DJ visualizer not built)"; \
		echo "test-vis-app-icon: SKIP (Santa DJ visualizer not built)"; \
	fi
	@if [ -f "$(top_builddir)/Visualization/opengl_spectrum/.libs/libogl_spectrum.so" ]; then \
		./test-opengl-resize; \
	else \
		echo "test-opengl-resize: SKIP (in-process OpenGL plugin not built)"; \
	fi
	./test-disk-writer-naming
	./test-vis-redraw
	@if [ -f "$(top_builddir)/Visualization/blur_scope/.libs/libbscope.so" ]; then \
		./test-blur-scope-render; \
	else \
		echo "test-blur-scope-render: SKIP (blur scope plugin not built)"; \
	fi

# For tools/dev-container.sh, not for humans: echo the inventory lists.
inventory:
	@echo $(check_prereqs)

inventory-smoke:
	@echo $(smoke_tests)

test-coverviewerxp: override CPPFLAGS += -DHAVE_CONFIG_H -DDATA_DIR=\"/fallback/data\" -DXMMS_SOURCE_DIR=\"/fallback/source\" -DBUILD_PLUGIN_DIR=\"$(abspath $(top_builddir))\"
test-coverviewerxp: $(srcdir)/test-coverviewerxp.c $(top_srcdir)/General/coverviewerxp/cvr_lrc.c $(top_srcdir)/General/coverviewerxp/cvr_lrc.h $(top_srcdir)/General/coverviewerxp/cvr_paths.c $(top_srcdir)/General/coverviewerxp/cvr_paths.h $(top_srcdir)/General/coverviewerxp/cvr_config.c $(top_srcdir)/General/coverviewerxp/cvr_config.h $(top_srcdir)/General/coverviewerxp/cvr_metadata.c $(top_srcdir)/General/coverviewerxp/cvr_metadata.h $(top_srcdir)/General/coverviewerxp/cvr_id3.c $(top_srcdir)/General/coverviewerxp/cvr_ogg.c $(top_srcdir)/General/coverviewerxp/cvr_covers.c $(top_srcdir)/General/coverviewerxp/cvr_covers.h $(top_srcdir)/General/coverviewerxp/cvr_cover_ops.c $(top_srcdir)/Input/audio-tags.c $(top_srcdir)/Input/audio-tags.h $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/configfile.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-coverviewerxp.c $(top_srcdir)/General/coverviewerxp/cvr_lrc.c $(top_srcdir)/General/coverviewerxp/cvr_paths.c $(top_srcdir)/General/coverviewerxp/cvr_config.c $(top_srcdir)/General/coverviewerxp/cvr_metadata.c $(top_srcdir)/General/coverviewerxp/cvr_id3.c $(top_srcdir)/General/coverviewerxp/cvr_ogg.c $(top_srcdir)/General/coverviewerxp/cvr_covers.c $(top_srcdir)/General/coverviewerxp/cvr_cover_ops.c $(top_srcdir)/Input/audio-tags.c $(top_srcdir)/libxmms/configfile.c $(LDLIBS) -lm -lgmodule-2.0

test-xentry: $(srcdir)/test-xentry.c $(top_srcdir)/libxmms/xentry.c $(top_srcdir)/libxmms/xentry.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-xentry.c $(top_srcdir)/libxmms/xentry.c $(LDLIBS)

test-util-header: $(srcdir)/test-util-header.c $(top_srcdir)/xmms/util.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-util-header.c $(LDLIBS)

test-xmms-paths: $(srcdir)/test-xmms-paths.c $(top_srcdir)/libxmms/xmms_paths.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-xmms-paths.c $(LDLIBS)

test-xmms-paths-portable: $(srcdir)/test-xmms-paths-portable.c $(top_srcdir)/libxmms/xmms_paths.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-xmms-paths-portable.c $(LDLIBS)

test-filebrowser: $(srcdir)/test-filebrowser.c $(top_srcdir)/xmms/util_filebrowser.c $(top_srcdir)/xmms/util_addurl.c $(top_srcdir)/xmms/util_filebrowser.h $(top_srcdir)/xmms/util_addurl.h $(top_srcdir)/xmms/util.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-filebrowser.c $(top_srcdir)/xmms/util_filebrowser.c $(top_srcdir)/xmms/util_addurl.c $(LDLIBS)

test-font-load: $(srcdir)/test-font-load.c $(top_srcdir)/xmms/util_font.c $(top_srcdir)/xmms/util_font.h $(top_srcdir)/xmms/util.h $(top_srcdir)/xmms/bitmapfont.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-font-load.c $(top_srcdir)/xmms/util_font.c $(top_srcdir)/xmms/bitmapfont.c $(LDLIBS) -lX11 -lz -lm

eq_tests := test-equalizer-presets test-eq-winamp-defaults test-eq-preset-groups \
	test-eq-preset-helpers test-eq-preset-incomplete
eq_objects := eq_presets.o eq_presets_group.o eq_presets_winamp.o configfile.o
menu_tests := test-popup-position test-menu-popup test-menu-flyout test-menu-flyout-edge
menu_objects := util_menu.o flyout_menu.o flyout_menu_nav.o widget.o
shared_objects := $(eq_objects) $(menu_objects) prefplugin.o

$(filter-out configfile.o prefplugin.o,$(shared_objects)): %.o: $(top_srcdir)/xmms/%.c
configfile.o: $(top_srcdir)/libxmms/configfile.c
prefplugin.o: $(top_srcdir)/prefs/prefplugin.c
$(shared_objects): $(srcdir)/Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $(filter %.c,$^)

-include $(shared_objects:.o=.d)

$(eq_tests): %: $(srcdir)/%.c $(top_srcdir)/xmms/eq_presets.h $(eq_objects)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(eq_objects) $(LDLIBS)

test-equalizer-window: override CFLAGS += -ffunction-sections -fdata-sections
test-equalizer-window: LDFLAGS += -Wl,--gc-sections
test-equalizer-window: $(srcdir)/test-equalizer-window.c $(top_srcdir)/xmms/equalizer_window.c $(top_srcdir)/xmms/equalizer_internal.h $(top_srcdir)/xmms/eq_slider.c $(top_srcdir)/xmms/eq_state.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-equalizer-window.c $(top_srcdir)/xmms/eq_slider.c $(top_srcdir)/xmms/eq_state.c $(LDLIBS) -lm -lX11

test-eq-state: $(srcdir)/test-eq-state.c $(top_srcdir)/xmms/eq_state.c $(top_srcdir)/xmms/eq_state.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-eq-state.c $(top_srcdir)/xmms/eq_state.c $(LDLIBS) -lm

test-skinnedwin-chrome: $(srcdir)/test-skinnedwin-chrome.c $(top_srcdir)/xmms/skinnedwin_chrome.c $(top_srcdir)/xmms/skinnedwin_chrome.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-skinnedwin-chrome.c $(top_srcdir)/xmms/skinnedwin_chrome.c $(LDLIBS)

pref_tests := test-prefplugin test-prefplugin-vis-client test-prefplugin-poll test-prefplugin-buttons
test-prefplugin-vis-client: $(top_srcdir)/prefs/prefs_vis.c $(top_srcdir)/prefs/prefs_vis.h
$(pref_tests): %: $(srcdir)/%.c $(top_srcdir)/prefs/prefplugin.h prefplugin.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) prefplugin.o $(LDLIBS)

test-prefsclient: override CPPFLAGS += -DHAVE_CONFIG_H
test-prefsclient: $(srcdir)/test-prefsclient.c $(top_srcdir)/prefs/prefs_client.c $(top_srcdir)/prefs/prefs_client.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-prefsclient.c $(top_srcdir)/prefs/prefs_client.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c $(LDLIBS) -pthread -lm

test-prefs-config: override CPPFLAGS += -DHAVE_CONFIG_H
test-prefs-config: $(srcdir)/test-prefs-config.c $(top_srcdir)/xmms/prefs_config.c $(top_srcdir)/xmms/prefs_config.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-prefs-config.c $(top_srcdir)/xmms/prefs_config.c $(LDLIBS) -lm

test-prefs-launch: override CPPFLAGS += -DHAVE_CONFIG_H
test-prefs-launch: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\" -DPREFS_BINARY=\"$(top_builddir)/prefs/xmms-prefs\"
test-prefs-launch: $(srcdir)/test-prefs-launch.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/xmms/xmms-classic $(top_builddir)/prefs/xmms-prefs $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-prefs-launch.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c $(LDLIBS) -lX11 -lXtst -pthread -lm

test-prefs-isolation:
	@! grep -R -E 'xmms_cfg_|configfile\.h|fopen\(|g_file_set_contents' $(top_srcdir)/prefs --include='*.c' --include='*.h'
	@! grep -R -E '#include.*"(xmms\.h|main\.h|prefs_config\.h)"' $(top_srcdir)/prefs --include='*.c' --include='*.h'

$(top_builddir)/tests/fixture-vis-client.so: $(srcdir)/fixture-vis-client.c $(top_srcdir)/libxmms/visclient.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $(srcdir)/fixture-vis-client.c $(LDLIBS)

$(top_builddir)/tests/fixture-vis-client-invalid.so: $(srcdir)/fixture-vis-client-invalid.c $(top_srcdir)/libxmms/visclient.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $(srcdir)/fixture-vis-client-invalid.c $(LDLIBS)

$(top_builddir)/tests/fixture-vis-client-nosym.so: $(srcdir)/fixture-vis-client-nosym.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $(srcdir)/fixture-vis-client-nosym.c $(LDLIBS)

test-vis-host-plugin: override CPPFLAGS += -DHAVE_CONFIG_H
test-vis-host-plugin: override CFLAGS += -DVIS_FIXTURE=\"$(top_builddir)/tests/fixture-vis-client.so\" -DVIS_INVALID_FIXTURE=\"$(top_builddir)/tests/fixture-vis-client-invalid.so\" -DVIS_NOSYM_FIXTURE=\"$(top_builddir)/tests/fixture-vis-client-nosym.so\"
test-vis-host-plugin: $(srcdir)/test-vis-host-plugin.c $(top_srcdir)/vis/vis_host.c $(top_srcdir)/vis/vis_host.h $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/libxmms/visclient.h $(top_builddir)/tests/fixture-vis-client.so $(top_builddir)/tests/fixture-vis-client-invalid.so $(top_builddir)/tests/fixture-vis-client-nosym.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-plugin.c $(top_srcdir)/vis/vis_host.c $(top_srcdir)/libxmms/visclient.c $(LDLIBS) -lgmodule-2.0

# The player core's vis host plugin registry scan (xmms-classic-ji4.1):
# fixture modules laid out in the profile development root under
# plugins/VisClient, in the legacy build tree under vis/plugins/<plugin>/.libs,
# in a second installation, and in the scratch home's VisClient directory.
vis-scan-plugins/home/.libs/libhome.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"Home fixture"' -DFIXTURE_DESCRIPTION='"Home fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

test-vis-host-plugins: override CPPFLAGS += -DHAVE_CONFIG_H -DBUILD_PLUGIN_DIR=\"$(CURDIR)/vis-scan-plugins\" -DDEV_PLUGIN_DIR=\"$(CURDIR)/vis-scan-plugins/plugins\" -DPLUGIN_DIR=\"/nonexistent\" -DSCAN_FIXTURE=\"$(CURDIR)/vis-scan-plugins/home/.libs/libhome.so\" -DSCAN_SYSTEM_DIR=\"$(CURDIR)/vis-scan-plugins/system\"
test-vis-host-plugins: $(srcdir)/test-vis-host-plugins.c $(top_srcdir)/xmms/vis_host_plugins.c $(top_srcdir)/xmms/vis_host_plugins.h $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/libxmms/visclient.h vis-scan-plugins/plugins/VisClient/libalpha.so vis-scan-plugins/plugins/VisClient/libzulu.so vis-scan-plugins/plugins/VisClient/libbroken.so vis-scan-plugins/plugins/VisClient/libnosym.so vis-scan-plugins/plugins/VisClient/garbage.so vis-scan-plugins/vis/plugins/legacy/.libs/liblegacy.so vis-scan-plugins/system/VisClient/libalpha.so vis-scan-plugins/system/VisClient/libsystem.so vis-scan-plugins/home/.libs/libhome.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-plugins.c $(top_srcdir)/xmms/vis_host_plugins.c $(top_srcdir)/libxmms/visclient.c $(LDLIBS) -lgmodule-2.0

vis-scan-plugins/plugins/VisClient/libalpha.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"Alpha fixture"' -DFIXTURE_DESCRIPTION='"Alpha fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

vis-scan-plugins/plugins/VisClient/libzulu.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"Zulu fixture"' -DFIXTURE_DESCRIPTION='"Zulu fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

vis-scan-plugins/plugins/VisClient/libbroken.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $(srcdir)/fixture-vis-client-invalid.c $(LDLIBS)

vis-scan-plugins/plugins/VisClient/libnosym.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $(srcdir)/fixture-vis-client-nosym.c $(LDLIBS)

vis-scan-plugins/plugins/VisClient/garbage.so:
	mkdir -p $(dir $@)
	echo "this is not a module" > $@

vis-scan-plugins/vis/plugins/legacy/.libs/liblegacy.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"Legacy fixture"' -DFIXTURE_DESCRIPTION='"Legacy fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

vis-scan-plugins/system/VisClient/libalpha.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"System alpha fixture"' -DFIXTURE_DESCRIPTION='"System alpha fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

vis-scan-plugins/system/VisClient/libsystem.so:
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ -DFIXTURE_NAME='"System fixture"' -DFIXTURE_DESCRIPTION='"System fixture visualizer"' $(srcdir)/fixture-vis-client.c $(LDLIBS)

test-vis-host-plugins-empty: override CPPFLAGS += -DHAVE_CONFIG_H -DBUILD_PLUGIN_DIR=\"$(CURDIR)/vis-scan-plugins-empty\" -DDEV_PLUGIN_DIR=\"$(CURDIR)/vis-scan-plugins-empty/plugins\" -DPLUGIN_DIR=\"/nonexistent\"
test-vis-host-plugins-empty: $(srcdir)/test-vis-host-plugins-empty.c $(top_srcdir)/xmms/vis_host_plugins.c $(top_srcdir)/xmms/vis_host_plugins.h $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/libxmms/visclient.h vis-scan-plugins-empty/.built
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-plugins-empty.c $(top_srcdir)/xmms/vis_host_plugins.c $(top_srcdir)/libxmms/visclient.c $(LDLIBS) -lgmodule-2.0

vis-scan-plugins-empty/.built:
	mkdir -p $(dir $@)
	touch $@

test-visclient: override CPPFLAGS += -DHAVE_CONFIG_H
test-visclient: $(srcdir)/test-visclient.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(top_srcdir)/vis/frame_poll.c $(top_srcdir)/vis/frame_poll.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-visclient.c $(srcdir)/test-vis-server.c $(top_srcdir)/vis/frame_poll.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c $(LDLIBS) -pthread -lm

test-vis-host-lifecycle: override CPPFLAGS += -DHAVE_CONFIG_H -DXMMS_VIS_BUILD_PATH=\"$(top_builddir)/vis/xmms-vis\"
test-vis-host-lifecycle: $(srcdir)/test-vis-host-lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.h $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/configfile.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/libxmms/configfile.c $(LDLIBS)

test-vis-host-restore: override CPPFLAGS += -DHAVE_CONFIG_H -DXMMS_VIS_BUILD_PATH=\"$(top_builddir)/vis/xmms-vis\"
test-vis-host-restore: $(srcdir)/test-vis-host-restore.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.h $(top_srcdir)/xmms/vis_host_plugins.h $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/configfile.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-restore.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/libxmms/configfile.c $(LDLIBS)

test-vis-launch: override CPPFLAGS += -DHAVE_CONFIG_H
test-vis-launch: override CFLAGS += -DVIS_BINARY=\"$(top_builddir)/vis/xmms-vis\" -DVIS_FIXTURE=\"$(top_builddir)/tests/fixture-vis-client.so\"
test-vis-launch: $(srcdir)/test-vis-launch.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/vis/xmms-vis $(top_builddir)/tests/fixture-vis-client.so $(top_srcdir)/libxmms/ctrlproto.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-launch.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS) -lX11 -lXtst -pthread -lm

test-vis-host-toggle: override CPPFLAGS += -DHAVE_CONFIG_H -DXMMS_VIS_BUILD_PATH=\"$(top_builddir)/vis/xmms-vis\"
test-vis-host-toggle: $(srcdir)/test-vis-host-toggle.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.h $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/configfile.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_builddir)/vis/xmms-vis vis-scan-plugins/plugins/VisClient/libalpha.so vis-scan-plugins/plugins/VisClient/libzulu.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-toggle.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS) -lX11 -lXtst -pthread -lm

# Failure handling and bounded teardown (xmms-classic-ji4.2): an
# interactive enable that exits inside the startup grace window reports
# once, while restore, user disable and shutdown stay silent; stubborn
# children cost one short bounded wait, shared across shutdown.
test-vis-host-early-exit: override CPPFLAGS += -DHAVE_CONFIG_H -DXMMS_VIS_BUILD_PATH=\"$(top_builddir)/vis/xmms-vis\"
test-vis-host-early-exit: $(srcdir)/test-vis-host-early-exit.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/xmms/vis_host_lifecycle.h $(top_srcdir)/xmms/vis_host_plugins.h $(top_srcdir)/libxmms/configfile.c $(top_srcdir)/libxmms/configfile.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-host-early-exit.c $(top_srcdir)/xmms/vis_host_lifecycle.c $(top_srcdir)/libxmms/configfile.c $(LDLIBS)

test-vis-keep-awake: override CPPFLAGS += -DHAVE_CONFIG_H
test-vis-keep-awake: $(srcdir)/test-vis-keep-awake.c $(srcdir)/vis-mock-service.c $(srcdir)/vis-mock-service.h $(top_srcdir)/vis/vis_keep_awake.c $(top_srcdir)/vis/vis_keep_awake.h $(top_builddir)/xmms/i18n.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-keep-awake.c $(srcdir)/vis-mock-service.c $(top_srcdir)/vis/vis_keep_awake.c $(LDLIBS) -lgio-2.0

test-vis-opengl: override CPPFLAGS += -DHAVE_CONFIG_H
test-vis-opengl: override CFLAGS += -DVIS_BINARY=\"$(top_builddir)/vis/xmms-vis\" -DVIS_OPENGL_MODULE=\"$(top_builddir)/vis/plugins/opengl_spectrum/.libs/libopengl_spectrum_vis.so\"
test-vis-opengl: $(srcdir)/test-vis-opengl.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/vis/xmms-vis $(top_srcdir)/libxmms/ctrlproto.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-opengl.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS) -lX11 -lXtst -pthread -lm

test-christmas-tree-gltf: override CPPFLAGS += -DMODEL_PATH=\"$(top_srcdir)/vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb\" -I$(top_srcdir)/vis/plugins/christmas_santa_dj -I$(top_srcdir)/vis/plugins/christmas_santa_dj/third_party/cglm/include -I$(top_srcdir)/vis/plugins/christmas_santa_dj/third_party/cgltf
test-christmas-tree-gltf: $(srcdir)/test-christmas-tree-gltf.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-christmas-tree-gltf.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.c $(LDLIBS) -lm

test-christmas-tree-audio: override CPPFLAGS += -I$(top_srcdir)/vis/plugins/christmas_santa_dj
test-christmas-tree-audio: $(srcdir)/test-christmas-tree-audio.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-christmas-tree-audio.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(LDLIBS) -lm

test-christmas-tree-effects: override CPPFLAGS += -DMODEL_PATH=\"$(top_srcdir)/vis/plugins/christmas_santa_dj/assets/christmas_santa_dj.glb\" -I$(top_srcdir)/vis/plugins/christmas_santa_dj -I$(top_srcdir)/vis/plugins/christmas_santa_dj/third_party/cglm/include -I$(top_srcdir)/vis/plugins/christmas_santa_dj/third_party/cgltf
test-christmas-tree-effects: $(srcdir)/test-christmas-tree-effects.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.h $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.h $(top_srcdir)/vis/plugins/christmas_santa_dj/scene_effects.c $(top_srcdir)/vis/plugins/christmas_santa_dj/scene_effects.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-christmas-tree-effects.c $(top_srcdir)/vis/plugins/christmas_santa_dj/gltf_loader.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(top_srcdir)/vis/plugins/christmas_santa_dj/scene_effects.c $(LDLIBS) -lm

# Keep the ticker's Pango types loaded between plugin opens, as the GTK host does.
test-christmas-tree-fallback: override LDLIBS += -Wl,--push-state,--no-as-needed -lpangocairo-1.0 -Wl,--pop-state
test-christmas-tree-fallback: override CPPFLAGS += -DVIS_CHRISTMAS_TREE_MODULE=\"$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so\" -I$(top_srcdir)/vis/plugins/christmas_santa_dj
test-christmas-tree-fallback: $(srcdir)/test-christmas-tree-fallback.c $(top_srcdir)/vis/plugins/christmas_santa_dj/placeholder.c $(top_srcdir)/vis/plugins/christmas_santa_dj/placeholder.h $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.h $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/libxmms/visclient.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-christmas-tree-fallback.c $(top_srcdir)/vis/plugins/christmas_santa_dj/placeholder.c $(top_srcdir)/vis/plugins/christmas_santa_dj/audio_analysis.c $(top_srcdir)/libxmms/visclient.c $(LDLIBS) -lgmodule-2.0 -lm

test-vis-christmas-tree: override CPPFLAGS += -DHAVE_CONFIG_H -DBUILD_PLUGIN_DIR=\"$(top_builddir)\" -DPLUGIN_DIR=\"/nonexistent\" -DVIS_BINARY=\"$(top_builddir)/vis/xmms-vis\" -DVIS_CHRISTMAS_TREE_MODULE=\"$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so\"
test-vis-christmas-tree: $(srcdir)/test-vis-christmas-tree.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/vis/xmms-vis $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/xmms/vis_host_plugins.c $(top_srcdir)/xmms/vis_host_plugins.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-christmas-tree.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/xmms/vis_host_plugins.c $(LDLIBS) -lgmodule-2.0 -lX11 -lXtst -pthread -lm

test-vis-christmas-tree-fallback: override CPPFLAGS += -DHAVE_CONFIG_H -DVIS_BINARY=\"$(top_builddir)/vis/xmms-vis\" -DVIS_CHRISTMAS_TREE_MODULE=\"$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so\"
test-vis-christmas-tree-fallback: $(srcdir)/test-vis-christmas-tree-fallback.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/vis/xmms-vis $(top_srcdir)/libxmms/ctrlproto.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-christmas-tree-fallback.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS) -lX11 -lXtst -pthread -lm

test-vis-app-icon: override CPPFLAGS += -DHAVE_CONFIG_H -DVIS_BINARY=\"$(top_builddir)/vis/xmms-vis\" -DVIS_CHRISTMAS_TREE_MODULE=\"$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so\"
test-vis-app-icon: $(srcdir)/test-vis-app-icon.c $(srcdir)/test-vis-server.c $(srcdir)/test-vis-server.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(top_builddir)/vis/xmms-vis $(top_srcdir)/libxmms/ctrlproto.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-app-icon.c $(srcdir)/test-vis-server.c $(srcdir)/test-spawn-common.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS) -lX11 -lXtst -pthread -lm

test-vis-christmas-dialogs: override CPPFLAGS += -DHAVE_CONFIG_H -DVIS_CHRISTMAS_TREE_MODULE=\"$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so\"
test-vis-christmas-dialogs: $(srcdir)/test-vis-christmas-dialogs.c $(top_srcdir)/libxmms/visclient.c $(top_srcdir)/libxmms/visclient.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-christmas-dialogs.c $(top_srcdir)/libxmms/visclient.c $(LDLIBS) -lgmodule-2.0

test-vis-christmas-tree-isolation:
	@! grep -R -E 'glX|GL/glx\.h|X11/|Xlib\.h|XF86VidMode|MESA_GLX_FX' --exclude-dir=third_party $(top_srcdir)/vis/plugins/christmas_santa_dj --include='*.c' --include='*.h'
	@if [ -f "$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so" ]; then \
		! nm -D --undefined-only "$(top_builddir)/vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so" | grep -E ' (glX|XOpenDisplay|Xrm|XCreate)'; \
	fi

test-vis-opengl-isolation:
	@! grep -R -E 'glX|GL/glx\.h|X11/|Xlib\.h|XF86VidMode|MESA_GLX_FX' $(top_srcdir)/vis/plugins/opengl_spectrum --include='*.c' --include='*.h'
	@if [ -f "$(top_builddir)/Visualization/opengl_spectrum/.libs/libogl_spectrum.so" ]; then \
		nm -D --defined-only "$(top_builddir)/Visualization/opengl_spectrum/.libs/libogl_spectrum.so" | grep -q ' get_vplugin_info$$' || \
		{ echo "in-process OpenGL plugin is missing get_vplugin_info"; exit 1; }; \
	fi

test-opengl-resize: override CFLAGS += -DOPENGL_PLUGIN_PATH=\"$(top_builddir)/Visualization/opengl_spectrum/.libs/libogl_spectrum.so\"
test-opengl-resize: $(srcdir)/test-opengl-resize.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--export-dynamic -Wl,--no-as-needed -o $@ $(srcdir)/test-opengl-resize.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -L$(top_builddir)/libxmms/.libs -lxmms $(wildcard $(top_builddir)/intl/libintl.a) -Wl,-rpath,$(top_builddir)/libxmms/.libs -lX11 -lXtst -lGL -lgmodule-2.0 -lm -pthread

test-blur-scope-render: override CFLAGS += -DBLUR_SCOPE_PLUGIN_PATH=\"$(top_builddir)/Visualization/blur_scope/.libs/libbscope.so\"
test-blur-scope-render: $(srcdir)/test-blur-scope-render.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--export-dynamic -Wl,--no-as-needed -o $@ $(srcdir)/test-blur-scope-render.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -L$(top_builddir)/libxmms/.libs -lxmms $(wildcard $(top_builddir)/intl/libintl.a) -Wl,-rpath,$(top_builddir)/libxmms/.libs -lX11 -lXtst -lgmodule-2.0 -lm -pthread

test-opengl-quit:
	$(srcdir)/test-opengl-quit.sh $(top_builddir)

test-eq-presets-isolation:
	@! grep -Eq '#include.*(<gtk|<gdk|<cairo|X11/|"xmms\.h"|"widget\.h"|"eq_slider\.h")' $(top_srcdir)/xmms/eq_presets.c $(top_srcdir)/xmms/eq_presets.h
	$(CC) -I$(top_srcdir) -I$(top_srcdir)/libxmms $$(pkg-config --cflags glib-2.0) -fsyntax-only $(top_srcdir)/xmms/eq_presets.c

test-bitmap-font: $(srcdir)/test-bitmap-font.c $(top_srcdir)/xmms/bitmapfont.c $(top_srcdir)/xmms/bitmapfont.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-bitmap-font.c $(top_srcdir)/xmms/bitmapfont.c $(LDLIBS) -lz -lm -lX11

test-playlist-font-scale: override CFLAGS += -ffunction-sections -fdata-sections
test-playlist-font-scale: LDFLAGS += -Wl,--gc-sections
test-playlist-font-scale: $(srcdir)/test-playlist-font-scale.c $(top_srcdir)/xmms/playlist_list.c $(top_srcdir)/xmms/playlist.c $(top_srcdir)/xmms/playlist_load.c $(top_srcdir)/xmms/playlist_sort.c $(top_srcdir)/xmms/playlist_playback.c $(top_srcdir)/xmms/playlist_api.c $(top_srcdir)/xmms/util_font.c $(top_srcdir)/xmms/util_text.c $(top_srcdir)/xmms/bitmapfont.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_config.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-playlist-font-scale.c $(top_srcdir)/xmms/playlist_list.c $(top_srcdir)/xmms/playlist.c $(top_srcdir)/xmms/playlist_load.c $(top_srcdir)/xmms/playlist_sort.c $(top_srcdir)/xmms/playlist_playback.c $(top_srcdir)/xmms/playlist_api.c $(top_srcdir)/xmms/util_font.c $(top_srcdir)/xmms/util_text.c $(top_srcdir)/xmms/bitmapfont.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_config.c $(LDLIBS) -lz -lm -lX11

test-hidpi-scale: $(srcdir)/test-hidpi-scale.c $(top_srcdir)/xmms/util_scale.c $(top_srcdir)/xmms/util_scale.h $(top_srcdir)/xmms/util.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-hidpi-scale.c $(top_srcdir)/xmms/util_scale.c $(LDLIBS) -lX11

test-hidpi-startup: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-hidpi-startup: $(srcdir)/test-hidpi-startup.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-hidpi-startup.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -lX11 -lXtst

test-skinnedwin-layout: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-skinnedwin-layout: $(srcdir)/test-skinnedwin-layout.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-skinnedwin-layout.c $(srcdir)/test-spawn-common.c $(LDLIBS) -lX11 -lXtst -lXext

test-dock-resnap: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-dock-resnap: $(srcdir)/test-dock-resnap.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-dock-resnap.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -lX11 -lXtst

test-playlist-wheel: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-playlist-wheel: $(srcdir)/test-playlist-wheel.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-playlist-wheel.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -lX11 -lXtst

test-app-icon: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-app-icon: $(srcdir)/test-app-icon.c $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-app-icon.c $(LDLIBS) -lX11

test-golden-parity: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\" -DGOLDEN_BASELINE_DIR=\"$(srcdir)/baselines\"
test-golden-parity: $(srcdir)/test-golden-parity.c $(srcdir)/test-golden-capture.c $(srcdir)/test-golden-capture.h $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-golden-parity.c $(srcdir)/test-golden-capture.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -lX11 -lXtst

test-charset-repair: $(srcdir)/test-charset-repair.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/libxmms/charset.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-charset-repair.c $(top_srcdir)/libxmms/charset.c $(LDLIBS)

test-disk-writer-naming: $(srcdir)/test-disk-writer-naming.c $(top_srcdir)/Output/disk_writer/disk_writer_naming.c $(top_srcdir)/Output/disk_writer/disk_writer_naming.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-disk-writer-naming.c $(top_srcdir)/Output/disk_writer/disk_writer_naming.c $(LDLIBS)

test-ctrlserver: override CPPFLAGS += -DHAVE_CONFIG_H
test-ctrlserver: $(srcdir)/test-ctrlserver.c $(srcdir)/test-ctrlserver-support.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/xmms/control_server.c $(top_srcdir)/xmms/control_server.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-ctrlserver.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/xmms/control_server.c $(LDLIBS)

test-ctrlserver-vis: override CPPFLAGS += -DHAVE_CONFIG_H
test-ctrlserver-vis: $(srcdir)/test-ctrlserver-vis.c $(srcdir)/test-ctrlserver-support.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/xmms/control_server.c $(top_srcdir)/xmms/control_server.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-ctrlserver-vis.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/xmms/control_server.c $(LDLIBS)

test-ctrlserver-registry: override CPPFLAGS += -DHAVE_CONFIG_H
test-ctrlserver-registry: $(srcdir)/test-ctrlserver-registry.c $(srcdir)/test-ctrlserver-support.h $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/xmms/control_server.c $(top_srcdir)/xmms/control_server.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-ctrlserver-registry.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/xmms/control_server.c $(LDLIBS)

test-vis-frame: override CPPFLAGS += -DHAVE_CONFIG_H
test-vis-frame: $(srcdir)/test-vis-frame.c $(top_srcdir)/xmms/vis_frame.c $(top_srcdir)/xmms/vis_frame.h $(top_srcdir)/xmms/fft.c $(top_srcdir)/xmms/fft.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-frame.c $(top_srcdir)/xmms/vis_frame.c $(top_srcdir)/xmms/fft.c $(LDLIBS) -lm

test-ctrlproto: override CPPFLAGS += -DHAVE_CONFIG_H
test-ctrlproto: $(srcdir)/test-ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.c $(LDLIBS)

# The control-socket address helper is the single seam shared by the
# player core (bind) and every remote client (connect): this pins the
# filesystem layout and the snap's abstract name, and proves bind,
# listen and connect work in both namespaces.
test-ctrlsocket-address: override CPPFLAGS += -DHAVE_CONFIG_H
test-ctrlsocket-address: $(srcdir)/test-ctrlsocket-address.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/ctrlproto.h $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-ctrlsocket-address.c $(top_srcdir)/libxmms/ctrlproto.c $(top_srcdir)/libxmms/xmmsctrl.c $(top_srcdir)/libxmms/xmmsctrl_commands.c $(top_srcdir)/libxmms/xmmsctrl_internal.c $(LDLIBS) -pthread -lm

test-vis-redraw: override CFLAGS += -ffunction-sections -fdata-sections
test-vis-redraw: LDFLAGS += -Wl,--gc-sections
test-vis-redraw: $(srcdir)/test-vis-redraw.c $(top_srcdir)/xmms/vis.c $(top_srcdir)/xmms/svis.c $(top_srcdir)/xmms/widget.c $(top_srcdir)/xmms/vis.h $(top_srcdir)/xmms/svis.h $(top_srcdir)/xmms/widget.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-vis-redraw.c $(top_srcdir)/xmms/vis.c $(top_srcdir)/xmms/svis.c $(top_srcdir)/xmms/widget.c $(LDLIBS) -lX11 -lm -lpthread

test-playlist-model: override CFLAGS += -ffunction-sections -fdata-sections
test-playlist-model: LDFLAGS += -Wl,--gc-sections
test-playlist-model: $(srcdir)/test-playlist-model.c $(top_srcdir)/xmms/playlist.c $(top_srcdir)/xmms/playlist_load.c $(top_srcdir)/xmms/playlist_sort.c $(top_srcdir)/xmms/playlist_playback.c $(top_srcdir)/xmms/playlist_api.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_config.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-playlist-model.c $(top_srcdir)/xmms/playlist.c $(top_srcdir)/xmms/playlist_load.c $(top_srcdir)/xmms/playlist_sort.c $(top_srcdir)/xmms/playlist_playback.c $(top_srcdir)/xmms/playlist_api.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_config.c $(LDLIBS)

test-text-filter: $(srcdir)/test-text-filter.c $(top_srcdir)/xmms/util_text.c $(top_srcdir)/xmms/util_text.h $(top_srcdir)/xmms/util.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-text-filter.c $(top_srcdir)/xmms/util_text.c $(LDLIBS)

test-jtf-search: $(srcdir)/test-jtf-search.c $(top_srcdir)/xmms/jtf_search.c $(top_srcdir)/xmms/jtf_search.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-jtf-search.c $(top_srcdir)/xmms/jtf_search.c $(LDLIBS)

# widget.c joins because util_menu_popup() calls
# widget_surface_root_origin(); the placement probe itself goes
# through Xlib directly.
test-popup-position: $(srcdir)/mini-wm.c $(srcdir)/mini-wm.h
test-menu-flyout-edge: LDLIBS += -lXtst
$(menu_tests): %: $(srcdir)/%.c $(srcdir)/test-frame-timings-filter.h \
	$(top_srcdir)/xmms/util_menu.h $(top_srcdir)/xmms/flyout_menu.h \
	$(top_srcdir)/xmms/util.h $(top_srcdir)/xmms/widget.h $(menu_objects)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) $(menu_objects) $(LDLIBS) -lX11

mini-wm: override CPPFLAGS += -DMINI_WM_STANDALONE
mini-wm: $(srcdir)/mini-wm.c $(srcdir)/mini-wm.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/mini-wm.c -lX11

test-popup-interaction: override CFLAGS += -ffunction-sections -fdata-sections
test-popup-interaction: LDFLAGS += -Wl,--gc-sections
test-popup-interaction: $(srcdir)/test-popup-interaction.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h $(srcdir)/test-x11-capture.c $(srcdir)/test-x11-capture.h mini-wm $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-popup-interaction.c $(srcdir)/test-spawn-common.c $(srcdir)/test-x11-capture.c $(LDLIBS) -lX11 -lXtst

test-save-dialog: override CFLAGS += -ffunction-sections -fdata-sections
test-save-dialog: LDFLAGS += -Wl,--gc-sections
test-save-dialog: $(srcdir)/test-save-dialog.c $(srcdir)/test-spawn-common.c $(srcdir)/test-spawn-common.h mini-wm $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-save-dialog.c $(srcdir)/test-spawn-common.c $(LDLIBS) -lX11 -lXtst

test-menu-declaration: $(srcdir)/test-menu-declaration.c $(top_srcdir)/xmms/mainwin_menu_table.c $(top_srcdir)/xmms/mainwin_menu_table.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-menu-declaration.c $(top_srcdir)/xmms/mainwin_menu_table.c $(LDLIBS)

test-keyboard-shortcuts: override CFLAGS += -DXMMS_BINARY=\"$(top_builddir)/xmms/xmms-classic\"
test-keyboard-shortcuts: $(srcdir)/test-keyboard-shortcuts.c $(top_builddir)/xmms/xmms-classic
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-keyboard-shortcuts.c $(LDLIBS) -lX11 -lXtst

test-pluginenum: override CFLAGS += -ffunction-sections -fdata-sections -DBUILD_PLUGIN_DIR=\"$(CURDIR)/test-plugins\" -DDEV_PLUGIN_DIR=\"$(CURDIR)/test-plugins/plugins\" -DPLUGIN_DIR=\"/nonexistent\" -DPLUGINSUBS='"Output","Input"'
test-pluginenum: LDFLAGS += -Wl,--gc-sections
test-pluginenum: $(srcdir)/test-pluginenum.c $(top_srcdir)/xmms/pluginenum.c $(top_srcdir)/xmms/pluginenum.h test-plugins/plugins/Input/libfixture-input.so test-plugins/plugins/Output/libfixture-output.so test-plugins/Input/legacy/.libs/liblegacy-input.so test-plugins/Output/legacy/.libs/liblegacy-output.so test-plugins/lifecycle/Input/liblifecycle.so test-plugins/errors/Input/libnoentry.so test-plugins/errors/Input/garbage.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-pluginenum.c $(top_srcdir)/xmms/pluginenum.c $(LDLIBS) -lgmodule-2.0

test-plugins/plugins/Input/libfixture-input.so: $(srcdir)/fixture-input-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/plugins/Output/libfixture-output.so: $(srcdir)/fixture-output-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/Input/legacy/.libs/liblegacy-input.so: $(srcdir)/fixture-input-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/Output/legacy/.libs/liblegacy-output.so: $(srcdir)/fixture-output-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/lifecycle/Input/liblifecycle.so: $(srcdir)/fixture-lifecycle-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/errors/Input/libnoentry.so: $(srcdir)/fixture-no-entry-plugin.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -o $@ $<

test-plugins/errors/Input/garbage.so:
	mkdir -p $(dir $@)
	echo "this is not a module" > $@

test-outputplugin: override CFLAGS += -DBUILD_PLUGIN_DIR=\"$(CURDIR)/test-outputplugin-plugins\" -DDEV_PLUGIN_DIR=\"$(CURDIR)/test-outputplugin-plugins/plugins\" -DPLUGIN_DIR=\"/nonexistent\"
test-outputplugin: $(srcdir)/test-outputplugin.c $(top_srcdir)/xmms/outputplugin.c $(top_srcdir)/xmms/outputplugin.h test-outputplugin-plugins/plugins/Output/libALSA.so test-outputplugin-plugins/Output/alsa/.libs/libALSA.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-outputplugin.c $(top_srcdir)/xmms/outputplugin.c $(LDLIBS)

test-output-core: override CFLAGS += -ffunction-sections -fdata-sections -I$(top_srcdir)/Output/core
test-output-core: LDFLAGS += -Wl,--gc-sections
test-output-core: $(srcdir)/test-output-core.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(top_srcdir)/Output/core/output_core.h $(top_srcdir)/Output/core/output_core_internal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-output-core.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(LDLIBS) -lpthread

test-output-drain: override CFLAGS += -ffunction-sections -fdata-sections -I$(top_srcdir)/Output/core
test-output-drain: LDFLAGS += -Wl,--gc-sections
test-output-drain: $(srcdir)/test-output-drain.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(top_srcdir)/Output/core/output_core.h $(top_srcdir)/Output/core/output_core_internal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-output-drain.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(LDLIBS) -lpthread

test-output-convert: override CFLAGS += -ffunction-sections -fdata-sections -I$(top_srcdir)/Output/core
test-output-convert: LDFLAGS += -Wl,--gc-sections
test-output-convert: $(srcdir)/test-output-convert.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(top_srcdir)/Output/core/output_core.h $(top_srcdir)/Output/core/output_core_internal.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-output-convert.c $(top_srcdir)/Output/core/output_core.c $(top_srcdir)/Output/core/output_convert.c $(top_srcdir)/Output/core/output_pump.c $(LDLIBS) -lpthread

test-output-pacing: LDFLAGS += -Wl,--export-dynamic -Wl,--no-as-needed -Wl,-rpath,$(top_builddir)/libxmms/.libs
test-output-pacing: $(srcdir)/test-output-pacing.c $(top_srcdir)/xmms/plugin.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-output-pacing.c $(LDLIBS) -L$(top_builddir)/libxmms/.libs -lxmms $(wildcard $(top_builddir)/intl/libintl.a) -ldl

test-outputplugin-plugins/plugins/Output/libALSA.so:
	mkdir -p $(dir $@)
	touch $@

test-outputplugin-plugins/Output/alsa/.libs/libALSA.so:
	mkdir -p $(dir $@)
	touch $@

test-alsa-volume: override CFLAGS += -ffunction-sections -fdata-sections -I$(top_srcdir)/Output/core $(shell pkg-config --cflags alsa)
test-alsa-volume: LDFLAGS += -Wl,--gc-sections
test-alsa-volume: $(srcdir)/test-alsa-volume.c $(srcdir)/test-alsa-fixture.h $(top_srcdir)/Output/alsa/audio.c $(top_srcdir)/Output/alsa/mixer.c $(top_srcdir)/Output/alsa/mixer.h $(top_srcdir)/Output/alsa/alsa.h $(top_srcdir)/Output/alsa/pcm.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-alsa-volume.c $(top_srcdir)/Output/alsa/mixer.c $(LDLIBS) $(shell pkg-config --libs alsa) -lm -lpthread

test-alsa-mixer-probe: override CFLAGS += $(shell pkg-config --cflags alsa)
test-alsa-mixer-probe: $(srcdir)/test-alsa-mixer-probe.c $(srcdir)/test-alsa-fixture.h $(top_srcdir)/Output/alsa/mixer.c $(top_srcdir)/Output/alsa/mixer.h $(top_srcdir)/Output/alsa/alsa.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-alsa-mixer-probe.c $(top_srcdir)/Output/alsa/mixer.c $(LDLIBS) -lm -lpthread

-include $(top_builddir)/Input/ffmpeg.mk

ffmpeg_archive = $(top_builddir)/Input/libinput-ffmpeg.a
ifneq ($(have_ffmpeg),yes)
test-ffmpeg-decoder: skip_reason = FFmpeg unavailable
ffmpeg_skips += test-ffmpeg-decoder
else
test-ffmpeg-decoder: $(srcdir)/test-ffmpeg-decoder.c $(ffmpeg_archive)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(FFMPEG_CFLAGS) $(LDFLAGS) -o $@ $^ $(FFMPEG_LIBS) $(LDLIBS)
endif
ifneq ($(have_aac),yes)
test-ffmpeg-probe: skip_reason = AAC policy unavailable
test-aac: skip_reason = AAC plugin omitted
test-codec-file-info: skip_reason = AAC plugin omitted
ffmpeg_skips += test-ffmpeg-probe test-aac test-codec-file-info
else
aac_module = $(top_builddir)/Input/aac/.libs/libaac.so
test-aac: $(srcdir)/test-aac.c $(srcdir)/input-harness.c $(srcdir)/input-harness.h $(aac_module) $(top_builddir)/Input/ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DAAC_MODULE=\"$(abspath $(aac_module))\" $(filter %.c,$^) \
		-L$(top_builddir)/libxmms/.libs -Wl,-rpath,'$$ORIGIN/../libxmms/.libs' \
		-rdynamic -Wl,--no-as-needed -lxmms $(LDLIBS) -ldl

test-codec-file-info: $(srcdir)/test-codec-file-info.c $(srcdir)/input-harness.c $(srcdir)/input-harness.h $(top_srcdir)/Input/input-tags.h $(top_srcdir)/Input/file-info.h $(aac_module) $(top_builddir)/Input/ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DAAC_MODULE=\"$(abspath $(aac_module))\" $(filter %.c,$^) \
		-L$(top_builddir)/libxmms/.libs -Wl,-rpath,'$$ORIGIN/../libxmms/.libs' \
		-rdynamic -Wl,--no-as-needed -lxmms $(LDLIBS) -ldl

test-ffmpeg-probe: $(srcdir)/test-ffmpeg-probe.c $(top_builddir)/Input/libaac-policy.a $(ffmpeg_archive) $(top_builddir)/libxmms/.libs/libxmms.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(FFMPEG_CFLAGS) $(LDFLAGS) -o $@ $^ \
		-Wl,-rpath,'$$ORIGIN/../libxmms/.libs' $(FFMPEG_LIBS) $(LDLIBS)
endif
ifneq ($(have_ffmpeg),yes)
test-audio-tags: skip_reason = local tags provider unavailable
test-audio-artwork: skip_reason = local audio artwork provider unavailable
ffmpeg_skips += test-audio-tags test-audio-artwork
else
test-audio-tags: $(srcdir)/test-audio-tags.c $(top_srcdir)/Input/audio-tags.c $(top_srcdir)/Input/audio-tags.h $(top_srcdir)/General/coverviewerxp/cvr_metadata.c $(top_srcdir)/General/coverviewerxp/cvr_metadata.h $(top_srcdir)/General/coverviewerxp/cvr_id3.c $(top_srcdir)/General/coverviewerxp/cvr_ogg.c $(top_builddir)/Input/libxmms-audio-tags.so $(top_builddir)/Input/ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DBUILD_PLUGIN_DIR=\"$(abspath $(top_builddir))\" \
		$(srcdir)/test-audio-tags.c $(top_srcdir)/Input/audio-tags.c \
		$(top_srcdir)/General/coverviewerxp/cvr_metadata.c \
		$(top_srcdir)/General/coverviewerxp/cvr_id3.c \
		$(top_srcdir)/General/coverviewerxp/cvr_ogg.c \
		$(LDLIBS) -lm -lgmodule-2.0
test-audio-artwork: $(srcdir)/test-audio-artwork.c $(top_srcdir)/Input/audio-tags.c $(top_srcdir)/Input/audio-tags.h $(top_srcdir)/General/coverviewerxp/cvr_metadata.c $(top_srcdir)/General/coverviewerxp/cvr_metadata.h $(top_srcdir)/General/coverviewerxp/cvr_id3.c $(top_srcdir)/General/coverviewerxp/cvr_ogg.c $(top_srcdir)/General/coverviewerxp/cvr_covers.c $(top_srcdir)/General/coverviewerxp/cvr_covers.h $(top_srcdir)/General/coverviewerxp/cvr_config.h $(top_builddir)/Input/libxmms-audio-tags.so $(top_builddir)/Input/ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DHAVE_CONFIG_H -DBUILD_PLUGIN_DIR=\"$(abspath $(top_builddir))\" \
		$(srcdir)/test-audio-artwork.c $(top_srcdir)/Input/audio-tags.c \
		$(top_srcdir)/General/coverviewerxp/cvr_metadata.c \
		$(top_srcdir)/General/coverviewerxp/cvr_id3.c \
		$(top_srcdir)/General/coverviewerxp/cvr_ogg.c \
		$(top_srcdir)/General/coverviewerxp/cvr_covers.c \
		$(LDLIBS) -lm -lgmodule-2.0
endif
ifneq ($(have_ffaudio),yes)
test-ffaudio: skip_reason = ffaudio plugin omitted
ffmpeg_skips += test-ffaudio
else
ffaudio_module = $(top_builddir)/Input/ffaudio/.libs/libffaudio.so
test-ffaudio: $(srcdir)/test-ffaudio.c $(srcdir)/input-harness.c $(srcdir)/input-harness.h $(ffaudio_module) $(top_builddir)/Input/ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DFFAUDIO_MODULE=\"$(abspath $(ffaudio_module))\" $(filter %.c,$^) \
		-L$(top_builddir)/libxmms/.libs -Wl,-rpath,'$$ORIGIN/../libxmms/.libs' \
		-rdynamic -Wl,--no-as-needed -lxmms $(LDLIBS) -ldl
endif
ifneq ($(ffmpeg_skips),)
.PHONY: $(ffmpeg_skips)
$(ffmpeg_skips):
	printf '%s\n' '#!/bin/sh' 'echo "$@: SKIP ($(skip_reason))"' > $@
	chmod +x $@
endif

test-input-plugin: $(srcdir)/test-input-plugin.c $(srcdir)/input-harness.c $(srcdir)/input-harness.h $(top_srcdir)/Input/input-tags.h $(top_builddir)/libxmms/.libs/libxmms.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
		-DWAV_MODULE=\"$(abspath $(top_builddir))/Input/wav/.libs/libwav.so\" \
		$(srcdir)/test-input-plugin.c $(srcdir)/input-harness.c \
		-L$(top_builddir)/libxmms/.libs -Wl,-rpath,'$$ORIGIN/../libxmms/.libs' \
		-rdynamic -lxmms $(LDLIBS) -ldl

test-mpg123-file-duration: override CFLAGS += -ffunction-sections -fdata-sections
test-mpg123-file-duration: LDFLAGS += -Wl,--gc-sections
test-mpg123-file-duration: $(srcdir)/test-mpg123-file-duration.c $(top_srcdir)/Input/mpg123/mpg123.c $(top_srcdir)/Input/mpg123/mpg123.h $(top_srcdir)/Input/mpg123/common.c $(top_srcdir)/Input/mpg123/dxhead.c $(top_srcdir)/Input/mpg123/dxhead.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-mpg123-file-duration.c $(top_srcdir)/Input/mpg123/mpg123.c $(top_srcdir)/Input/mpg123/common.c $(top_srcdir)/Input/mpg123/dxhead.c $(LDLIBS) -lm -lpthread

test-mpg123-fileinfo: override CFLAGS += -ffunction-sections -fdata-sections
test-mpg123-fileinfo: LDFLAGS += -Wl,--gc-sections
test-mpg123-fileinfo: $(srcdir)/test-mpg123-fileinfo.c $(top_srcdir)/Input/mpg123/fileinfo.c $(top_srcdir)/Input/mpg123/id3v2-write.c $(top_srcdir)/Input/mpg123/id3v2-write.h $(top_srcdir)/Input/mpg123/mpg123.c $(top_srcdir)/Input/mpg123/mpg123.h $(top_srcdir)/Input/mpg123/id3.c $(top_srcdir)/Input/mpg123/id3.h $(top_srcdir)/Input/mpg123/id3_frame.c $(top_srcdir)/Input/mpg123/id3_frame_content.c $(top_srcdir)/Input/mpg123/id3_frame_text.c $(top_srcdir)/Input/mpg123/id3_frame_url.c $(top_srcdir)/Input/mpg123/id3_tag.c $(top_srcdir)/Input/mpg123/unicode.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_dialog.c $(top_srcdir)/xmms/util_dialog.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-mpg123-fileinfo.c $(top_srcdir)/Input/mpg123/id3v2-write.c $(top_srcdir)/Input/mpg123/mpg123.c $(top_srcdir)/Input/mpg123/id3.c $(top_srcdir)/Input/mpg123/id3_frame.c $(top_srcdir)/Input/mpg123/id3_frame_content.c $(top_srcdir)/Input/mpg123/id3_frame_text.c $(top_srcdir)/Input/mpg123/id3_frame_url.c $(top_srcdir)/Input/mpg123/id3_tag.c $(top_srcdir)/Input/mpg123/unicode.c $(top_srcdir)/libxmms/charset.c $(top_srcdir)/xmms/util_dialog.c $(LDLIBS) -lz -lm -lpthread -lX11

test-mpg123-stream-position: $(srcdir)/test-mpg123-stream-position.c $(top_srcdir)/Input/mpg123/stream-position.c $(top_srcdir)/Input/mpg123/stream-position.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(srcdir)/test-mpg123-stream-position.c $(top_srcdir)/Input/mpg123/stream-position.c $(LDLIBS)

test-bare-launch:
	$(srcdir)/test-bare-launch.sh $(top_builddir)

test-c-lint:
	$(srcdir)/test-c-lint.sh "$(top_srcdir)" "$(top_builddir)"

test-comment-guard:
	$(srcdir)/test-comment-guard.sh $(top_srcdir)

test-hook-no-build:
	$(srcdir)/test-hook-no-build.sh $(top_srcdir)

test-dev-just:
	$(srcdir)/test-dev-just.sh $(top_srcdir)

test-dev-scheduler:
	$(srcdir)/test-dev-scheduler.sh $(top_srcdir)

test-diagnostics:
	$(srcdir)/test-diagnostics.sh $(top_srcdir)

test-verification-gates:
	$(srcdir)/test-verification-gates.sh $(top_srcdir)

test-dual-ci:
	$(srcdir)/test-dual-ci.sh $(top_srcdir)

test-build-parity:
	$(srcdir)/test-build-parity.sh $(top_srcdir)

test-file-length-guard:
	$(srcdir)/test-file-length-guard.sh $(top_srcdir)

test-intl-generated-sources:
	$(srcdir)/test-intl-generated-sources.sh $(top_srcdir)

test-package-commands:
	$(srcdir)/test-package-commands.sh $(top_srcdir)

test-package-recipes:
	$(srcdir)/test-package-recipes.sh $(top_srcdir)

test-plugin-linkage:
	$(srcdir)/test-plugin-linkage.sh $(top_builddir)

test-quality-tools:
	$(srcdir)/test-quality-tools.sh $(top_srcdir)

test-release-tools:
	$(srcdir)/test-release-tools.sh $(top_srcdir)

test-source-archive:
	$(srcdir)/test-source-archive.sh "$(top_srcdir)"

test-inventory:
	$(srcdir)/test-inventory.sh "$(top_srcdir)" "$(top_builddir)"

test-abi-compat:
	$(srcdir)/test-abi-compat.sh "$(top_builddir)" "$(have_aac)" "$(have_ffaudio)"

test-pixel-baselines:
	$(srcdir)/test-pixel-baselines.sh "$(srcdir)/baselines"

clean:
	rm -f $(shared_objects) $(shared_objects:.o=.d)
	rm -rf test-xentry test-coverviewerxp test-util-header test-xmms-paths test-xmms-paths-portable test-output-core test-output-drain test-output-convert test-filebrowser test-font-load test-equalizer-presets test-eq-preset-incomplete test-eq-winamp-defaults test-eq-preset-groups test-eq-preset-helpers test-equalizer-window test-eq-state test-skinnedwin-chrome test-prefplugin test-prefplugin-poll test-prefplugin-buttons test-prefsclient test-prefs-config test-prefs-launch test-visclient test-vis-launch test-vis-opengl test-opengl-resize test-christmas-tree-gltf test-christmas-tree-effects test-christmas-tree-audio test-christmas-tree-fallback test-vis-christmas-tree test-vis-christmas-tree-fallback test-vis-christmas-dialogs test-vis-app-icon test-blur-scope-render test-bitmap-font test-playlist-font-scale test-popup-position test-popup-interaction test-save-dialog mini-wm test-menu-popup test-menu-flyout test-menu-flyout-edge test-menu-declaration test-keyboard-shortcuts test-pluginenum test-outputplugin test-output-pacing test-alsa-volume test-alsa-mixer-probe test-ffmpeg-probe test-ffmpeg-decoder test-aac test-audio-tags test-audio-artwork test-ffaudio test-codec-file-info test-input-plugin test-mpg123-file-duration test-mpg123-fileinfo test-mpg123-stream-position test-hidpi-scale test-hidpi-startup test-dock-resnap test-playlist-wheel test-skinnedwin-layout test-app-icon test-golden-parity test-charset-repair test-playlist-model test-text-filter test-jtf-search test-ctrlproto test-ctrlsocket-address test-ctrlserver test-ctrlserver-vis test-ctrlserver-registry test-vis-frame test-disk-writer-naming test-vis-redraw test-plugins test-outputplugin-plugins fixture-vis-client.so fixture-vis-client-invalid.so fixture-vis-client-nosym.so test-vis-host-plugin test-vis-host-plugins test-vis-host-plugins-empty vis-scan-plugins vis-scan-plugins-empty test-prefplugin-vis-client test-vis-host-lifecycle test-vis-host-restore test-vis-host-toggle test-vis-host-early-exit test-vis-keep-awake
