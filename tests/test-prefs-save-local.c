#include <gtk/gtk.h>
#include <string.h>

#include "../libxmms/ctrlproto.h"
#include "../prefs/prefs_client.h"
#include "../prefs/prefs_plugin.h"
#include "../prefs/prefs_window.h"
#include "prefs-fake-server.h"

static PrefsFakeServer server;
static const gint test_session = 21100;

static void reset_messages(void);

static gint message_calls;
static gchar *last_message;

static void reset_messages(void)
{
	message_calls = 0;
	g_free(last_message);
	last_message = NULL;
}

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button_text,
			     gboolean modal, GCallback button_action,
			     gpointer action_data)
{
	(void) title;
	(void) button_text;
	(void) modal;
	(void) button_action;
	(void) action_data;
	message_calls++;
	g_free(last_message);
	last_message = g_strdup(text);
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
	server.refuse_enable = FALSE;
	server.delay_command = -1;
	server.delay_ms = 0;
	g_free(server.last_set_key);
	g_free(server.last_set_value);
	server.last_set_key = NULL;
	server.last_set_value = NULL;
	g_free(server.missing_key);
	server.missing_key = NULL;
	g_mutex_unlock(&server.lock);
	reset_messages();
	prefs_fake_server_seed(&server);
	client = prefs_client_new(test_session);
	g_assert_true(prefs_client_register(client, "preferences"));
	return client;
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

typedef struct
{
	gboolean done;
	gboolean ok;
} LoadState;

static void load_done(gboolean ok, const GError *error, gpointer data)
{
	LoadState *state = data;
	(void) error;
	state->done = TRUE;
	state->ok = ok;
}

static gboolean pump_until(gboolean (*predicate)(gpointer), gpointer data)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!predicate(data) && g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	return predicate(data);
}

static gboolean load_ready(gpointer data)
{
	return ((LoadState *) data)->done;
}

static gboolean destroyed_ready(gpointer data)
{
	return *(gboolean *) data;
}

static PrefsWindow *build_window(PrefsClient *client, gboolean *destroyed)
{
	PrefsWindow *window;
	LoadState state = { FALSE, FALSE };

	window = prefs_window_new(client);
	g_assert_nonnull(window);
	*destroyed = FALSE;
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), destroyed);
	prefs_window_load_async(window, load_done, &state);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_true(state.ok);
	return window;
}

static gboolean apply_ready(gpointer data)
{
	PrefsWindow *window = data;
	GtkWidget *button = find_button(prefs_window_widget(window), "Apply");

	return button && gtk_widget_get_sensitive(button);
}

static void wait_apply(PrefsWindow *window)
{
	g_assert_true(pump_until(apply_ready, window));
}

static gint server_enable_calls(void)
{
	gint calls;

	g_mutex_lock(&server.lock);
	calls = server.enable_calls;
	g_mutex_unlock(&server.lock);
	return calls;
}

static gint server_request_started(void)
{
	gint started;

	g_mutex_lock(&server.lock);
	started = server.request_started;
	g_mutex_unlock(&server.lock);
	return started;
}

static gint request_target;
static gboolean request_started_reached(gpointer data)
{
	(void) data;
	return server_request_started() >= request_target;
}

static gboolean message_ready(gpointer data)
{
	(void) data;
	return message_calls > 0;
}

static gint enable_target;
static gboolean enable_reached(gpointer data)
{
	(void) data;
	return server_enable_calls() >= enable_target;
}

static void wait_enable_calls(gint target)
{
	enable_target = target;
	g_assert_true(pump_until(enable_reached, NULL));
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
	g_assert_true(pump_until(destroyed_ready, &destroyed));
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
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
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
	wait_apply(window);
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
	g_assert_true(pump_until(destroyed_ready, &destroyed));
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
	g_assert_true(pump_until(destroyed_ready, &destroyed));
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
	wait_enable_calls(1);
	g_assert_cmpint(server_enable_calls(), ==, 1);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_cmpint(server.output_select_calls, ==, 0);
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(server_enable_calls(), ==, 1);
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
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message, "Unable to apply"));
	g_assert_cmpint(server.output_select_calls, ==, 1);
	g_assert_cmpint(server.last_output_index, ==, 1);
	g_assert_cmpint(server.selected_output, ==, 0);
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_mutex_lock(&server.lock);
	server.refuse_output = FALSE;
	g_mutex_unlock(&server.lock);
	click(window, "Apply");
	wait_apply(window);
	g_assert_false(destroyed);
	g_assert_cmpint(server.output_select_calls, ==, 2);
	g_assert_cmpint(server.selected_output, ==, 1);
	click(window, "OK");
	g_assert_true(pump_until(destroyed_ready, &destroyed));
	g_assert_cmpint(server.output_select_calls, ==, 2);
	prefs_client_free(client);
}


