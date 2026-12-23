lib_LTLIBRARIES = libcoverviewerxp.la

libdir = $(plugindir)/$(GENERAL_PLUGIN_DIR)

libcoverviewerxp_la_LDFLAGS = @PLUGIN_LDFLAGS@
libcoverviewerxp_la_LIBADD = @GTK_LIBS@ @PTHREAD_LIBS@ ../../Input/libaudio-tags.a -lgmodule-2.0

libcoverviewerxp_la_SOURCES = \
	cvr_plugin.c \
	cvr_ui.h \
	cvr_config.c cvr_config.h \
	cvr_paths.c cvr_paths.h \
	cvr_lrc.c cvr_lrc.h \
	cvr_metadata.c cvr_metadata.h \
	cvr_id3.c \
	cvr_ogg.c \
	cvr_covers.c cvr_covers.h \
	cvr_cover_ops.c \
	cvr_draw.c cvr_draw.h \
	cvr_state.c \
	cvr_window.c \
	cvr_menu.c \
	cvr_dialogs.c \
	cvr_manager.c \
	cvr_editor.c

coverviewerxpdatadir = $(datadir)/xmms/coverviewerxp
coverviewerxpdata_DATA = \
	assets/empty_cover.jpg \
	assets/lyrics_yes.png \
	assets/lyrics_no.png

EXTRA_DIST = $(coverviewerxpdata_DATA)

INCLUDES = @GTK_CFLAGS@ @XMMS_DEFINES@ -I$(top_builddir)/intl \
	-I$(top_srcdir) -I$(top_srcdir)/libxmms -I$(top_srcdir)/xmms
