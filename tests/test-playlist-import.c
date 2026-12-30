#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist-model-test.h"

typedef struct
{
	GString *path;
	gboolean mp3;
}
TreeFile;

static void tree_file_free(gpointer data)
{
	TreeFile *file = data;

	g_string_free(file->path, TRUE);
	g_free(file);
}

static void write_tree_file(const gchar *root, const gchar *relative,
			    gboolean mp3, GPtrArray *files)
{
	gchar *path = g_build_filename(root, relative, NULL);
	gchar *parent = g_path_get_dirname(path);
	gboolean written;

	g_mkdir_with_parents(parent, 0700);
	written = g_file_set_contents(path, "data", 4, NULL);
	g_assert_true(written);
	if (files)
	{
		TreeFile *file = g_new0(TreeFile, 1);

		file->path = g_string_new(path);
		file->mp3 = mp3;
		g_ptr_array_add(files, file);
	}
	g_free(parent);
	g_free(path);
}

static gchar *make_tree(guint count, GPtrArray **files_out)
{
	GError *error = NULL;
	GPtrArray *files = g_ptr_array_new_with_free_func(tree_file_free);
	gchar *root = g_dir_make_tmp("xmms-playlist-import-XXXXXX", &error);

	g_assert_no_error(error);
	g_assert_nonnull(root);
	for (guint i = 0; i < count; i++)
	{
		gchar *relative = g_strdup_printf("%c/track-%04u%s",
			(gchar) ('a' + i % 3), i,
			i % 5 == 0 ? ".txt" : ".mp3");

		write_tree_file(root, relative,
			g_str_has_suffix(relative, ".mp3"), files);
		g_free(relative);
	}
	write_tree_file(root, "top.mp3", TRUE, files);
	write_tree_file(root, "ignored.txt", FALSE, files);
	if (files_out)
		*files_out = files;
	else
		g_ptr_array_free(files, TRUE);
	return root;
}

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (!dir)
	{
		g_unlink(path);
		return;
	}
	while ((name = g_dir_read_name(dir)) != NULL)
	{
		gchar *child = g_build_filename(path, name, NULL);

		remove_tree(child);
		g_free(child);
	}
	g_dir_close(dir);
	g_rmdir(path);
}

static GList *expected_paths(GPtrArray *files)
{
	GList *expected = NULL;

	for (guint i = 0; i < files->len; i++)
	{
		TreeFile *file = g_ptr_array_index(files, i);

		if (file->mp3)
			expected = g_list_prepend(expected,
				g_strdup(file->path->str));
	}
	return g_list_sort(expected, playlist_sort_str_by_path_cmpfunc);
}

static guint playlist_length(void)
{
	guint length;

	PL_LOCK();
	length = g_list_length(playlist);
	PL_UNLOCK();
	return length;
}

static GList *playlist_filenames(void)
{
	GList *names = NULL, *node;

	PL_LOCK();
	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;

		names = g_list_prepend(names, g_strdup(entry->filename));
	}
	PL_UNLOCK();
	return g_list_reverse(names);
}

static void assert_paths(GList *expected)
{
	GList *actual = playlist_filenames();
	GList *a = actual, *e = expected;

	while (a && e)
	{
		g_assert_cmpstr(a->data, ==, e->data);
		a = g_list_next(a);
		e = g_list_next(e);
	}
	g_assert_null(e);
	g_assert_null(a);
	g_list_free_full(actual, g_free);
}

static gboolean pump_until_length(guint target, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		gboolean dispatched = g_main_context_iteration(NULL, FALSE);

		if (playlist_length() >= target)
			return TRUE;
		if (!dispatched)
			g_usleep(1000);
	}
	return playlist_length() >= target;
}

