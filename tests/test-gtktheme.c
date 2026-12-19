/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include <string.h>

#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>

#include "../xmms/gtktheme.h"
#include "../xmms/util_menu.h"

static GtkWidget *test_window;
static gint slider_warnings;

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

static GLogWriterOutput count_slider_warnings(GLogLevelFlags level,
					      const GLogField *fields,
					      gsize n_fields, gpointer data)
{
	const gchar *message = NULL;
	gsize i;

	(void) level;
	(void) data;
	for (i = 0; i < n_fields; i++)
		if (g_strcmp0(fields[i].key, "MESSAGE") == 0)
			message = fields[i].value;
	if (message && strstr(message, "GtkGizmo") &&
	    strstr(message, "(slider)") && strstr(message, "reported min"))
	{
		slider_warnings++;
		return G_LOG_WRITER_HANDLED;
	}
	return g_log_writer_default(level, fields, n_fields, data);
}

static void test_toplevel_scrollbar(void)
{
	GtkWidget *win, *sc, *box;
	gint i;

	win = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(win), 240, 300);
	sc = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc),
				       GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_ALWAYS);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	for (i = 0; i < 40; i++)
		gtk_box_append(GTK_BOX(box),
			       gtk_button_new_with_label("item"));
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), box);
	gtk_window_set_child(GTK_WINDOW(win), sc);
	gtk_widget_show(win);
	pump();
	gtk_window_set_default_size(GTK_WINDOW(win), 260, 320);
	pump();
	gtk_window_destroy(GTK_WINDOW(win));
	pump();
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

static void send_key(GtkWidget * popover, guint keyval)
{
	GtkEventController *key = find_controller(
		popover, GTK_TYPE_EVENT_CONTROLLER_KEY);
	gboolean handled = FALSE;

	g_assert_nonnull(key);
	g_signal_emit_by_name(key, "key-pressed", keyval, 0u, 0, &handled);
	pump();
}

static void test_flyout_navigation(void)
{
	GSimpleActionGroup *group = g_simple_action_group_new();
	GSimpleAction *action = g_simple_action_new("probe", NULL);
	GMenu *menu, *section;
	GtkWidget *root = NULL;
	gint i;

	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);

	menu = g_menu_new();
	for (i = 0; i < 40; i++)
	{
		gchar *label = g_strdup_printf("Item %d", i);

		section = g_menu_new();
		g_menu_append(section, label, "probe.act");
		g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
		g_object_unref(section);
		g_free(label);
	}

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	pump();
	g_assert_nonnull(root);
	g_assert_true(gtk_widget_get_mapped(root));

	for (i = 0; i < 20; i++)
		send_key(root, GDK_KEY_Down);
	pump();

	gtk_popover_popdown(GTK_POPOVER(root));
	gtk_widget_unparent(root);
	pump();
	g_object_unref(menu);
	g_object_unref(group);
}

static void test_no_slider_min_warnings(void)
{
	test_toplevel_scrollbar();
	test_flyout_navigation();
	g_assert_cmpint(slider_warnings, ==, 0);
}

int main(int argc, char **argv)
{
	/* GDK_BACKEND must stay unset: with X11 forced, GTK 4.22 sizes
	 * scrollbar sliders before the theme's negative margin lands and the
	 * warning this guard tracks never fires. */
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_setenv("GTK_A11Y", "test", TRUE);
	g_log_set_writer_func(count_slider_warnings, NULL, NULL);
	gtk_init();
	gtktheme_install();
	g_test_init(&argc, &argv, NULL);
	test_window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(test_window), 275, 116);
	gtk_widget_show(test_window);
	while (!gtk_widget_get_mapped(test_window))
		g_main_context_iteration(NULL, TRUE);

	g_test_add_func("/gtktheme/no-slider-min-warnings",
			test_no_slider_min_warnings);
	return g_test_run();
}
