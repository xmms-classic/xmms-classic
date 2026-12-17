visclientdir = $(plugindir)/VisClient

if HAVE_OPENGL_EGL

visclientltlibs = libopengl_spectrum_vis.la
visclientsources = opengl_spectrum.c bars.c bars.h direct_gl.c direct_gl.h

else

visclientltlibs =
visclientsources =

endif

EXTRA_DIST = opengl_spectrum.c bars.c bars.h direct_gl.c direct_gl.h

visclient_LTLIBRARIES = $(visclientltlibs)

libopengl_spectrum_vis_la_LDFLAGS = @VIS_CLIENT_LDFLAGS@
libopengl_spectrum_vis_la_LIBADD = @GLIB_LIBS@ @WAYLAND_CLIENT_LIBS@ \
	@OPENGL_LIBS@ @OPENGL_EGL_LIBS@ @LTLIBINTL@ -lepoxy -lm

libopengl_spectrum_vis_la_SOURCES = $(visclientsources)

INCLUDES = @GLIB_CFLAGS@ @WAYLAND_CLIENT_CFLAGS@ @XMMS_DEFINES@ \
	-I$(top_builddir)/intl -I$(top_srcdir) -I$(top_srcdir)/libxmms \
	-I$(top_srcdir)/xmms -I$(top_srcdir)/vis

vis_plugin_gl.lo: $(top_srcdir)/vis/vis_plugin_gl.c $(top_srcdir)/vis/vis_plugin_gl.h
	$(LTCOMPILE) -c -o $@ $(top_srcdir)/vis/vis_plugin_gl.c

vis_plugin_egl.lo: $(top_srcdir)/vis/vis_plugin_egl.c $(top_srcdir)/vis/vis_plugin_egl.h
	$(LTCOMPILE) -c -o $@ $(top_srcdir)/vis/vis_plugin_egl.c
