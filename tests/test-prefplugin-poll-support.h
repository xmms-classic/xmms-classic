#ifndef XMMS_TEST_PREFPLUGIN_POLL_SUPPORT_H
#define XMMS_TEST_PREFPLUGIN_POLL_SUPPORT_H

#include <gtk/gtk.h>
#include "prefplugin.h"

typedef struct
{
	const gchar *description;
	const gchar *filename;
	gboolean enabled;
} FakePlugin;

extern FakePlugin fixtures[3];
extern GList *fake_items;
extern gint reload_calls;
extern gint set_enabled_calls;
extern gint last_index;
extern gboolean last_enabled;

void reset_fakes(void);
GList *fake_list(void);
gchar *fake_description(gpointer plugin);
gboolean fake_enabled(gint index);
void fake_set_enabled(gint index, gboolean enabled);
void fake_reload(void);
PrefPluginOps make_ops(void);
GtkWidget *find_widget(GtkWidget *root, GType type);
const gchar *row_text(GtkWidget *list, gint index);
GtkWidget *row_check(GtkWidget *list, gint index);
void pump_iterations(guint count);
void pump_until_reload(gint target, guint max);
PrefPluginPage *visible_page(PrefPluginOps *ops, GtkWidget **list_out);

void test_async_poll_bounded_and_refresh(void);
void test_async_poll_late_reply_after_destroy(void);
void test_async_actions_and_failure(void);
void test_async_commit_state(void);
void test_async_teardown_and_context(void);

#endif
