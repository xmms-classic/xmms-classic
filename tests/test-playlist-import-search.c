#include <glib.h>
#include <string.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist-model-test.h"
#include "playlist-import-test-support.h"
#include "test-tree-support.h"
#include "jtf_prepare.h"

typedef struct
{
	GMutex lock;
	GCond cond;
	guint snapshots;
	guint snapshot_len;
	guint callbacks;
	guint64 generation;
	guint result_length;
	guint first_position;
	gchar *first_filename;
}
SearchState;

static GPtrArray *search_snapshot(gpointer data, GCancellable *cancellable)
{
	SearchState *state = data;
	GPtrArray *rows = playlist_snapshot_rows_cancellable(cancellable);

	g_mutex_lock(&state->lock);
	if (rows)
	{
		state->snapshots++;
		state->snapshot_len = rows->len;
	}
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	return rows;
}

static void search_result(JtfPreparedResult *result, gpointer data)
{
	SearchState *state = data;

	g_mutex_lock(&state->lock);
	state->callbacks++;
	state->generation = result->generation;
	state->result_length = jtf_prepared_result_length(result);
	state->first_position = G_MAXUINT;
	g_clear_pointer(&state->first_filename, g_free);
	if (state->result_length > 0)
	{
		const PlaylistRow *row = jtf_prepared_result_row_at(result, 0);

		state->first_position = row->position;
		state->first_filename = g_strdup(row->filename);
	}
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	jtf_prepared_result_free(result);
}

static gboolean wait_for_snapshots(SearchState *state, guint target,
				   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;
	gboolean reached;

	g_mutex_lock(&state->lock);
	while (state->snapshots < target &&
	       g_get_monotonic_time() < deadline)
		g_cond_wait_until(&state->cond, &state->lock, deadline);
	reached = state->snapshots >= target;
	g_mutex_unlock(&state->lock);
	return reached;
}

static gboolean pump_for_callbacks(SearchState *state, guint target,
				   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;
	gboolean reached;

	for (;;)
	{
		g_mutex_lock(&state->lock);
		reached = state->callbacks >= target;
		g_mutex_unlock(&state->lock);
		if (reached)
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
}

static void init_state(SearchState *state)
{
	memset(state, 0, sizeof *state);
	g_mutex_init(&state->lock);
	g_cond_init(&state->cond);
}

static void clear_state(SearchState *state)
{
	g_free(state->first_filename);
	g_mutex_clear(&state->lock);
	g_cond_clear(&state->cond);
}

static void test_live_search_while_importing(void)
{
	GError *error = NULL;
	gchar *root;
	GPtrArray *files;
	SearchState all_state, needle_state, final_state;
	JtfPrepare *all_prepare, *needle_prepare, *final_prepare;
	gint64 deadline;
	guint total = 1500;
	guint partial = 0;
	guint snap_len;

	reset_state();
	root = g_dir_make_tmp("xmms-playlist-search-XXXXXX", &error);
	g_assert_no_error(error);
	g_assert_nonnull(root);
	files = g_ptr_array_new_with_free_func(import_tree_file_free);
	for (guint i = 0; i < total - 1; i++)
	{
		gchar *name = g_strdup_printf("track-%04u.mp3", i);

		import_tree_write_file(root, name, TRUE, files);
		g_free(name);
	}
	import_tree_write_file(root, "z-needle.mp3", TRUE, files);
	g_assert_cmpuint(files->len, ==, total);

	playlist_ins_dir(root, -1, TRUE);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		partial = import_test_playlist_length();
		if (partial > 0 && partial < total)
			break;
		g_usleep(1000);
	}
	g_assert_cmpuint(partial, >, 0);
	g_assert_cmpuint(partial, <, total);

	init_state(&all_state);
	init_state(&needle_state);
	init_state(&final_state);
	all_prepare = jtf_prepare_new(search_snapshot, &all_state, NULL,
				     search_result, &all_state, NULL);
	needle_prepare = jtf_prepare_new(search_snapshot, &needle_state, NULL,
					search_result, &needle_state, NULL);
	final_prepare = jtf_prepare_new(search_snapshot, &final_state, NULL,
				       search_result, &final_state, NULL);

	jtf_prepare_submit(all_prepare, 1, "", FALSE);
	g_assert_true(wait_for_snapshots(&all_state, 1, 2000));
	g_mutex_lock(&all_state.lock);
	snap_len = all_state.snapshot_len;
	g_mutex_unlock(&all_state.lock);
	g_assert_cmpuint(snap_len, ==, partial);

	jtf_prepare_submit(needle_prepare, 2, "z-needle", FALSE);
	g_assert_true(wait_for_snapshots(&needle_state, 1, 2000));
	g_mutex_lock(&needle_state.lock);
	g_assert_cmpuint(needle_state.snapshot_len, <, total);
	g_mutex_unlock(&needle_state.lock);

	g_assert_true(pump_for_callbacks(&all_state, 1, 5000));
	g_assert_true(pump_for_callbacks(&needle_state, 1, 5000));
	g_mutex_lock(&all_state.lock);
	g_assert_cmpuint(all_state.generation, ==, 1);
	g_assert_cmpuint(all_state.result_length, ==, snap_len);
	g_mutex_unlock(&all_state.lock);
	g_mutex_lock(&needle_state.lock);
	g_assert_cmpuint(needle_state.generation, ==, 2);
	g_assert_cmpuint(needle_state.result_length, ==, 0);
	g_mutex_unlock(&needle_state.lock);

	g_assert_true(import_test_pump_until_length(total, 10000));
	jtf_prepare_submit(final_prepare, 3, "z-needle", FALSE);
	g_assert_true(wait_for_snapshots(&final_state, 1, 2000));
	g_assert_true(pump_for_callbacks(&final_state, 1, 5000));
	g_mutex_lock(&final_state.lock);
	g_assert_cmpuint(final_state.generation, ==, 3);
	g_assert_cmpuint(final_state.result_length, ==, 1);
	g_assert_cmpuint(final_state.first_position, ==, total - 1);
	g_assert_nonnull(final_state.first_filename);
	{
		gboolean suffix = g_str_has_suffix(final_state.first_filename,
						   "z-needle.mp3");

		g_assert_true(suffix);
	}
	g_mutex_unlock(&final_state.lock);

	jtf_prepare_free(all_prepare);
	jtf_prepare_free(needle_prepare);
	jtf_prepare_free(final_prepare);
	clear_state(&all_state);
	clear_state(&needle_state);
	clear_state(&final_state);
	g_ptr_array_free(files, TRUE);
	test_remove_tree(root);
	g_free(root);
	reset_state();
}

void playlist_model_import_search_register_tests(void)
{
	g_test_add_func("/playlist-model/import-live-search",
			test_live_search_while_importing);
}
