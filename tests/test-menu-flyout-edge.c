#include <gtk/gtk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

#include "test-frame-timings-filter.h"

#include "../xmms/flyout_menu.h"
#include "../xmms/util_menu.h"

static GtkWidget *test_window = NULL;
static gint screen_width, screen_height;
static gint screen_scale = 1;

static gint root_coord(gint logical)
{
	return logical * screen_scale;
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

static GtkWidget *find_button(GtkWidget * widget, const gchar * text)
{
	GtkWidget *child, *parent, *found;

	if (GTK_IS_LABEL(widget) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) == 0)
	{
		parent = gtk_widget_get_parent(widget);
		while (parent && !GTK_IS_BUTTON(parent))
			parent = gtk_widget_get_parent(parent);
		return parent;
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_button(child, text);
		if (found)
			return found;
	}
	return NULL;
}

static gboolean widget_has_label(GtkWidget * widget, const gchar * text)
{
	GtkWidget *child;

	if (GTK_IS_LABEL(widget) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) == 0)
		return TRUE;
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
		if (widget_has_label(child, text))
			return TRUE;
	return FALSE;
}

static GtkWidget *find_popover_with_label(GtkWidget * widget,
					  const gchar * label)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_popover_with_label(child, label);
		if (found)
			return found;
	}
	if (GTK_IS_POPOVER(widget) && gtk_widget_get_mapped(widget) &&
	    widget_has_label(widget, label))
		return widget;
	return NULL;
}

static GtkEventController *find_controller(GtkWidget * widget, GType type)
{
	GListModel *controllers = gtk_widget_observe_controllers(widget);
	GtkEventController *match = NULL;
	guint i, n = g_list_model_get_n_items(controllers);

	for (i = 0; i < n; i++)
	{
		GObject *controller = g_list_model_get_item(controllers, i);

		if (G_TYPE_CHECK_INSTANCE_TYPE(controller, type) &&
		    gtk_event_controller_get_widget(
			    GTK_EVENT_CONTROLLER(controller)) == widget)
			match = GTK_EVENT_CONTROLLER(controller);
		g_object_unref(controller);
		if (match)
			break;
	}
	g_object_unref(controllers);
	return match;
}

static void hover_button(GtkWidget * button)
{
	GtkEventController *motion = find_controller(
		button, GTK_TYPE_EVENT_CONTROLLER_MOTION);

	g_assert_nonnull(motion);
	g_signal_emit_by_name(motion, "enter", 0.0, 0.0);
	g_usleep(350 * 1000);
	pump();
}

static void surface_rect(GtkWidget * popover, GdkRectangle * rect)
{
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(popover));
	GdkDisplay *display = gdk_surface_get_display(surface);
	gint scale = MAX(gdk_surface_get_scale_factor(surface), 1);
	Window root, child;
	int ox = 0, oy = 0, x = 0, y = 0;
	unsigned int width = 0, height = 0, border = 0, depth = 0;

	g_assert_true(XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
		GDK_SURFACE_XID(surface),
		gdk_x11_display_get_xrootwindow(display), 0, 0,
		&ox, &oy, &child));
	g_assert_true(XGetGeometry(GDK_DISPLAY_XDISPLAY(display),
		GDK_SURFACE_XID(surface), &root, &x, &y,
		&width, &height, &border, &depth));
	rect->x = ox / scale;
	rect->y = oy / scale;
	rect->width = (gint) width / scale;
	rect->height = (gint) height / scale;
}

static void widget_rect(GtkWidget * widget, GdkRectangle * rect)
{
	GtkWidget *native = GTK_WIDGET(gtk_widget_get_native(widget));
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(native));
	GdkDisplay *display = gdk_surface_get_display(surface);
	graphene_rect_t bounds;
	Window root, child;
	int ox = 0, oy = 0;
	gint scale;

	g_assert_true(XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
		GDK_SURFACE_XID(surface),
		gdk_x11_display_get_xrootwindow(display), 0, 0,
		&ox, &oy, &child));
	g_assert_true(gtk_widget_compute_bounds(widget, native, &bounds));
	scale = MAX(gdk_surface_get_scale_factor(surface), 1);
	rect->x = ox / scale + (gint) (bounds.origin.x + 0.5);
	rect->y = oy / scale + (gint) (bounds.origin.y + 0.5);
	rect->width = (gint) (bounds.size.width + 0.5);
	rect->height = (gint) (bounds.size.height + 0.5);
}

