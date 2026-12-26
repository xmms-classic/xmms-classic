#include <glib.h>
#include <string.h>
#include <unistd.h>

#include "../prefs/prefs_client.h"
#include "prefs-fake-server.h"

static PrefsFakeServer server;

static PrefsClient *new_client(gint session)
{
	prefs_fake_server_release_client(&server);
	g_mutex_lock(&server.lock);
	server.config_set_calls = 0;
	server.config_changed_sets = 0;
	server.refuse_sets = FALSE;
	g_free(server.last_set_key);
	g_free(server.last_set_value);
	server.last_set_key = NULL;
	server.last_set_value = NULL;
	g_mutex_unlock(&server.lock);
	prefs_fake_server_seed(&server);
	return prefs_client_new(session);
}

static void set_refuse_sets(gboolean refuse)
{
	g_mutex_lock(&server.lock);
	server.refuse_sets = refuse;
	g_mutex_unlock(&server.lock);
}

static void test_config_baseline_skip_and_advance(void)
{
	PrefsClient *client = new_client(22100);

	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed", TRUE);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "fixed"));
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "changed"));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	g_assert_cmpstr(server.last_set_value, ==, "changed");
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "changed"));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "fixed"));
	g_assert_cmpint(server.config_set_calls, ==, 2);
	prefs_client_free(client);
}

static void test_config_baseline_failed_keeps_pending(void)
{
	PrefsClient *client = new_client(22100);

	prefs_client_config_baseline_set(client, "xmms", "playlist_font",
					 "fixed", TRUE);
	set_refuse_sets(TRUE);
	g_assert_false(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "changed"));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	set_refuse_sets(FALSE);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "changed"));
	g_assert_cmpint(server.config_set_calls, ==, 2);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "changed"));
	g_assert_cmpint(server.config_set_calls, ==, 2);
	prefs_client_free(client);
}

static void test_config_baseline_normalizes_reads(void)
{
	PrefsClient *client = new_client(22100);
	gboolean active = FALSE;
	gint snap = 0;
	gchar *value = NULL;

	prefs_fake_server_set_value(&server, "dim_titlebar", "YES");
	g_assert_true(prefs_client_config_get_string(
		client, "xmms", "playlist_font", &value));
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "playlist_font", "fixed"));
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_true(prefs_client_config_get_bool_value(
		client, "xmms", "dim_titlebar", &active));
	g_assert_true(active);
	g_assert_true(prefs_client_config_set_bool(
		client, "xmms", "dim_titlebar", TRUE));
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_true(prefs_client_config_set_bool(
		client, "xmms", "dim_titlebar", FALSE));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	g_assert_true(prefs_client_config_get_int_value(
		client, "xmms", "snap_distance", &snap));
	g_assert_cmpint(snap, ==, 17);
	g_assert_true(prefs_client_config_set_int(
		client, "xmms", "snap_distance", 17));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	prefs_client_free(client);
}

static void test_config_baseline_unknown_shown_value(void)
{
	PrefsClient *client = new_client(22100);

	prefs_client_config_baseline_set(client, "xmms",
					 "eqpreset_default_file",
					 "dir_default.preset", FALSE);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "eqpreset_default_file",
		"dir_default.preset"));
	g_assert_cmpint(server.config_set_calls, ==, 0);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "eqpreset_default_file", "custom.preset"));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	g_assert_true(prefs_client_config_set_string(
		client, "xmms", "eqpreset_default_file", "custom.preset"));
	g_assert_cmpint(server.config_set_calls, ==, 1);
	prefs_client_free(client);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	prefs_fake_server_start(&server, 22100);
	prefs_fake_server_seed(&server);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefsclient/config-baseline-advance",
			test_config_baseline_skip_and_advance);
	g_test_add_func("/prefsclient/config-baseline-failed",
			test_config_baseline_failed_keeps_pending);
	g_test_add_func("/prefsclient/config-baseline-normalized",
			test_config_baseline_normalizes_reads);
	g_test_add_func("/prefsclient/config-baseline-unknown",
			test_config_baseline_unknown_shown_value);
	return g_test_run();
}