static void test_import_batches_ordered(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	guint total, previous = 0, max_step = 0;
	gboolean saw_partial = FALSE;
	gint64 deadline;

	reset_state();
	root = make_tree(150, &files);
	{
		gchar *loop = g_build_filename(root, "a", "loop", NULL);
		gint rc = symlink(root, loop);

		g_assert_cmpint(rc, ==, 0);
		g_free(loop);
	}
	expected = expected_paths(files);
	total = g_list_length(expected);
	g_assert_cmpuint(playlist_ins_dir(root, -1, TRUE), ==, 0);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		guint length;

		g_main_context_iteration(NULL, FALSE);
		length = playlist_length();
		if (length > previous)
		{
			guint step = length - previous;

			if (length < total)
				saw_partial = TRUE;
			if (step > max_step)
				max_step = step;
			previous = length;
		}
		if (length == total)
			break;
		if (length == previous)
			g_usleep(1000);
	}
	g_assert_true(saw_partial);
	g_assert_cmpuint(max_step, <=, 64);
	g_assert_cmpuint(playlist_length(), ==, total);
	assert_paths(expected);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_import_cancel_on_clear(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	guint total;
	gint64 deadline;

	reset_state();
	root = make_tree(200, &files);
	total = 0;
	for (guint i = 0; i < files->len; i++)
		total += ((TreeFile *) g_ptr_array_index(files, i))->mp3;
	playlist_ins_dir(root, -1, TRUE);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		guint length;

		g_main_context_iteration(NULL, FALSE);
		length = playlist_length();
		if (length > 0 && length < total)
			break;
		g_usleep(1000);
	}
	g_assert_cmpuint(playlist_length(), >, 0);
	g_assert_cmpuint(playlist_length(), <, total);
	playlist_clear();
	deadline = g_get_monotonic_time() + 50 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_assert_cmpuint(playlist_length(), ==, 0);
		g_usleep(1000);
	}
	playlist_ins_dir(root, -1, TRUE);
	playlist_clear();
	deadline = g_get_monotonic_time() + 50 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_assert_cmpuint(playlist_length(), ==, 0);
		g_usleep(1000);
	}
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_import_edits_and_search(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected, *e;
	GCancellable *cancelled = g_cancellable_new();
	gchar *deleted = NULL;
	gboolean deleted_set = FALSE;
	gint64 deadline;
	guint total;

	reset_state();
	add_entry("/base/first.mp3", "base", -1);
	root = make_tree(150, &files);
	expected = expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, -1, TRUE);
	g_cancellable_cancel(cancelled);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		GPtrArray *rows;
		guint length;

		g_main_context_iteration(NULL, FALSE);
		length = playlist_length();
		rows = playlist_snapshot_rows_cancellable(NULL);
		g_assert_nonnull(rows);
		g_assert_cmpuint(rows->len, ==, length);
		for (guint i = 0; i < rows->len; i++)
		{
			PlaylistRow *row = g_ptr_array_index(rows, i);

			g_assert_cmpint(row->position, ==, (gint) i);
			g_assert_nonnull(row->filename);
		}
		playlist_rows_free(rows);
		if (length > 1 && !deleted_set)
		{
			g_assert_null(playlist_snapshot_rows_cancellable(
				cancelled));
			deleted = playlist_get_filename(1);
			playlist_delete_index(1);
			__playlist_ins("/manual/inserted.mp3", 0);
			deleted_set = TRUE;
		}
		if (deleted_set && length == total + 1)
			break;
		if (!deleted_set)
			g_usleep(1000);
	}
	g_assert_true(deleted_set);
	g_assert_cmpuint(playlist_length(), ==, total + 1);
	g_assert_cmpstr(playlist_get_filename(0), ==, "/manual/inserted.mp3");
	g_assert_cmpstr(playlist_get_filename(1), ==, "/base/first.mp3");
	e = expected;
	while (e)
	{
		GList *next = g_list_next(e);

		if (g_strcmp0(e->data, deleted) == 0)
		{
			GList *link = e;

			e = next;
			expected = g_list_delete_link(expected, link);
			continue;
		}
		e = next;
	}
	{
		GList *actual = playlist_filenames();
		GList *head = actual;

		g_assert_cmpstr(head->data, ==, "/manual/inserted.mp3");
		head = g_list_next(head);
		g_assert_nonnull(head);
		g_assert_cmpstr(head->data, ==, "/base/first.mp3");
		head = g_list_next(head);
		{
			GList *want = expected;
			GList *got = head;

			while (want && got)
			{
				g_assert_cmpstr(got->data, ==, want->data);
				want = g_list_next(want);
				got = g_list_next(got);
			}
			g_assert_null(want);
			g_assert_null(got);
		}
		g_list_free_full(actual, g_free);
	}
	g_free(deleted);
	g_object_unref(cancelled);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_import_fixed_position(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected, *actual;
	guint total;

	reset_state();
	add_entry("/base/one.mp3", "one", -1);
	add_entry("/base/two.mp3", "two", -1);
	root = make_tree(90, &files);
	expected = expected_paths(files);
	total = g_list_length(expected);
	playlist_ins_dir(root, 1, TRUE);
	g_assert_true(pump_until_length(total + 2, 5000));
	actual = playlist_filenames();
	g_assert_cmpstr(actual->data, ==, "/base/one.mp3");
	{
		const gchar *last = g_list_nth_data(actual, total + 1);

		g_assert_nonnull(last);
		g_assert_cmpstr(last, ==, "/base/two.mp3");
	}
	{
		GList *want = expected;
		GList *got = g_list_next(actual);

		while (want && got && g_list_next(got))
		{
			g_assert_cmpstr(got->data, ==, want->data);
			want = g_list_next(want);
			got = g_list_next(got);
		}
		g_assert_null(want);
	}
	g_list_free_full(actual, g_free);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();
}

