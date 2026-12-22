bin_PROGRAMS = xmms-vis

xmms_vis_LDFLAGS = @XMMS_PORTABLE_RPATH@

xmms_vis_LDADD = @GTK_LIBS@ $(top_builddir)/libxmms/libxmms.la \
	$(top_builddir)/xmms/libgtktheme.a @LTLIBINTL@ -lgmodule-2.0 -lepoxy -lX11

xmms_vis_SOURCES = main.c \
	frame_poll.c frame_poll.h \
	vis_host.c vis_host.h \
	vis_gl.c vis_gl.h \
	vis_window.c vis_window.h \
	vis_window_icon.c vis_window_icon.h \
	vis_keep_awake.c vis_keep_awake.h

EXTRA_DIST = \
	vis_plugin_gl.c \
	vis_plugin_gl.h \
	vis_plugin_egl.c \
	vis_plugin_egl.h

INCLUDES = @GTK_CFLAGS@ @XMMS_DEFINES@ \
	-I$(top_builddir)/intl -I$(top_builddir)/xmms \
	-I$(top_srcdir) -I$(top_srcdir)/libxmms -I$(top_srcdir)/xmms
