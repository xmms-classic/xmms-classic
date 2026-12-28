/*  In-process tracing of the Preferences apply and save path: the real
 *  prefs window code against a fake control server with tracing on.
 *  Scenarios assert stage sequences and request counts; timing is not
 *  asserted (ordinary CI stays timing-free). */
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"
#include "../libxmms/trace.h"
#include "../prefs/prefs_client.h"
#include "../prefs/prefs_plugin.h"
#include "../prefs/prefs_window.h"
#include "prefs-fake-server.h"

static PrefsFakeServer server;
static gchar *trace_path;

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

typedef struct
{
	gboolean destroyed;
}
DestroyTracker;

static void track_destroy(GtkWidget *widget, gpointer data)
{
	(void) widget;
	((DestroyTracker *) data)->destroyed = TRUE;
}

static PrefsClient *connect_client(gint session)
{
	PrefsClient *client;

	/* The real core drops a registration when the client fd closes;
	 * the fake needs the release spelled out between scenarios. */
	prefs_fake_server_release_client(&server);
	prefs_fake_server_seed(&server);
	client = prefs_client_new(session);
	g_assert_true(prefs_client_register(client, "preferences"));
	return client;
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
	return ((DestroyTracker *) data)->destroyed;
}

static GtkWidget *find_button(GtkWidget *root, const char *label);

static gboolean apply_ready(gpointer data)
{
	PrefsWindow *window = data;
	GtkWidget *button = find_button(prefs_window_widget(window), "Apply");

	return button && gtk_widget_get_sensitive(button);
}

static PrefsWindow *build_window(PrefsClient *client,
				 DestroyTracker *tracker)
{
	PrefsWindow *window;
	LoadState state = { FALSE, FALSE };

	window = prefs_window_new(client);
	g_assert_nonnull(window);
	tracker->destroyed = FALSE;
	g_signal_connect(prefs_window_widget(window), "destroy",
			 G_CALLBACK(track_destroy), tracker);
	prefs_window_load_async(window, load_done, &state);
	g_assert_true(pump_until(load_ready, &state));
	g_assert_true(state.ok);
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

static GtkWidget *find_kind(GtkWidget *root, GType type)
{
	GtkWidget *child;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_kind(child, type);

		if (found)
			return found;
	}
	return NULL;
}

/* The fonts page entries are written verbatim by the apply path, so
 * changing one gives exactly one differing config-set. */
static void change_first_font_entry(PrefsWindow *window)
{
	GtkWidget *fonts_page;
	GtkWidget *entry;

	fonts_page = find_kind(prefs_window_widget(window), GTK_TYPE_STACK);
	g_assert_nonnull(fonts_page);
	fonts_page = gtk_stack_get_child_by_name(GTK_STACK(fonts_page),
						 "fonts");
	g_assert_nonnull(fonts_page);
	entry = find_kind(fonts_page, GTK_TYPE_ENTRY);
	g_assert_nonnull(entry);
	gtk_editable_set_text(GTK_EDITABLE(entry), "changed-font");
}

static GString *trace_contents(void)
{
	GString *lines;
	gchar *raw = NULL;
	gchar **split;
	gboolean exists;
	gboolean read;
	guint i;

	exists = g_file_test(trace_path, G_FILE_TEST_EXISTS);
	g_assert_true(exists);
	read = g_file_get_contents(trace_path, &raw, NULL, NULL);
	g_assert_true(read);
	split = g_strsplit(raw, "\n", 0);
	lines = g_string_new(NULL);
	for (i = 0; split[i] && *split[i]; i++)
		g_string_append_printf(lines, "%s\n", split[i]);
	g_strfreev(split);
	g_free(raw);
	return lines;
}

static guint trace_count(const GString *lines, const gchar *needle)
{
	guint count = 0;
	const gchar *p = lines->str;

	while ((p = strstr(p, needle)) != NULL)
	{
		count++;
		p += strlen(needle);
	}
	return count;
}

