#include <gtk/gtk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <stdlib.h>

#include "mini-wm.h"
#include "test-frame-timings-filter.h"

#include "../xmms/widget.h"
#include "../xmms/util.h"

static void surface_root_geometry(GtkWidget * widget, gint * x, gint * y,
				  guint * width, guint * height)
{
	GdkSurface *surface;
	GdkDisplay *display;
	Window root, child;
	int ox = 0, oy = 0, wx = 0, wy = 0;
	unsigned int border = 0, depth = 0;

	*x = *y = -1;
	*width = *height = 0;
	surface = gtk_native_get_surface(GTK_NATIVE(widget));
	if (!surface)
		return;
	display = gdk_surface_get_display(surface);
	if (!XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
				   GDK_SURFACE_XID(surface),
				   gdk_x11_display_get_xrootwindow(display),
				   0, 0, &ox, &oy, &child))
		return;
	*x = ox;
	*y = oy;
	XGetGeometry(GDK_DISPLAY_XDISPLAY(display), GDK_SURFACE_XID(surface),
		     &root, &wx, &wy, width, height, &border, &depth);
}

static void pump(void)
{
	gint i;

	for (i = 0; i < 50; i++)
	{
		g_usleep(2000);
		while (g_main_context_iteration(NULL, FALSE))
			;
	}
}

static GtkWidget *find_popover(GtkWidget * window)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(window); child;
	     child = gtk_widget_get_next_sibling(child))
		if (GTK_IS_POPOVER(child))
			return child;
	return NULL;
}

static void test_popup_window_uses_requested_coordinates(void)
{
	GtkWidget *popup;
	gint x = -1;
	gint y = -1;
	guint width = 0;
	guint height = 0;

	popup = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(popup), 25, 54);
	gtk_widget_realize(popup);

	util_show_popup_window_at(popup, 300, 250);
	while (!gtk_widget_get_mapped(popup))
		g_main_context_iteration(NULL, TRUE);

	surface_root_geometry(popup, &x, &y, &width, &height);
	g_test_message("popup origin: %d,%d (%ux%u)", x, y, width, height);
	g_assert_cmpint(x, ==, 300);
	g_assert_cmpint(y, ==, 250);

	gtk_window_destroy(GTK_WINDOW(popup));
}

/* A window shown through the helper must keep painting: queue_draw
 * after it is mapped has to reach a frame, or the skinned menu would
 * freeze after its first paint and stop responding visually. */
static gint paint_counter = 0;

static void count_paint(GtkDrawingArea * area, cairo_t *cr, gint width,
			gint height, gpointer data)
{
	paint_counter++;
}

static void test_popup_window_paints_after_show(void)
{
	GtkWidget *popup;
	GtkWidget *area;
	gint base;

	popup = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(popup), 25, 54);
	gtk_window_set_resizable(GTK_WINDOW(popup), FALSE);
	area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), count_paint,
				       NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(popup), area);
	gtk_widget_realize(popup);

	util_show_popup_window_at(popup, 300, 250);
	while (!gtk_widget_get_mapped(popup))
		g_main_context_iteration(NULL, TRUE);

	pump();
	base = paint_counter;
	g_test_message("paints after map: %d", base);
	g_assert_cmpint(base, >=, 1);

	gtk_widget_queue_draw(area);
	pump();
	gtk_widget_queue_draw(area);
	pump();
	g_test_message("paints after queue_draw: %d", paint_counter);
	g_assert_cmpint(paint_counter, >=, base + 2);

	gtk_window_destroy(GTK_WINDOW(popup));
}

static void test_popup_uses_requested_coordinates(void)
{
	GtkWidget *window;
	GtkWidget *popover;
	GMenu *menu;
	gint x = -1;
	gint y = -1;
	guint width = 0;
	guint height = 0;

	window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(window), 275, 116);
	gtk_widget_show(window);
	while (!gtk_widget_get_mapped(window))
		g_main_context_iteration(NULL, TRUE);

	menu = g_menu_new();
	g_menu_append(menu, "Test item", "pp.test");

	util_menu_popup(menu, 300, 250);
	pump();

	popover = find_popover(window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));

	surface_root_geometry(popover, &x, &y, &width, &height);
	g_test_message("popover: %d,%d %ux%u", x, y, width, height);
	g_assert_cmpint(300, >=, x - 8);
	g_assert_cmpint(300, <=, x + (gint) width + 8);
	g_assert_cmpint(250, >=, y - 8);
	g_assert_cmpint(250, <=, y + (gint) height + 8);

	gtk_popover_popdown(GTK_POPOVER(popover));
	pump();
	gtk_widget_unparent(popover);
	gtk_window_destroy(GTK_WINDOW(window));
	g_object_unref(menu);
}