static void popover_content_rect(GtkWidget * popover, GdkRectangle * rect)
{
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(popover));
	GdkDisplay *display = gdk_surface_get_display(surface);
	GtkWidget *box = gtk_popover_get_child(GTK_POPOVER(popover));
	graphene_rect_t bounds;
	Window root, child;
	int ox = 0, oy = 0;
	gint scale = MAX(gdk_surface_get_scale_factor(surface), 1);

	g_assert_true(XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
		GDK_SURFACE_XID(surface),
		gdk_x11_display_get_xrootwindow(display), 0, 0,
		&ox, &oy, &child));
	g_assert_true(gtk_widget_compute_bounds(box, popover, &bounds));
	rect->x = ox / scale + (gint) (bounds.origin.x + 0.5);
	rect->y = oy / scale + (gint) (bounds.origin.y + 0.5);
	rect->width = (gint) (bounds.size.width + 0.5);
	rect->height = (gint) (bounds.size.height + 0.5);
}

static GMenu *make_edge_menu(void)
{
	GMenu *menu = g_menu_new(), *branch = g_menu_new();
	gint i;

	g_menu_append(menu, "Main", "mw.test");
	for (i = 0; i < 4; i++)
	{
		gchar *label = g_strdup_printf("Sub %d", i + 1);

		g_menu_append(branch, label, "mw.test");
		g_free(label);
	}
	g_menu_append_submenu(menu, "Submenu", G_MENU_MODEL(branch));
	g_object_unref(branch);
	return menu;
}

static void test_edge_placement(void)
{
	GtkWidget *root = NULL, *trigger, *child;
	GdkRectangle root_rect, child_rect, surface;
	GMenu *menu = make_edge_menu();

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       NULL, root_coord(screen_width - 10),
			       root_coord(100));
	pump();
	trigger = find_button(root, "Submenu");
	hover_button(trigger);
	child = find_popover_with_label(test_window, "Sub 1");
	g_assert_nonnull(child);
	popover_content_rect(root, &root_rect);
	popover_content_rect(child, &child_rect);
	surface_rect(child, &surface);
	g_test_message("right edge child %d,%d %dx%d root %d,%d",
		       child_rect.x, child_rect.y, child_rect.width,
		       child_rect.height, root_rect.x, root_rect.y);
	g_assert_cmpint(child_rect.x, >=, -8);
	g_assert_cmpint(child_rect.x + child_rect.width, <=,
			screen_width + 8);
	g_assert_cmpint(surface.x, >=, -8);
	g_assert_cmpint(surface.x + surface.width, <=, screen_width + 8);
	g_assert_cmpint(child_rect.x, <, root_rect.x);
	g_assert_cmpint(ABS((child_rect.x + child_rect.width) - root_rect.x),
			<=, 2);

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       NULL, root_coord(100),
			       root_coord(screen_height - 10));
	pump();
	trigger = find_button(root, "Submenu");
	hover_button(trigger);
	child = find_popover_with_label(test_window, "Sub 1");
	g_assert_nonnull(child);
	popover_content_rect(root, &root_rect);
	popover_content_rect(child, &child_rect);
	surface_rect(child, &surface);
	g_test_message("bottom edge child %d,%d %dx%d root %d,%d",
		       child_rect.x, child_rect.y, child_rect.width,
		       child_rect.height, root_rect.x, root_rect.y);
	g_assert_cmpint(child_rect.y, >, screen_height / 2);
	g_assert_cmpint(child_rect.y, <, root_rect.y);
	g_assert_cmpint(child_rect.y, >=, 0);
	g_assert_cmpint(child_rect.y + child_rect.height, <=,
			screen_height + 1);
	g_assert_cmpint(surface.y, >=, -8);
	g_assert_cmpint(surface.y + surface.height, <=, screen_height + 8);

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       NULL, root_coord(10), root_coord(10));
	pump();
	trigger = find_button(root, "Submenu");
	hover_button(trigger);
	child = find_popover_with_label(test_window, "Sub 1");
	g_assert_nonnull(child);
	popover_content_rect(root, &root_rect);
	popover_content_rect(child, &child_rect);
	g_test_message("top-left child %d,%d %dx%d root %d,%d",
		       child_rect.x, child_rect.y, child_rect.width,
		       child_rect.height, root_rect.x, root_rect.y);
	g_assert_cmpint(child_rect.x, >=, 0);
	g_assert_cmpint(child_rect.y, >=, 0);
	g_assert_cmpint(child_rect.x + child_rect.width, <=, screen_width + 8);
	g_assert_cmpint(child_rect.y + child_rect.height, <=,
			screen_height + 8);
	g_assert_cmpint(child_rect.x, >, root_rect.x);
	g_assert_cmpint(ABS(child_rect.x -
			    (root_rect.x + root_rect.width)), <=, 2);
	gtk_popover_popdown(GTK_POPOVER(root));
	pump();
	gtk_widget_unparent(root);
	g_object_unref(menu);
}