static guint trace_config_set_events(const GString *lines)
{
	gchar *needle;
	guint count;

	needle = g_strdup_printf("\"stage\":\"ipc.request.done\","
				 "\"detail\":\"cmd=%u ",
				 (guint) CMD_CONFIG_APPLY);
	count = trace_count(lines, needle);
	g_free(needle);
	return count;
}

static void test_unchanged_ok_records_requests(void)
{
	gint session = 21000;
	PrefsClient *client;
	PrefsWindow *window;
	DestroyTracker tracker;
	GtkWidget *ok;
	GString *lines;
	gint sets_before;
	gint changed_before;
	gint output_before;
	guint events_before;

	client = connect_client(session);
	window = build_window(client, &tracker);
	ok = find_button(prefs_window_widget(window), "OK");
	g_assert_nonnull(ok);
	sets_before = server.config_set_calls;
	changed_before = server.config_changed_sets;
	output_before = server.output_select_calls;
	events_before = trace_config_set_events(trace_contents());

	g_signal_emit_by_name(ok, "clicked");
	g_assert_true(pump_until(destroyed_ready, &tracker));

	lines = trace_contents();
	g_assert_cmpuint(trace_count(lines, "\"stage\":\"prefs.ok\""), >=, 1);
	g_assert_cmpuint(trace_count(lines,
			  "\"stage\":\"prefs.apply.begin\""), >=, 1);
	g_assert_cmpuint(trace_count(lines,
			  "\"stage\":\"prefs.apply.end\""), >=, 1);
	g_assert_cmpuint(trace_config_set_events(lines) - events_before,
			 ==, (guint) (server.config_set_calls - sets_before));
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 0);
	g_assert_cmpint(server.config_changed_sets - changed_before, ==, 0);
	g_assert_cmpint(server.output_select_calls - output_before, ==, 0);
	g_string_free(lines, TRUE);
	prefs_client_free(client);
}

static void test_changed_apply_then_ok(void)
{
	gint session = 21000;
	PrefsClient *client;
	PrefsWindow *window;
	DestroyTracker tracker;
	GtkWidget *apply;
	GtkWidget *ok;
	GString *lines;
	gint sets_before;
	gint changed_before;
	gint output_before;
	guint events_before;

	client = connect_client(session);
	window = build_window(client, &tracker);
	apply = find_button(prefs_window_widget(window), "Apply");
	ok = find_button(prefs_window_widget(window), "OK");
	g_assert_nonnull(apply);
	g_assert_nonnull(ok);
	sets_before = server.config_set_calls;
	changed_before = server.config_changed_sets;
	output_before = server.output_select_calls;
	events_before = trace_config_set_events(trace_contents());

	change_first_font_entry(window);
	g_signal_emit_by_name(apply, "clicked");
	g_assert_true(pump_until(apply_ready, window));
	g_assert_false(tracker.destroyed);
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 1);
	g_assert_cmpint(server.config_changed_sets - changed_before, ==, 1);
	g_assert_cmpint(server.output_select_calls - output_before, ==, 0);

	/* OK after a successful Apply writes nothing further. */
	g_signal_emit_by_name(ok, "clicked");
	g_assert_true(pump_until(destroyed_ready, &tracker));
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 1);
	g_assert_cmpint(server.config_changed_sets - changed_before, ==, 1);

	lines = trace_contents();
	g_assert_cmpuint(trace_count(lines,
			  "\"stage\":\"prefs.apply-button\""), >=, 1);
	g_assert_cmpuint(trace_config_set_events(lines) - events_before,
			 ==, (guint) (server.config_set_calls - sets_before));
	g_string_free(lines, TRUE);
	prefs_client_free(client);
}

