#include <gtk/gtk.h>
#include "prefplugin.h"

typedef struct {
	const gchar *description;
	const gchar *filename;
} DropdownPlugin;

static DropdownPlugin fixtures[] = {
	{ "Alpha", "a.so" },
	{ "Beta", "b.so" },
	{ "Gamma", "c.so" },
};

static GList *dropdown_items;
static gint dropdown_current;
static gint dropdown_commit_calls;

static GList *dropdown_list(void)
{
	return dropdown_items;
}

static gchar *dropdown_description(gpointer plugin)
{
	DropdownPlugin *fake = plugin;

	return g_strdup_printf("%s   [%s]", fake->description, fake->filename);
}

static gint dropdown_current_index(void)
{
	return dropdown_current;
}

static gboolean dropdown_commit(gint index)
{
	(void) index;
	dropdown_commit_calls++;
	return TRUE;
}

static GtkWidget *find_dropdown(GtkWidget *root)
{
	GtkWidget *child;

	if (GTK_IS_DROP_DOWN(root))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_dropdown(child);

		if (found)
			return found;
	}
	return NULL;
}

void prefplugin_dropdown_follows_external_test(void)
{
	PrefPluginOps ops = { 0 };
	PrefPluginPage *page;
	GtkWidget *dropdown;

	g_list_free(dropdown_items);
	dropdown_items = g_list_append(NULL, &fixtures[0]);
	dropdown_items = g_list_append(dropdown_items, &fixtures[1]);
	dropdown_items = g_list_append(dropdown_items, &fixtures[2]);
	ops.frame_title = "Test Plugins";
	ops.container = PREF_CONTAINER_DROPDOWN;
	ops.marker = PREF_MARK_NONE;
	ops.deferred_commit = TRUE;
	ops.list = dropdown_list;
	ops.description = dropdown_description;
	ops.current = dropdown_current_index;
	ops.commit = dropdown_commit;
	dropdown_current = 1;
	page = prefplugin_page_new(&ops);
	dropdown = find_dropdown(prefplugin_page_widget(page));
	g_assert_nonnull(dropdown);

	g_assert_cmpint(prefplugin_page_selected(page), ==, 1);
	dropdown_current = 2;
	prefplugin_page_refresh(page);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 2);
	g_assert_cmpint(gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown)),
			==, 2);

	gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown), 0);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	dropdown_current = 1;
	prefplugin_page_refresh(page);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	g_assert_cmpint(gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown)),
			==, 0);
	g_list_free(dropdown_items);
	dropdown_items = NULL;
}

void prefplugin_dropdown_missing_current_test(void)
{
	PrefPluginOps ops = { 0 };
	PrefPluginPage *page;
	GtkWidget *dropdown;

	g_list_free(dropdown_items);
	dropdown_items = g_list_append(NULL, &fixtures[0]);
	dropdown_items = g_list_append(dropdown_items, &fixtures[1]);
	dropdown_items = g_list_append(dropdown_items, &fixtures[2]);
	ops.frame_title = "Test Plugins";
	ops.container = PREF_CONTAINER_DROPDOWN;
	ops.marker = PREF_MARK_NONE;
	ops.deferred_commit = TRUE;
	ops.list = dropdown_list;
	ops.description = dropdown_description;
	ops.current = dropdown_current_index;
	ops.commit = dropdown_commit;
	dropdown_current = -1;
	dropdown_commit_calls = 0;
	page = prefplugin_page_new(&ops);
	dropdown = find_dropdown(prefplugin_page_widget(page));
	g_assert_nonnull(dropdown);
	g_assert_cmpint(gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown)),
			==, 0);
	g_assert_cmpint(prefplugin_page_selected(page), ==, 0);
	g_assert_true(prefplugin_page_commit(page));
	g_assert_cmpint(dropdown_commit_calls, ==, 0);
	g_list_free(dropdown_items);
	dropdown_items = NULL;
}
