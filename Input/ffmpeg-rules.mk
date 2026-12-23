include ffmpeg.mk

ffmpeg.mk: $(srcdir)/ffmpeg.mk.in $(top_builddir)/config.status
	cd $(top_builddir) && $(SHELL) ./config.status Input/ffmpeg.mk

audio_tags_module = libxmms-audio-tags.so
audio_tags_outputs = audio-tags.o libaudio-tags.a
aac_module = aac/.libs/libaac.so
aac_outputs = $(aac_module) policy.o libaac-policy.a file-info.o
ffaudio_module = ffaudio/.libs/libffaudio.so
ffaudio_outputs = $(ffaudio_module) ffaudio-plugin.o ffaudio-policy.o
ffmpeg_outputs = probe.o decoder.o libinput-ffmpeg.a audio-tags-provider.o $(audio_tags_module)

all-local: libaudio-tags.a

libaudio-tags.a: audio-tags.o
	$(AR) rcs $@ $^

audio-tags.o: $(srcdir)/audio-tags.c $(srcdir)/audio-tags.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(XMMS_DEFINES) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GLIB_CFLAGS) -c $< -o $@

ifeq ($(have_ffmpeg),yes)
all-local: libinput-ffmpeg.a

libinput-ffmpeg.a: probe.o decoder.o
	$(AR) rcs $@ $^

audio_tags_install_dir = $(DESTDIR)$(plugindir)
all-local: $(audio_tags_module)

$(audio_tags_module): $(srcdir)/ffmpeg/audio-tags.c $(srcdir)/audio-tags.h \
		audio-tags-provider.o libinput-ffmpeg.a \
		$(srcdir)/audio_tags_provider.map
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC $(LDFLAGS) -shared \
		-Wl,-soname,libxmms-audio-tags.so \
		-Wl,--version-script=$(srcdir)/audio_tags_provider.map \
		-o $@ audio-tags-provider.o libinput-ffmpeg.a \
		$(FFMPEG_LIBS) $(GLIB_LIBS)

install-exec-am: install-audio-tags
.PHONY: install-audio-tags uninstall-audio-tags
install-audio-tags: $(audio_tags_module)
	$(mkinstalldirs) "$(audio_tags_install_dir)"
	$(INSTALL_PROGRAM) $(audio_tags_module) \
		"$(audio_tags_install_dir)/libxmms-audio-tags.so"

uninstall-am: uninstall-audio-tags
uninstall-audio-tags:
	rm -f "$(audio_tags_install_dir)/libxmms-audio-tags.so"

audio-tags-provider.o: $(srcdir)/ffmpeg/audio-tags.c $(srcdir)/audio-tags.h \
		$(srcdir)/ffmpeg/probe.h $(srcdir)/input-tags.h ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) $(FFMPEG_CFLAGS) -c $< -o $@

file-info.o: $(srcdir)/file-info.c $(srcdir)/file-info.h \
		$(srcdir)/input-tags.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) -c $< -o $@

ifeq ($(have_aac),yes)
aac_dir = $(DESTDIR)$(plugindir)/$(INPUT_PLUGIN_DIR)
all-local: $(aac_module)

libaac-policy.a: policy.o
	$(AR) rcs $@ $^

$(aac_module): $(srcdir)/aac/plugin.c $(srcdir)/file-info.c file-info.o \
		libaac-policy.a libinput-ffmpeg.a \
		$(srcdir)/input_plugin.map $(top_builddir)/libxmms/.libs/libxmms.so
	$(mkinstalldirs) $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) $(FFMPEG_CFLAGS) -shared $(LDFLAGS) \
		-Wl,-soname,libaac.so -Wl,--version-script=$(srcdir)/input_plugin.map \
		-o $@ $< file-info.o libaac-policy.a libinput-ffmpeg.a \
		-L$(top_builddir)/libxmms/.libs -lxmms $(FFMPEG_LIBS) $(GTK_LIBS)

install-exec-am: install-aac
.PHONY: install-aac uninstall-aac
install-aac: $(aac_module)
	$(mkinstalldirs) "$(aac_dir)"
	$(INSTALL_PROGRAM) $(aac_module) "$(aac_dir)/libaac.so"

uninstall-am: uninstall-aac
uninstall-aac:
	rm -f "$(aac_dir)/libaac.so"
endif

ifeq ($(have_ffaudio),yes)
ffaudio_dir = $(DESTDIR)$(plugindir)/$(INPUT_PLUGIN_DIR)
all-local: $(ffaudio_module)

ffaudio-plugin.o: $(srcdir)/ffaudio/plugin.c $(srcdir)/ffaudio/policy.h \
		$(srcdir)/ffmpeg/decoder.h $(srcdir)/file-info.h \
		$(srcdir)/file-info.c $(srcdir)/input-tags.h ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) $(FFMPEG_CFLAGS) -c $< -o $@

ffaudio-policy.o: $(srcdir)/ffaudio/policy.c $(srcdir)/ffaudio/policy.h \
		$(srcdir)/ffmpeg/probe.h $(srcdir)/ffmpeg/input.h ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) $(FFMPEG_CFLAGS) -c $< -o $@

$(ffaudio_module): ffaudio-plugin.o ffaudio-policy.o file-info.o \
		libinput-ffmpeg.a $(srcdir)/input_plugin.map \
		$(top_builddir)/libxmms/.libs/libxmms.so
	$(mkinstalldirs) $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -shared \
		-Wl,-soname,libffaudio.so \
		-Wl,--version-script=$(srcdir)/input_plugin.map \
		-o $@ ffaudio-plugin.o ffaudio-policy.o file-info.o \
		libinput-ffmpeg.a -L$(top_builddir)/libxmms/.libs -lxmms \
		$(FFMPEG_LIBS) $(GTK_LIBS)

install-exec-am: install-ffaudio
.PHONY: install-ffaudio uninstall-ffaudio
install-ffaudio: $(ffaudio_module)
	$(mkinstalldirs) "$(ffaudio_dir)"
	$(INSTALL_PROGRAM) $(ffaudio_module) "$(ffaudio_dir)/libffaudio.so"

uninstall-am: uninstall-ffaudio
uninstall-ffaudio:
	rm -f "$(ffaudio_dir)/libffaudio.so"
endif

probe.o: $(srcdir)/ffmpeg/probe.c $(srcdir)/ffmpeg/probe.h $(srcdir)/input-tags.h
decoder.o: $(srcdir)/ffmpeg/decoder.c $(srcdir)/ffmpeg/decoder.h
policy.o: $(srcdir)/aac/policy.c $(srcdir)/aac/policy.h $(srcdir)/ffmpeg/probe.h $(srcdir)/input-tags.h
probe.o decoder.o policy.o: $(srcdir)/ffmpeg/input.h ffmpeg.mk
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) $(FFMPEG_CFLAGS) -c $(filter %.c,$^) -o $@
endif

.PHONY: all-local clean-local distclean-local
all-local:
ifneq ($(have_aac),yes)
	rm -f $(aac_outputs)
endif
ifneq ($(have_ffaudio),yes)
	rm -f $(ffaudio_outputs)
endif
ifneq ($(have_ffmpeg),yes)
	rm -f $(ffmpeg_outputs)
endif
clean-local:
	rm -f $(audio_tags_outputs) $(aac_outputs) $(ffaudio_outputs) $(ffmpeg_outputs)
distclean-local:
	rm -f ffmpeg.mk
