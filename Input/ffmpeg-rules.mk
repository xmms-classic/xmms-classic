include ffmpeg.mk

ffmpeg.mk: $(srcdir)/ffmpeg.mk.in $(top_builddir)/config.status
	cd $(top_builddir) && $(SHELL) ./config.status Input/ffmpeg.mk

aac_module = aac/.libs/libaac.so
aac_outputs = $(aac_module) policy.o libaac-policy.a file-info.o
ffmpeg_outputs = probe.o decoder.o libinput-ffmpeg.a

ifeq ($(have_ffmpeg),yes)
all-local: libinput-ffmpeg.a

libinput-ffmpeg.a: probe.o decoder.o
	$(AR) rcs $@ $^

ifeq ($(have_aac),yes)
aac_dir = $(DESTDIR)$(plugindir)/$(INPUT_PLUGIN_DIR)
all-local: $(aac_module)

libaac-policy.a: policy.o
	$(AR) rcs $@ $^

file-info.o: $(srcdir)/file-info.c $(srcdir)/file-info.h \
		$(srcdir)/input-tags.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -I$(top_srcdir) -I$(top_builddir) \
		$(GTK_CFLAGS) -c $< -o $@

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
ifneq ($(have_ffmpeg),yes)
	rm -f $(ffmpeg_outputs)
endif
clean-local:
	rm -f $(aac_outputs) $(ffmpeg_outputs)
distclean-local:
	rm -f ffmpeg.mk
