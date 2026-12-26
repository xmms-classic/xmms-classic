#include <gtk/gtk.h>
#include <string.h>

#include "../prefs/prefs_client.h"
#include "../prefs/prefs_plugin.h"
#include "../prefs/prefs_window.h"
#include "prefs-fake-server.h"

static PrefsFakeServer server;
static const gint test_session = 21100;

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button_text,
			     gboolean modal, GCallback button_action,
			     gpointer action_data)
{
	(void) title;
	(void) text;
	(void) button_text;
	(void) modal;
	(void) button_action;
	(void) action_data;
	return NULL;
}

static void track_destroy(GtkWidget *widget, gpointer data)
{
	(void) widget;
	*((gboolean *) data) = TRUE;
}

static PrefsClient *connect_client(void)
{
	PrefsClient *client;

	prefs_fake_server_release_client(&server);
	g_mutex_lock(&server.lock);
	server.config_set_calls = 0;
	server.config_changed_sets = 0;
	server.output_select_calls = 0;
	server.last_output_index = -1;
	server.selected_output = 0;
	server.enable_calls = 0;
	server.refuse_sets = FALSE;
	server.refuse_output = FALSE;
	g_free(server.last_set_key);
	g_free(server.last_set_value);
	server.last_set_key = NULL;
	server.last_set_value = NULL;
	g_free(server.missing_key);
	server.missing_key = NULL;
	g_mutex_unlock(&server.lock);
	prefs_fake_server_seed(&server);
	client = prefs_client_new(test_session);
	g_assert_true(prefs_client_register(client, "preferences"));
	return client;
}

static PrefsWindow *build_window(PrefsClient *client, gboolean *destroyed)
{
	PrefsWindow *window;

	g_assert_true(prefs_plugin_init(client));
	window = prefs_window_new(client);
	g_assert_nonnull(window);
	*destroyed = FALSE;
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), destroyed);
	return window;
}

static GtkWidget *find_button(GtkWidget *root, const char *label)
{
	GtkWidget *child;

	if (GTK_IS_BUTTON(root) && !GTK_IS_CHECK_BUTTON(root) &&
	    g_strcmp0(gtk_button_get_label(GTK_BUTTON(root)), label) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_button(child, label);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_check_button(GtkWidget *root, const char *label)
{
	GtkWidget *child;

	if (GTK_IS_CHECK_BUTTON(root) &&
	    g_strcmp0(gtk_check_button_get_label(GTK_CHECK_BUTTON(root)),
		      label) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_check_button(child, label);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_nth_kind(GtkWidget *root, GType type, guint *remaining)
{
	GtkWidget *child;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
	{
		if (*remaining == 0)
			return root;
		(*remaining)--;
	}
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_nth_kind(child, type, remaining);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_widget(GtkWidget *root, GType type, guint index)
{
	guint remaining = index;

	return find_nth_kind(root, type, &remaining);
}

static GtkWidget *stack_page(PrefsWindow *window, const gchar *name)
{
	GtkWidget *stack = find_widget(prefs_window_widget(window),
				       GTK_TYPE_STACK, 0);
	GtkWidget *page;

	g_assert_nonnull(stack);
	page = gtk_stack_get_child_by_name(GTK_STACK(stack), name);
	g_assert_nonnull(page);
	return page;
}

static void set_entry(GtkWidget *root, guint index, const gchar *text)
{
	GtkWidget *entry = find_widget(root, GTK_TYPE_ENTRY, index);

	g_assert_nonnull(entry);
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void click(PrefsWindow *window, const char *label)
{
	GtkWidget *button = find_button(prefs_window_widget(window), label);

	g_assert_nonnull(button);
	g_signal_emit_by_name(button, "clicked");
}

static void test_edit_revert_writes_nothing(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *entry = find_widget(stack_page(window, "fonts"),
				       GTK_TYPE_ENTRY, 0);
	GtkWidget *preset = find_widget(stack_page(window, "equalizer"),
					GTK_TYPE_ENTRY, 0);
	GtkWidget *check = find_check_button(stack_page(window, "options"),
					     "Smooth title scroll");
	GtkWidget *drop = find_widget(stack_page(window, "audio"),
				      GTK_TYPE_DROP_DOWN, 0);
	gchar *font_text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
	gchar *preset_text = g_strdup(gtk_editable_get_text(
		GTK_EDITABLE(preset)));
	gboolean active = gtk_check_button_get_active(GTK_CHECK_BUTTON(check));

	g_assert_cmpint(gtk_drop_down_get_selected(GTK_DROP_DOWN(drop)), ==, 0);
	set_entry(stack_page(window, "fonts"), 0, "changed-font");
	set_entry(stack_page(window, "fonts"), 0, font_text);
	set_entry(stack_page(window, "equalizer"), 0, "other.preset");
	set_entry(stack_page(window, "equalizer"), 0, preset_text);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), !active);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), active);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 1);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 0);
	click(window, "OK");
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	g_free(font_text);
	g_free(preset_text);
	prefs_client_free(client);
}

