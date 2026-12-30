#include <glib.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist-model-test.h"
#include "playlist-import-test-support.h"
#include "test-tree-support.h"

static void pump_partial(guint initial, guint total)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		guint length;

		g_main_context_iteration(NULL, FALSE);
		length = import_test_playlist_length();
		if (length > initial && length < total)
			return;
		g_usleep(1000);
	}
	g_error("import did not deliver a partial batch");
}

static void assert_tail_matches(GList *actual, GList *expected)
{
	GList *got = g_list_nth(actual, 1);

	while (expected && got)
	{
		g_assert_cmpstr(got->data, ==, expected->data);
		expected = g_list_next(expected);
		got = g_list_next(got);
	}
}

static void test_fixed_anchor_edits_above(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected, *actual;
	guint total;

	reset_state();
	add_entry("/base/first.mp3", "first", -1);
	add_entry("/base/anchor.mp3", "anchor", -1);
	add_entry("/base/last.mp3", "last", -1);
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, 1, TRUE);
	pump_partial(3, total + 3);

	__playlist_ins("/manual/new.mp3", 0);
	playlist_delete_index(1);
	g_assert_true(import_test_pump_until_length(total + 3, 5000));
	actual = import_test_playlist_filenames();
	g_assert_cmpstr(actual->data, ==, "/manual/new.mp3");
	assert_tail_matches(actual, expected);
	{
		GList *anchor = g_list_nth(actual, total + 1);

		g_assert_nonnull(anchor);
		g_assert_cmpstr(anchor->data, ==, "/base/anchor.mp3");
		g_assert_cmpstr(g_list_next(anchor)->data, ==,
				"/base/last.mp3");
	}
	g_list_free_full(actual, g_free);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_fixed_anchor_removed_fallback(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected, *actual;
	guint total;
	guint length;

	reset_state();
	add_entry("/base/first.mp3", "first", -1);
	add_entry("/base/anchor.mp3", "anchor", -1);
	add_entry("/base/last.mp3", "last", -1);
	root = import_tree_make(150, &files);
	expected = import_tree_expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, 1, TRUE);
	pump_partial(3, total + 3);

	length = import_test_playlist_length();
	playlist_delete_index((glong) (length - 2));
	g_assert_true(import_test_pump_until_length(total + 2, 5000));
	actual = import_test_playlist_filenames();
	g_assert_cmpstr(actual->data, ==, "/base/first.mp3");
	assert_tail_matches(actual, expected);
	{
		GList *last = g_list_last(actual);

		g_assert_nonnull(last);
		g_assert_cmpstr(last->data, ==, "/base/last.mp3");
	}
	g_list_free_full(actual, g_free);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

void playlist_model_import_anchor_register_tests(void)
{
	g_test_add_func("/playlist-model/import-fixed-anchor-edits",
			test_fixed_anchor_edits_above);
	g_test_add_func("/playlist-model/import-fixed-anchor-removed",
			test_fixed_anchor_removed_fallback);
}