/* --- mini window manager used to model real desktops ---
 * Shared implementation lives in mini-wm.c (also built as the
 * standalone process the interaction test spawns); this test drives it
 * in-process so the placement policy cannot drift between the two.
 */
static unsigned long wm_map_requests = 0;

static gboolean wm_take_over(void)
{
	return mini_wm_take_over();
}

static void wm_release(void)
{
	mini_wm_release();
}

static void wm_handle(XEvent * ev)
{
	if (ev->type == MapRequest)
		wm_map_requests++;
	mini_wm_handle(ev);
}

static gboolean wm_window_viewable(Window xid)
{
	XWindowAttributes wa;

	if (!mini_wm_dpy || xid == None)
		return FALSE;
	if (!XGetWindowAttributes(mini_wm_dpy, xid, &wa))
		return FALSE;
	return wa.map_state == IsViewable;
}

/* Process pending WM events and let GTK deliver its X requests, so the
 * WM's placement decision is visible before we measure. */
#define WM_SETTLE_ROUNDS 50
#define WM_SETTLE_PAUSE_US 2000

static void wm_pump(void)
{
	GdkDisplay *display = gdk_display_get_default();

	if (display)
		XSync(gdk_x11_display_get_xdisplay(display), False);
	while (XPending(mini_wm_dpy))
	{
		XEvent ev;

		XNextEvent(mini_wm_dpy, &ev);
		wm_handle(&ev);
	}
	XSync(mini_wm_dpy, False);
	g_usleep(WM_SETTLE_PAUSE_US);
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void wm_settle(void)
{
	gint i;

	for (i = 0; i < WM_SETTLE_ROUNDS; i++)
		wm_pump();
}

static void test_transient_popup_window_survives_wm_placement(void)
{
	GtkWidget *parent;
	GtkWidget *popup;
	GdkDisplay *display;
	Display *xdpy;
	Window popup_xid = None;
	Window child;
	int x = -1, y = -1;
	guint width = 0, height = 0;
	unsigned int border = 0, depth = 0;
	gint i;

	if (!wm_take_over())
	{
		g_test_skip("another window manager owns the screen");
		return;
	}

	parent = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(parent), 275, 116);
	gtk_widget_show(parent);
	while (!gtk_widget_get_mapped(parent))
		g_main_context_iteration(NULL, TRUE);
	wm_settle();

	popup = gtk_window_new();
	gtk_window_set_decorated(GTK_WINDOW(popup), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(popup), GTK_WINDOW(parent));
	gtk_window_set_resizable(GTK_WINDOW(popup), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(popup), 25, 54);
	gtk_widget_realize(popup);

	/* playlist_popup() places skinned menus through this helper; GDK
	 * X11 re-asserts its tracked geometry at map time when a window
	 * manager is present, so a pre-show move does not survive. */
	util_show_popup_window_at(popup, 300, 250);
	wm_settle();

	display = gdk_display_get_default();
	xdpy = gdk_x11_display_get_xdisplay(display);
	popup_xid = GDK_SURFACE_XID(gtk_native_get_surface(GTK_NATIVE(popup)));

	for (i = 0; i < WM_SETTLE_ROUNDS && !wm_window_viewable(popup_xid);
	     i++)
		wm_pump();

	if (!XTranslateCoordinates(xdpy, popup_xid,
				   gdk_x11_display_get_xrootwindow(display),
				   0, 0, &x, &y, &child))
	{
		x = y = -1;
	}
	else
	{
		Window root = None;
		int gx = 0, gy = 0;

		if (!XGetGeometry(xdpy, popup_xid, &root, &gx, &gy,
				  &width, &height, &border, &depth))
			x = y = -1;
	}
	g_test_message("transient popup origin under WM: %d,%d "
		       "(%ux%u, %lu map requests seen)",
		       x, y, width, height, wm_map_requests);
	g_assert_cmpint(abs(x - 300), <=, 2);
	g_assert_cmpint(abs(y - 250), <=, 2);

	gtk_window_destroy(GTK_WINDOW(popup));
	gtk_window_destroy(GTK_WINDOW(parent));
	wm_release();
}

int main(int argc, char **argv)
{
	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	test_ignore_frame_timings_warning();

	g_test_add_func("/popup-position/popup-window-uses-requested-coordinates",
			test_popup_window_uses_requested_coordinates);
	g_test_add_func("/popup-position/popup-window-paints-after-show",
			test_popup_window_paints_after_show);
	g_test_add_func("/popup-position/uses-requested-coordinates",
			test_popup_uses_requested_coordinates);
	g_test_add_func("/popup-position/transient-popup-window-survives-wm-placement",
			test_transient_popup_window_survives_wm_placement);

	return g_test_run();
}