static void test_child_anchor_placement(void)
{
	GtkWidget *anchor = gtk_drawing_area_new();
	GtkWidget *root = NULL, *trigger, *child;
	GdkRectangle anchor_rect, root_rect, child_rect;
	GMenu *menu = make_edge_menu();

	gtk_window_set_child(GTK_WINDOW(test_window), anchor);
	pump();
	widget_rect(anchor, &anchor_rect);
	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), anchor, NULL,
			       root_coord(anchor_rect.x + 80),
			       root_coord(anchor_rect.y + 40));
	pump();
	trigger = find_button(root, "Submenu");
	hover_button(trigger);
	child = find_popover_with_label(test_window, "Sub 1");
	g_assert_nonnull(child);
	popover_content_rect(root, &root_rect);
	popover_content_rect(child, &child_rect);
	g_assert_cmpint(child_rect.x, >, root_rect.x);
	g_assert_cmpint(ABS(child_rect.x -
			    (root_rect.x + root_rect.width)), <=, 2);
	gtk_popover_popdown(GTK_POPOVER(root));
	pump();
	gtk_widget_unparent(root);
	gtk_window_set_child(GTK_WINDOW(test_window), NULL);
	pump();
	g_object_unref(menu);
}

static void move_pointer(Display *display, GtkWidget *widget)
{
	GdkRectangle rect;

	if (widget)
	{
		widget_rect(widget, &rect);
		XTestFakeMotionEvent(display, -1,
				     root_coord(rect.x + rect.width / 2),
				     root_coord(rect.y + rect.height / 2), 0);
	}
	else
		XTestFakeMotionEvent(display, -1,
				     root_coord(screen_width - 5),
				     root_coord(5), 0);
	XSync(display, False);
	for (gint i = 0; i < 5; i++)
		pump();
}

static void count_activation(GSimpleAction *action, GVariant *parameter,
			     gpointer data)
{
	gint *count = data;

	(void) action;
	(void) parameter;
	(*count)++;
}

