#include "vis_window_icon.h"

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib/gstdio.h>
#include <string.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#endif

static const guint icon_sizes[] = { 16, 32, 48, 64, 128 };
static const guint launcher_icon_sizes[] = {
	16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256, 512
};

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

static gchar *launcher_executable(void)
{
	gchar *executable = g_file_read_link("/proc/self/exe", NULL);

	if (executable &&
	    g_file_test(executable, G_FILE_TEST_IS_EXECUTABLE))
		return executable;
	g_free(executable);
	return g_strdup("xmms-vis");
}

static gboolean bundled_data_dir(const gchar *dir)
{
	const gchar *bundled[] = { g_getenv("APPDIR"), g_getenv("SNAP") };
	guint i;

	for (i = 0; i < G_N_ELEMENTS(bundled); i++)
	{
		gsize length;

		if (!bundled[i] || !*bundled[i])
			continue;
		length = strlen(bundled[i]);
		if (!strncmp(dir, bundled[i], length) &&
		    (dir[length] == '\0' || dir[length] == '/'))
			return TRUE;
	}
	return FALSE;
}

static gboolean system_launcher_entry_exists(const gchar *app_id)
{
	gchar *filename = g_strdup_printf("%s.desktop", app_id);
	const gchar *const *dirs = g_get_system_data_dirs();
	gboolean exists = FALSE;
	guint i;

	for (i = 0; dirs[i] && !exists; i++)
	{
		gchar *path;

		if (bundled_data_dir(dirs[i]))
			continue;
		path = g_build_filename(dirs[i], "applications", filename,
					NULL);
		if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
			exists = TRUE;
		g_free(path);
	}
	g_free(filename);
	return exists;
}

static void ensure_launcher_icons(const gchar *app_id,
				  const gchar *icon_path, gint64 source_mtime)
{
	GdkPixbuf *source;
	GError *error = NULL;
	guint i;
	gboolean wrote = FALSE;

	source = gdk_pixbuf_new_from_file(icon_path, &error);
	if (!source)
	{
		g_warning("xmms-vis: cannot load launcher icon %s: %s",
			  icon_path,
			  error ? error->message : "unknown error");
		g_clear_error(&error);
		return;
	}
	for (i = 0; i < G_N_ELEMENTS(launcher_icon_sizes); i++)
	{
		guint size = launcher_icon_sizes[i];
		gchar *relative = g_strdup_printf(
			"icons/hicolor/%ux%u/apps/%s.png", size, size,
			app_id);
		gchar *target = g_build_filename(g_get_user_data_dir(),
						 relative, NULL);
		GStatBuf stat_buf;
		gboolean fresh = g_stat(target, &stat_buf) == 0 &&
				 stat_buf.st_mtime >= source_mtime;

		g_free(relative);
		if (!fresh)
		{
			GdkPixbuf *scaled = gdk_pixbuf_scale_simple(
				source, size, size, GDK_INTERP_HYPER);
			gchar *directory = g_path_get_dirname(target);

			g_mkdir_with_parents(directory, 0755);
			g_free(directory);
			if (!gdk_pixbuf_save(scaled, target, "png", &error,
					     NULL))
			{
				g_warning("xmms-vis: cannot write icon %s: %s",
					  target,
					  error ? error->message :
						  "unknown error");
				g_clear_error(&error);
			}
			else
				wrote = TRUE;
			g_object_unref(scaled);
		}
		g_free(target);
	}
	g_object_unref(source);
	if (wrote)
		g_debug("xmms-vis: updated launcher icons under %s",
			g_get_user_data_dir());
}

void vis_window_icon_ensure_launcher(const gchar *app_id, const gchar *name,
				     const gchar *description,
				     const gchar *icon_path)
{
	GStatBuf source_stat;
	gint64 source_mtime = 0;
	gchar *directory;
	gchar *filename;
	gchar *desktop_path;
	gchar *contents;
	gchar *existing = NULL;
	gchar *executable;
	const gchar *display_name;
	const gchar *comment;

	if (!app_id || !*app_id || !icon_path || !*icon_path)
		return;
	if (system_launcher_entry_exists(app_id))
		return;
	if (g_stat(icon_path, &source_stat) == 0)
		source_mtime = source_stat.st_mtime;
	display_name = (name && *name) ? name : app_id;
	comment = (description && *description) ? description : display_name;
	executable = launcher_executable();
	contents = g_strdup_printf(
		"[Desktop Entry]\n"
		"Name=%s\n"
		"GenericName=Music Visualizer\n"
		"Comment=%s\n"
		"Exec=%s\n"
		"Icon=%s\n"
		"Terminal=false\n"
		"Type=Application\n"
		"Categories=AudioVideo;Audio;\n"
		"NoDisplay=true\n"
		"StartupNotify=false\n"
		"StartupWMClass=%s\n",
		display_name, comment, executable, app_id, app_id);
	g_free(executable);
	directory = g_build_filename(g_get_user_data_dir(), "applications",
				     NULL);
	filename = g_strdup_printf("%s.desktop", app_id);
	desktop_path = g_build_filename(directory, filename, NULL);
	g_mkdir_with_parents(directory, 0755);
	if (!g_file_get_contents(desktop_path, &existing, NULL, NULL) ||
	    g_strcmp0(existing, contents) != 0)
	{
		GError *write_error = NULL;

		if (!g_file_set_contents(desktop_path, contents, -1,
					 &write_error))
		{
			g_warning("xmms-vis: cannot write launcher entry %s: %s",
				  desktop_path,
				  write_error ? write_error->message :
						"unknown error");
			g_clear_error(&write_error);
		}
	}
	ensure_launcher_icons(app_id, icon_path, source_mtime);
	g_free(existing);
	g_free(desktop_path);
	g_free(filename);
	g_free(directory);
	g_free(contents);
}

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
