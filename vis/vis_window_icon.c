#include "vis_window_icon.h"

#include <gdk-pixbuf/gdk-pixbuf.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#endif

static const guint icon_sizes[] = { 16, 32, 48, 64, 128 };

#ifdef GDK_WINDOWING_X11
static unsigned long visual_channel(unsigned char value, unsigned long mask)
{
	unsigned long remaining = mask;
	int bits = 0, shift = 0;

	if (!mask)
		return 0;
	while (!(remaining & 1))
	{
		remaining >>= 1;
		shift++;
	}
	while (remaining & 1)
	{
		remaining >>= 1;
		bits++;
	}
	return ((unsigned long) value * ((1UL << bits) - 1) / 255) << shift;
}

static void set_net_wm_icon(Display *dpy, Window xwin, GdkPixbuf *source)
{
	GArray *data = g_array_new(FALSE, FALSE, sizeof (glong));
	guint i;

	for (i = 0; i < G_N_ELEMENTS(icon_sizes); i++)
	{
		GdkPixbuf *pixbuf = gdk_pixbuf_scale_simple(
			source, icon_sizes[i], icon_sizes[i], GDK_INTERP_HYPER);
		gint width = gdk_pixbuf_get_width(pixbuf);
		gint height = gdk_pixbuf_get_height(pixbuf);
		gint n_channels = gdk_pixbuf_get_n_channels(pixbuf);
		gboolean has_alpha = gdk_pixbuf_get_has_alpha(pixbuf);
		gint rowstride = gdk_pixbuf_get_rowstride(pixbuf);
		const guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
		glong w = width, h = height;
		gint x, y;

		g_array_append_val(data, w);
		g_array_append_val(data, h);
		for (y = 0; y < height; y++)
		{
			const guchar *row = pixels + y * rowstride;

			for (x = 0; x < width; x++)
			{
				const guchar *p = row + x * n_channels;
				glong argb = has_alpha ? p[3] : 0xff;

				argb = (argb << 24) | ((glong) p[0] << 16) |
					((glong) p[1] << 8) | p[2];
				g_array_append_val(data, argb);
			}
		}
		g_object_unref(pixbuf);
	}
	XChangeProperty(dpy, xwin, XInternAtom(dpy, "_NET_WM_ICON", FALSE),
			XA_CARDINAL, 32, PropModeReplace,
			(unsigned char *) data->data, data->len);
	g_array_free(data, TRUE);
}

static void set_legacy_icons(Display *dpy, Window xwin, GdkPixbuf *source)
{
	GdkPixbuf *mini = gdk_pixbuf_scale_simple(source, 16, 16,
						  GDK_INTERP_HYPER);
	Window root = DefaultRootWindow(dpy);
	int screen = DefaultScreen(dpy);
	gint width = gdk_pixbuf_get_width(mini);
	gint height = gdk_pixbuf_get_height(mini);
	gint n_channels = gdk_pixbuf_get_n_channels(mini);
	gint rowstride = gdk_pixbuf_get_rowstride(mini);
	gboolean has_alpha = gdk_pixbuf_get_has_alpha(mini);
	const guchar *pixels = gdk_pixbuf_get_pixels(mini);
	XImage *image;
	Pixmap icon_pixmap, mask_pixmap;
	GC gc;
	XWMHints *wm_hints;
	Atom atom;
	gulong property[2];
	gint x, y;

	image = XCreateImage(dpy, DefaultVisual(dpy, screen),
			     DefaultDepth(dpy, screen), ZPixmap, 0, NULL,
			     width, height, 32, 0);
	if (!image)
	{
		g_object_unref(mini);
		return;
	}
	image->data = g_malloc0(image->bytes_per_line * height);
	for (y = 0; y < height; y++)
	{
		const guchar *row = pixels + y * rowstride;

		for (x = 0; x < width; x++)
		{
			const guchar *p = row + x * n_channels;

			XPutPixel(image, x, y,
				  visual_channel(
					  p[0],
					  DefaultVisual(dpy, screen)->red_mask) |
					  visual_channel(
						  p[1],
						  DefaultVisual(dpy,
								screen)
							  ->green_mask) |
					  visual_channel(
						  p[2],
						  DefaultVisual(dpy,
								screen)
							  ->blue_mask));
		}
	}
	icon_pixmap = XCreatePixmap(dpy, root, width, height,
				    DefaultDepth(dpy, screen));
	gc = XCreateGC(dpy, icon_pixmap, 0, NULL);
	XPutImage(dpy, icon_pixmap, gc, image, 0, 0, 0, 0, width, height);
	XFreeGC(dpy, gc);
	XDestroyImage(image);

	{
		gint row_bytes = (width + 7) / 8;
		gchar *bits = g_malloc0(row_bytes * height);

		for (y = 0; y < height; y++)
		{
			const guchar *row = pixels + y * rowstride;

			for (x = 0; x < width; x++)
			{
				const guchar *p = row + x * n_channels;
				gboolean opaque = !has_alpha || p[3];

				if (opaque)
					bits[y * row_bytes + (x >> 3)] |=
						0x80 >> (x & 7);
			}
		}
		mask_pixmap = XCreateBitmapFromData(dpy, root, bits, width,
						    height);
		g_free(bits);
	}
	g_object_unref(mini);

	atom = XInternAtom(dpy, "KWM_WIN_ICON", FALSE);
	property[0] = icon_pixmap;
	property[1] = mask_pixmap;
	XChangeProperty(dpy, xwin, atom, atom, 32, PropModeReplace,
			(unsigned char *) property, 2);

	wm_hints = XGetWMHints(dpy, xwin);
	if (!wm_hints)
		wm_hints = XAllocWMHints();
	if (wm_hints)
	{
		wm_hints->flags |= IconPixmapHint | IconMaskHint;
		wm_hints->icon_pixmap = icon_pixmap;
		wm_hints->icon_mask = mask_pixmap;
		XSetWMHints(dpy, xwin, wm_hints);
		XFree(wm_hints);
	}
}
#endif

void vis_window_icon_apply(GtkWidget *window, const gchar *icon_path)
{
	GdkPixbuf *source;
	GError *error = NULL;
#ifdef GDK_WINDOWING_X11
	GdkSurface *surface;
	Display *dpy;
#endif

	if (!window || !icon_path || !*icon_path)
		return;
	source = gdk_pixbuf_new_from_file(icon_path, &error);
	if (!source)
	{
		g_warning("xmms-vis: cannot load icon %s: %s", icon_path,
			  error ? error->message : "unknown error");
		g_clear_error(&error);
		return;
	}
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(gtk_widget_get_display(window)))
	{
		surface = gtk_native_get_surface(GTK_NATIVE(window));
		if (surface && GDK_IS_X11_SURFACE(surface))
		{
			dpy = GDK_DISPLAY_XDISPLAY(gdk_surface_get_display(
				surface));
			set_net_wm_icon(dpy, GDK_SURFACE_XID(surface),
					source);
			set_legacy_icons(dpy, GDK_SURFACE_XID(surface),
					 source);
		}
	}
#endif
	g_object_unref(source);
}
