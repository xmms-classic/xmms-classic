#include <gtk/gtk.h>
#include "prefplugin.h"

typedef struct {
	const gchar *description;
	const gchar *filename;
} StatusPlugin;

static StatusPlugin fixtures[] = {
	{ "Alpha", "a.so" },
	{ "Beta", "b.so" },
};
static GList *status_items;
static const gchar *status_text;
static gint status_current;

static GList *status_list(void)
{
	return status_items;
}

static gchar *status_description(gpointer plugin)
{
	StatusPlugin *fake = plugin;

	return g_strdup_printf("%s   [%s]", fake->description, fake->filename);
}

static gint status_current_index(void)
{
	return status_current;
}

static gchar *status_text_get(void)
{
	return status_text ? g_strdup(status_text) : NULL;
}

static GtkWidget *find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

void prefplugin_status_test(void)
{
	PrefPluginOps ops = { 0 };
	PrefPluginPage *page;
	GtkWidget *status;

	g_list_free(status_items);
	status_items = g_list_append(NULL, &fixtures[0]);
	status_items = g_list_append(status_items, &fixtures[1]);
	status_current = 0;
	status_text = "Pending output";
	ops.frame_title = "Test Plugins";
	ops.container = PREF_CONTAINER_DROPDOWN;
	ops.marker = PREF_MARK_NONE;
	ops.deferred_commit = TRUE;
	ops.list = status_list;
	ops.description = status_description;
	ops.current = status_current_index;
	ops.status = status_text_get;
	page = prefplugin_page_new(&ops);
	status = find_named(prefplugin_page_widget(page), "prefplugin-status");
	g_assert_nonnull(status);
	g_assert_true(gtk_widget_get_visible(status));
	g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(status)), ==,
			"Pending output");

	status_text = NULL;
	prefplugin_page_refresh(page);
	g_assert_false(gtk_widget_get_visible(status));
	g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(status)), ==, "");

	status_text = "Output device could not be opened";
	prefplugin_page_refresh(page);
	g_assert_true(gtk_widget_get_visible(status));
	g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(status)), ==,
			"Output device could not be opened");
	status_text = NULL;
	g_list_free(status_items);
	status_items = NULL;
}