static void test_import_failures_and_sync(void)
{
	gchar *root;
	GPtrArray *files = NULL;
	GList *expected;
	gint64 deadline;

	reset_state();
	g_assert_cmpuint(playlist_ins_dir("/nonexistent/xmms-import-dir",
		-1, TRUE), ==, 0);
	playlist_add_dir("/nonexistent/xmms-import-dir");
	deadline = g_get_monotonic_time() + 50 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	g_assert_cmpuint(playlist_length(), ==, 0);

	root = make_tree(5, &files);
	playlist_add_dir(root);
	g_assert_true(pump_until_length(5, 5000));
	{
		GList *actual = playlist_filenames();
		GList *want;

		expected = expected_paths(files);
		want = expected;
		for (GList *got = actual; got; got = g_list_next(got))
		{
			g_assert_nonnull(want);
			g_assert_cmpstr(got->data, ==, want->data);
			want = g_list_next(want);
		}
		g_assert_null(want);
		g_list_free_full(actual, g_free);
		g_list_free_full(expected, g_free);
	}
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();

	root = make_tree(5, &files);
	expected = expected_paths(files);
	g_assert_cmpuint(playlist_ins_dir(root, -1, FALSE), ==,
			 g_list_length(expected));
	assert_paths(expected);
	g_list_free_full(expected, g_free);
	g_ptr_array_free(files, TRUE);
	remove_tree(root);
	g_free(root);
	reset_state();
}

void playlist_model_import_register_tests(void)
{
	g_test_add_func("/playlist-model/import-batches-ordered",
			test_import_batches_ordered);
	g_test_add_func("/playlist-model/import-cancel-on-clear",
			test_import_cancel_on_clear);
	g_test_add_func("/playlist-model/import-edits-and-search",
			test_import_edits_and_search);
	g_test_add_func("/playlist-model/import-fixed-position",
			test_import_fixed_position);
	g_test_add_func("/playlist-model/import-failures-and-sync",
			test_import_failures_and_sync);
}

gboolean input_check_file(gchar *filename)
{
	return g_str_has_suffix(filename, ".mp3");
}

GList *input_scan_dir(gchar *dir)
{
	(void) dir;
	return NULL;
}
