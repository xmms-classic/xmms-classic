#include <glib.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist-model-test.h"
#include "playlist-import-test-support.h"
#include "test-tree-support.h"

static gboolean pump_until_playing(guint minimum_length, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (import_test_playlist_length() >= minimum_length &&
		    fake_input_playing)
			return TRUE;
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	return import_test_playlist_length() >= minimum_length &&
		fake_input_playing;
}

static void test_eof_before_first_batch(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	guint total;

	reset_state();
	add_entry("/base/last.mp3", "last", -1);
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(fake_input_playing);
	g_assert_cmpuint(import_test_playlist_length(), ==, 1);
	playlist_eof_reached();
	g_assert_false(fake_input_playing);
	g_assert_true(pump_until_playing(2, 5000));
	g_assert_cmpint(get_playlist_position(), ==, 1);
	g_assert_cmpstr(playlist_get_filename(get_playlist_position()), ==,
			expected->data);
	g_assert_true(import_test_pump_until_length(total + 1, 5000));
	g_assert_true(fake_input_playing);
	g_assert_cmpstr(playlist_get_filename(get_playlist_position()), ==,
			expected->data);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_eof_no_advance_does_not_resume(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	guint total;

	reset_state();
	cfg.no_playlist_advance = TRUE;
	add_entry("/base/last.mp3", "last", -1);
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(fake_input_playing);
	playlist_eof_reached();
	g_assert_false(fake_input_playing);
	g_assert_true(import_test_pump_until_length(total + 1, 5000));
	g_assert_false(fake_input_playing);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_stop_cancels_deferred_play(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	guint total;

	reset_state();
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	playlist_import_cancel_deferred_play();
	g_assert_true(import_test_pump_until_length(total, 5000));
	g_assert_false(fake_input_playing);

	reset_state();
	add_entry("/base/last.mp3", "last", -1);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(fake_input_playing);
	playlist_eof_reached();
	g_assert_false(fake_input_playing);
	playlist_import_cancel_deferred_play();
	g_assert_true(import_test_pump_until_length(total + 1, 5000));
	g_assert_false(fake_input_playing);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_explicit_play_cancels_deferred_play(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	guint total;

	reset_state();
	add_entry("/base/last.mp3", "last", -1);
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(fake_input_playing);
	playlist_eof_reached();
	g_assert_false(fake_input_playing);
	playlist_play();
	g_assert_true(fake_input_playing);
	g_assert_true(import_test_pump_until_length(total + 1, 5000));
	g_assert_cmpint(get_playlist_position(), ==, 0);
	g_assert_cmpstr(playlist_get_filename(get_playlist_position()), ==,
			"/base/last.mp3");
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

void playlist_model_import_deferred_register_tests(void)
{
	g_test_add_func("/playlist-model/import-eof-arms-deferred-play",
			test_eof_before_first_batch);
	g_test_add_func("/playlist-model/import-eof-no-advance-stops",
			test_eof_no_advance_does_not_resume);
	g_test_add_func("/playlist-model/import-stop-cancels-deferred",
			test_stop_cancels_deferred_play);
	g_test_add_func("/playlist-model/import-explicit-play-cancels-deferred",
			test_explicit_play_cancels_deferred_play);
}
