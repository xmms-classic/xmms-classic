bin_PROGRAMS = xmms-prefs

xmms_prefs_LDFLAGS = @XMMS_PORTABLE_RPATH@

xmms_prefs_LDADD = @GTK_LIBS@ $(top_builddir)/libxmms/libxmms.la \
	$(top_builddir)/xmms/libbitmapfont.a \
	$(top_builddir)/xmms/libgtktheme.a @LTLIBINTL@ -lm -lz

xmms_prefs_SOURCES = main.c \
	prefs_about.c prefs_about.h \
	prefs_client.c prefs_client.h \
	prefs_equalizer.c prefs_equalizer.h \
	prefs_font.c prefs_font.h \
	prefs_options.c prefs_options.h \
	prefs_plugin.c prefs_plugin.h \
	prefs_vis.c prefs_vis.h \
	prefs_window.c prefs_window.h \
	prefplugin.c prefplugin.h

INCLUDES = @GTK_CFLAGS@ @XMMS_DEFINES@ \
	-I$(top_builddir)/intl -I$(top_builddir)/xmms \
	-I$(top_srcdir) -I$(top_srcdir)/libxmms -I$(top_srcdir)/xmms