static void test_slow_initial_reads_keep_gtk_usable(void)
{
	PrefsClient *client = connect_client();
	PrefsWindow *window;
	gboolean destroyed = FALSE;
	LoadState state = { FALSE, FALSE };
	GtkWidget *apply;
	gint before = server_request_started();
	gint iterations = 0;

	prefs_fake_server_set_delay(&server, CMD_CONFIG_GET, 400);
	window = prefs_window_new(client);
	g_assert_nonnull(window);
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), &destroyed);
	prefs_window_load_async(window, load_done, &state);
	request_target = before + 1;
	while (!state.done && server_request_started() < request_target &&
	       iterations < 500)
	{
		g_main_context_iteration(NULL, FALSE);
		iterations++;
		g_usleep(1000);
	}
	g_assert_cmpint(iterations, >, 1);
	g_assert_cmpint(server_request_started(), >=, request_target);
	g_assert_false(state.done);
	apply = find_button(prefs_window_widget(window), "Apply");
	g_assert_nonnull(apply);
	g_assert_false(gtk_widget_get_sensitive(apply));

	prefs_fake_server_set_delay(&server, CMD_CONFIG_GET, 0);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_true(state.ok);
	g_assert_true(gtk_widget_get_sensitive(apply));
	g_assert_false(destroyed);
	prefs_client_free(client);
}

static void test_slow_apply_close_cancels_late_reply(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	gint sets_before = server.config_set_calls;
	gint before = server_request_started();
	gint64 until;

	set_entry(stack_page(window, "fonts"), 0, "changed-font");
	prefs_fake_server_set_delay(&server, CMD_CONFIG_SET, 300);
	click(window, "OK");
	request_target = before + 1;
	g_assert_true(pump_until(request_started_reached, NULL));
	g_assert_false(destroyed);
	click(window, "Cancel");
	g_assert_true(destroyed);
	until = g_get_monotonic_time() + 450 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < until)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	g_assert_true(destroyed);
	g_assert_cmpint(server.config_set_calls, ==, sets_before);
	g_assert_cmpint(message_calls, ==, 0);
	prefs_client_free(client);
}

static void test_plugin_toggle_failure_is_explicit(void)
{
	PrefsClient *client = connect_client();
	gboolean destroyed;
	PrefsWindow *window = build_window(client, &destroyed);
	GtkWidget *page = stack_page(window, "effects");
	GtkWidget *check = find_widget(page, GTK_TYPE_CHECK_BUTTON, 0);
	GtkWidget *list = find_widget(page, GTK_TYPE_LIST_BOX, 0);
	gint calls_before;

	g_assert_nonnull(check);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));
	g_mutex_lock(&server.lock);
	server.refuse_enable = TRUE;
	g_mutex_unlock(&server.lock);
	calls_before = server_enable_calls();
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	enable_target = calls_before + 1;
	g_assert_true(pump_until(enable_reached, NULL));
	g_assert_true(pump_until(message_ready, NULL));
	g_assert_cmpint(message_calls, ==, 1);
	g_assert_nonnull(last_message);
	g_assert_nonnull(strstr(last_message, "rejected"));
	check = find_widget(GTK_WIDGET(gtk_list_box_get_row_at_index(
		GTK_LIST_BOX(list), 0)), GTK_TYPE_CHECK_BUTTON, 0);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(check)));

	g_mutex_lock(&server.lock);
	server.refuse_enable = FALSE;
	g_mutex_unlock(&server.lock);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	enable_target = calls_before + 2;
	g_assert_true(pump_until(enable_reached, NULL));
	{
		gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
		gboolean active = TRUE;

		while (active && g_get_monotonic_time() < deadline)
		{
			while (g_main_context_iteration(NULL, FALSE))
				;
			check = find_widget(GTK_WIDGET(
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(list), 0)),
				GTK_TYPE_CHECK_BUTTON, 0);
			active = gtk_check_button_get_active(
				GTK_CHECK_BUTTON(check));
			g_usleep(1000);
		}
		g_assert_false(active);
	}
	click(window, "Cancel");
	g_assert_true(destroyed);
	g_assert_cmpint(message_calls, ==, 1);
	prefs_client_free(client);
}

int main(int argc, char **argv)

{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	prefs_fake_server_start(&server, test_session);
	prefs_fake_server_seed(&server);
	g_test_add_func("/prefs-save/edit-revert",
			test_edit_revert_writes_nothing);
	g_test_add_func("/prefs-save/unchanged-normalized",
			test_unchanged_normalized_writes_nothing);
	g_test_add_func("/prefs-save/preset-output",
			test_preset_and_output_apply_then_ok);
	g_test_add_func("/prefs-save/preset-read-failure",
			test_preset_read_failure_leaves_default_unwritten);
	g_test_add_func("/prefs-save/immediate-plugin-toggle",
			test_plugin_toggle_is_immediate);
	g_test_add_func("/prefs-save/output-failure",
			test_output_failure_keeps_pending);
	g_test_run();
	prefs_fake_server_stop(&server);
	return 0;
}
