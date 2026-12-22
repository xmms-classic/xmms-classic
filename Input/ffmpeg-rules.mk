include ffmpeg.mk

ffmpeg.mk: $(srcdir)/ffmpeg.mk.in $(top_builddir)/config.status
	cd $(top_builddir) && $(SHELL) ./config.status Input/ffmpeg.mk

ifeq ($(have_ffmpeg),yes)
all-local: libinput-ffmpeg.a

libinput-ffmpeg.a: probe.o decoder.o
	$(AR) rcs $@ $^

ifeq ($(have_aac),yes)
all-local: libaac-policy.a

libaac-policy.a: policy.o
	$(AR) rcs $@ $^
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
clean-local:
	rm -f probe.o decoder.o policy.o libinput-ffmpeg.a libaac-policy.a
distclean-local:
	rm -f ffmpeg.mk
