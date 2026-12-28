#include "file-info-dialog-test.h"

#include <glib.h>

void widget_connect_key(GtkWidget *widget, gpointer cb, gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

gboolean util_dialog_keypress_cb(GtkWidget *widget, gpointer event,
				 gpointer data)
{
	(void) widget;
	(void) event;
	(void) data;
	return FALSE;
}

GtkWidget *file_info_test_find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = file_info_test_find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

GtkWidget *file_info_test_find_window(const char *name)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *dialog = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      name) == 0)
		{
			dialog = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return dialog;
}

const gchar *file_info_test_entry_text(GtkWidget *dialog, const char *name)
{
	GtkWidget *entry = file_info_test_find_named(dialog, name);

	g_assert_nonnull(entry);
	g_assert_true(GTK_IS_EDITABLE(entry));
	return gtk_editable_get_text(GTK_EDITABLE(entry));
}

gboolean file_info_test_wait_idle(GtkWidget *dialog)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (dialog && g_object_get_data(G_OBJECT(dialog),
					   "file-info-busy") &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	return dialog &&
		!g_object_get_data(G_OBJECT(dialog), "file-info-busy");
}