static void test_menu_dismissal(gconstpointer data)
{
	Display *display = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
	gboolean flyout = GPOINTER_TO_INT(data);
	GMenu *menu = g_menu_new(), *options = g_menu_new(), *shade = g_menu_new();
	GtkWidget *root = NULL, *middle, *child;
	GSimpleActionGroup *group = g_simple_action_group_new();
	GSimpleAction *action = g_simple_action_new("test", NULL);
	gint activations = 0;

	g_signal_connect(action, "activate", G_CALLBACK(count_activation), &activations);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);
	util_menu_set_action_group("mw", G_ACTION_GROUP(group));
	g_menu_append(shade, "Player", "mw.test");
	g_menu_append_submenu(options, "WindowShade", G_MENU_MODEL(shade));
	g_menu_append_submenu(menu, "Options", G_MENU_MODEL(options));
	for (gint i = 0; i < 4; i++)
	{
		if (flyout)
			util_menu_popup_flyout(&root, G_MENU_MODEL(menu),
				test_window, G_ACTION_GROUP(group),
				root_coord(100), root_coord(100));
		else
			util_menu_popup(menu, root_coord(100),
					root_coord(100));
		pump();
		root = find_popover_with_label(test_window, "Options");
		g_assert_nonnull(root);
		move_pointer(display, root);
		middle = find_popover_with_label(root, "WindowShade");
		g_assert_nonnull(middle);
		g_assert_true(middle != root);
		move_pointer(display, middle);
		child = find_popover_with_label(middle, "Player");
		g_assert_nonnull(child);
		g_assert_true(child != middle);
		move_pointer(display, child);
		move_pointer(display, NULL);
		g_assert_true(find_popover_with_label(root, "Player") == child);
		if (i == 0)
		{
			KeyCode esc = XKeysymToKeycode(display, XK_Escape);

			g_test_message("Dismissing with Escape");
			XTestFakeKeyEvent(display, esc, True, 0);
			XTestFakeKeyEvent(display, esc, False, 0);
		}
		else
		{
			guint button = i == 1 ? Button3 : Button1;

			if (i != 2)
				move_pointer(display, child);
			g_test_message("Clicking %s with button %u",
				       i == 2 ? "outside" : "Player", button);
			XTestFakeButtonEvent(display, button, True, 0);
			XTestFakeButtonEvent(display, button, False, 0);
		}
		XSync(display, False);
		pump();
		pump();
		g_assert_false(gtk_widget_get_mapped(root));
		g_assert_cmpint(activations, ==, i == 3 ? 1 : 0);
	}
	gtk_widget_unparent(root);
	util_menu_set_action_group(NULL, NULL);
	g_object_unref(group);
	g_object_unref(shade);
	g_object_unref(options);
	g_object_unref(menu);
}

static void test_pointer_leave_keeps_menu_open(void)
{
	Display *display = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
	GMenu *menu = g_menu_new();
	GtkWidget *root;

	g_menu_append(menu, "Test item", "mw.test");
	util_menu_popup(menu, root_coord(100), root_coord(100));
	pump();
	root = find_popover_with_label(test_window, "Test item");
	g_assert_nonnull(root);
	move_pointer(display, root);
	move_pointer(display, NULL);
	g_assert_true(gtk_widget_get_mapped(root));
	XTestFakeButtonEvent(display, Button1, True, 0);
	XTestFakeButtonEvent(display, Button1, False, 0);
	XSync(display, False);
	pump();
	pump();
	g_assert_false(gtk_widget_get_mapped(root));
	g_object_unref(menu);
}

int main(int argc, char **argv)
{
	GdkDisplay *display;
	GdkMonitor *monitor;
	GdkRectangle geometry;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	test_ignore_frame_timings_warning();
	display = gdk_display_get_default();
	monitor = g_list_model_get_item(gdk_display_get_monitors(display), 0);
	gdk_monitor_get_geometry(monitor, &geometry);
	screen_width = geometry.width;
	screen_height = geometry.height;
	screen_scale = MAX(gdk_monitor_get_scale_factor(monitor), 1);
	g_object_unref(monitor);
	test_window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(test_window), 275, 116);
	gtk_widget_show(test_window);
	while (!gtk_widget_get_mapped(test_window))
		g_main_context_iteration(NULL, TRUE);

	g_test_add_func("/menu-flyout/edge-placement", test_edge_placement);
	g_test_add_func("/menu-flyout/child-anchor-placement",
			test_child_anchor_placement);
	g_test_add_func("/menu-flyout/pointer-leave-keeps-menu-open",
			test_pointer_leave_keeps_menu_open);
	g_test_add_data_func("/menu-flyout/standard-dismissal",
			     GINT_TO_POINTER(FALSE), test_menu_dismissal);
	g_test_add_data_func("/menu-flyout/playlist-dismissal",
			     GINT_TO_POINTER(TRUE), test_menu_dismissal);
	return g_test_run();
}