static void test_cancel_records_no_requests(void)
{
	gint session = 21000;
	PrefsClient *client;
	PrefsWindow *window;
	DestroyTracker tracker;
	GtkWidget *cancel;
	GString *lines;
	gint sets_before;
	gint output_before;

	client = connect_client(session);
	window = build_window(client, &tracker);
	cancel = find_button(prefs_window_widget(window), "Cancel");
	g_assert_nonnull(cancel);
	sets_before = server.config_set_calls;
	output_before = server.output_select_calls;
	change_first_font_entry(window);

	g_signal_emit_by_name(cancel, "clicked");
	g_assert_true(pump_until(destroyed_ready, &tracker));
	g_assert_cmpint(server.config_set_calls, ==, sets_before);
	g_assert_cmpint(server.output_select_calls, ==, output_before);

	lines = trace_contents();
	g_assert_cmpuint(trace_count(lines,
			  "\"stage\":\"prefs.cancel\""), >=, 1);
	g_assert_nonnull(strstr(lines->str, "\"source=button\""));
	g_string_free(lines, TRUE);
	prefs_client_free(client);
}

static void test_failed_apply_reports_and_stays_open(void)
{
	gint session = 21000;
	PrefsClient *client;
	PrefsWindow *window;
	DestroyTracker tracker;
	GtkWidget *ok;
	GtkWidget *apply;
	GString *lines;
	gint sets_before;
	gchar *font;

	client = connect_client(session);
	window = build_window(client, &tracker);
	ok = find_button(prefs_window_widget(window), "OK");
	apply = find_button(prefs_window_widget(window), "Apply");
	g_assert_nonnull(ok);
	g_assert_nonnull(apply);
	sets_before = server.config_set_calls;
	change_first_font_entry(window);

	g_mutex_lock(&server.lock);
	server.refuse_sets = TRUE;
	g_mutex_unlock(&server.lock);

	g_signal_emit_by_name(ok, "clicked");
	g_assert_true(pump_until(apply_ready, window));
	g_assert_false(tracker.destroyed);
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 1);

	lines = trace_contents();
	g_assert_nonnull(strstr(lines->str, "\"prefs.apply.end\""));
	g_assert_nonnull(strstr(lines->str, "ok=0"));
	g_string_free(lines, TRUE);

	g_mutex_lock(&server.lock);
	server.refuse_sets = FALSE;
	g_mutex_unlock(&server.lock);
	g_signal_emit_by_name(apply, "clicked");
	g_assert_true(pump_until(apply_ready, window));
	g_assert_false(tracker.destroyed);
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 2);
	font = prefs_fake_server_get_value(&server, "playlist_font");
	g_assert_cmpstr(font, ==, "changed-font");
	g_free(font);
	g_signal_emit_by_name(ok, "clicked");
	g_assert_true(pump_until(destroyed_ready, &tracker));
	g_assert_cmpint(server.config_set_calls - sets_before, ==, 2);
	prefs_client_free(client);
}

int main(int argc, char **argv)
{
	gchar *dir;

	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	gtk_init();
	dir = g_strdup_printf("%s%cprefs-save-trace-%d", g_get_tmp_dir(),
			      G_DIR_SEPARATOR, getpid());
	g_mkdir_with_parents(dir, 0700);
	trace_path = g_strdup_printf("%s%ctrace.jsonl", dir, G_DIR_SEPARATOR);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", trace_path, TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "5100-100-1", TRUE);
	g_free(dir);

	prefs_fake_server_start(&server, 21000);
	prefs_fake_server_seed(&server);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefs-save/unchanged-ok-trace",
			test_unchanged_ok_records_requests);
	g_test_add_func("/prefs-save/changed-apply-ok-trace",
			test_changed_apply_then_ok);
	g_test_add_func("/prefs-save/cancel-trace",
			test_cancel_records_no_requests);
	g_test_add_func("/prefs-save/failed-apply-trace",
			test_failed_apply_reports_and_stays_open);
	g_test_run();

	prefs_fake_server_stop(&server);
	g_free(trace_path);
	return 0;
}
