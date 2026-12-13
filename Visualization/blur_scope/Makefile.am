lib_LTLIBRARIES = libbscope.la

libdir = $(plugindir)/$(VISUALIZATION_PLUGIN_DIR)

libbscope_la_LDFLAGS = @PLUGIN_LDFLAGS@
libbscope_la_LIBADD = @GTK_LIBS@ @PTHREAD_LIBS@

COMMON_SRC = blur_scope.c blur_scope.h config.c

EXTRA_DIST = xmms_logo.xpm

libbscope_la_SOURCES = $(COMMON_SRC)

INCLUDES = @GTK_CFLAGS@ -I$(top_builddir)/intl -I$(top_srcdir)