static void test_unchanged_normalized_writes_nothing(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *options = stack_page(window, "options");
	GtkWidget *equalizer = stack_page(window, "equalizer");

	set_entry(options, 0, "003");
	set_entry(options, 1, "017");
	set_entry(equalizer, 0, "  .dir_default.preset  ");
	set_entry(equalizer, 1, "..preset");
	click(window, "Apply");
	g_assert_false(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	click(window, "OK");
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	prefs_client_free(client);
}

static void test_preset_and_output_apply_then_ok(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *equalizer = stack_page(window, "equalizer");
	GtkWidget *drop = find_widget(stack_page(window, "audio"),
				      GTK_TYPE_DROP_DOWN, 0);
	gchar *value;

	set_entry(equalizer, 0, "..custom.preset ");
	set_entry(equalizer, 1, ".eqp");
	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 1);
	click(window, "Apply");
	g_assert_false(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 2);
	g_assert_cmpint(server.output_select_calls, ==, 1);
	g_assert_cmpint(server.last_output_index, ==, 1);
	value = prefs_fake_server_get_value(&server, "eqpreset_default_file");
	g_assert_cmpstr(value, ==, "custom.preset");
	g_free(value);
	value = prefs_fake_server_get_value(&server, "eqpreset_extension");
	g_assert_cmpstr(value, ==, "eqp");
	g_free(value);
	click(window, "OK");
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 2);
	g_assert_cmpint(server.output_select_calls, ==, 1);
	prefs_client_free(client);
}

static void test_preset_read_failure_leaves_default_unwritten(void)
{
	PrefsClient *client;
	gboolean destroyed;
	PrefsWindow *window;
	GtkWidget *preset;

	client = connect_client();
	prefs_fake_server_mark_missing(&server, "eqpreset_default_file");
	window = build_window(client, &destroyed);
	preset = find_widget(stack_page(window, "equalizer"),
			     GTK_TYPE_ENTRY, 0);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(preset)), ==,
			"dir_default.preset");
	click(window, "OK");
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	prefs_client_free(client);
}

static void test_plugin_toggle_is_immediate(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *page = stack_page(window, "effects");
	GtkWidget *check = find_widget(page, GTK_TYPE_CHECK_BUTTON, 0);
	gboolean active;

	g_assert_nonnull(check);
	active = gtk_check_button_get_active(GTK_CHECK_BUTTON(check));
	g_assert_true(active);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), !active);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(server.enable_calls, ==, 1);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	prefs_client_free(client);
}

static void test_output_failure_keeps_pending(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *drop = find_widget(stack_page(window, "audio"),
				      GTK_TYPE_DROP_DOWN, 0);

	gtk_drop_down_set_selected(GTK_DROP_DOWN(drop), 1);
	g_mutex_lock(&server.lock);
	server.refuse_output = TRUE;
	g_mutex_unlock(&server.lock);
	click(window, "Apply");
	g_assert_false(destroyed);
	g_assert_cmpint(server.output_select_calls, ==, 1);
	g_assert_cmpint(server.last_output_index, ==, 1);
	g_assert_cmpint(server.selected_output, ==, 0);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_mutex_lock(&server.lock);
	server.refuse_output = FALSE;
	g_mutex_unlock(&server.lock);
	click(window, "Apply");
	g_assert_false(destroyed);
	g_assert_cmpint(server.output_select_calls, ==, 2);
	g_assert_cmpint(server.selected_output, ==, 1);
	click(window, "OK");
	g_assert_true(destroyed);
	g_assert_cmpint(server.output_select_calls, ==, 2);
	prefs_client_free(client);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	prefs_fake_server_start(&server, test_session);
	prefs_fake_server_seed(&server);
	g_test_add_func("/prefs-save/edit-revert-trace",
			test_edit_revert_writes_nothing);
	g_test_add_func("/prefs-save/unchanged-normalized-trace",
			test_unchanged_normalized_writes_nothing);
	g_test_add_func("/prefs-save/preset-output-trace",
			test_preset_and_output_apply_then_ok);
	g_test_add_func("/prefs-save/preset-read-failure-trace",
			test_preset_read_failure_leaves_default_unwritten);
	g_test_add_func("/prefs-save/immediate-plugin-toggle-trace",
			test_plugin_toggle_is_immediate);
	g_test_add_func("/prefs-save/output-failure-trace",
			test_output_failure_keeps_pending);
	g_test_run();
	prefs_fake_server_stop(&server);
	return 0;
}
