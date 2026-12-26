#include <glib.h>

#include "../xmms/jtf_prepare.h"
#include "../xmms/jtf_result_model.h"
#include "../xmms/jtf_search.h"

static GArray *match(const gchar *query, const JtfSearchEntry *entries,
                     guint n_entries)
{
	return jtf_search_positions(entries, n_entries, query);
}

static void assert_positions(GArray *positions, const guint *expected,
                             guint n_expected)
{
	guint i;

	g_assert_nonnull(positions);
	g_assert_cmpuint(positions->len, ==, n_expected);
	for (i = 0; i < n_expected; i++)
		g_assert_cmpuint(g_array_index(positions, guint, i), ==,
				 expected[i]);
	g_array_free(positions, TRUE);
}

static void test_empty_query_matches_every_entry(void)
{
	const JtfSearchEntry entries[] = {
		{ "Alpha", "/music/alpha.mp3" },
		{ "Beta", "/music/beta.mp3" },
	};
	const guint expected[] = { 0, 1 };

	assert_positions(match("", entries, G_N_ELEMENTS(entries)),
			 expected, G_N_ELEMENTS(expected));
}

static void test_every_word_must_match_title_or_filename(void)
{
	const JtfSearchEntry entries[] = {
		{ "Blue Monday", "/music/neworder/586.mp3" },
		{ "Blue Sunday", "/music/sunday.mp3" },
		{ "Red Monday", "/music/red.mp3" },
	};
	const guint expected[] = { 0 };

	assert_positions(match("blue monday", entries, G_N_ELEMENTS(entries)),
			 expected, G_N_ELEMENTS(expected));
}

static void test_match_is_case_insensitive(void)
{
	const JtfSearchEntry entries[] = {
		{ "The Great Gig in the Sky", "/music/pink-floyd/09.mp3" },
	};
	const guint expected[] = { 0 };

	assert_positions(match("GREAT sky", entries, G_N_ELEMENTS(entries)),
			 expected, G_N_ELEMENTS(expected));
}

static void test_single_letter_matches_anywhere_in_title_or_filename(void)
{
	const JtfSearchEntry entries[] = {
		{ "Alpha", "/music/one.mp3" },
		{ "Beta", "/music/two.mp3" },
		{ "Gamma", "/music/three.mp3" },
	};
	const guint title_hit[] = { 0 };
	const guint filename_hit[] = { 1 };

	assert_positions(match("l", entries, G_N_ELEMENTS(entries)),
			 title_hit, G_N_ELEMENTS(title_hit));
	assert_positions(match("w", entries, G_N_ELEMENTS(entries)),
			 filename_hit, G_N_ELEMENTS(filename_hit));
	assert_positions(match("z", entries, G_N_ELEMENTS(entries)), NULL, 0);
}

static void test_missing_title_is_treated_as_empty(void)
{
	const JtfSearchEntry entries[] = {
		{ NULL, "/music/alpha.mp3" },
		{ "Beta", "/music/beta.mp3" },
	};
	const guint expected[] = { 0 };

	assert_positions(match("alpha", entries, G_N_ELEMENTS(entries)),
			 expected, G_N_ELEMENTS(expected));
}

static void test_blank_query_matches_every_entry(void)
{
	const JtfSearchEntry entries[] = {
		{ "Alpha", "/music/alpha.mp3" },
		{ "Beta", "/music/beta.mp3" },
	};
	const guint expected[] = { 0, 1 };

	assert_positions(match("   ", entries, G_N_ELEMENTS(entries)),
			 expected, G_N_ELEMENTS(expected));
}


static void row_free(gpointer data)
{
	PlaylistRow *row = data;

	if (!row)
		return;
	g_free(row->filename);
	g_free(row->title);
	g_free(row);
}

static GPtrArray *make_rows(guint count, gboolean reverse_titles)
{
	GPtrArray *rows = g_ptr_array_new_with_free_func(row_free);
	guint i;

	for (i = 0; i < count; i++)
	{
		PlaylistRow *row = g_new0(PlaylistRow, 1);
		guint title_index = reverse_titles ? count - 1 - i : i;

		row->position = (gint) i;
		row->id = i + 1;
		row->title = g_strdup_printf("Track %05u", title_index);
		row->filename = g_strdup_printf("/music/%05u.mp3", i);
		row->queue_position = (i % 7 == 0) ? (gint) (i / 7) : -1;
		g_ptr_array_add(rows, row);
	}
	return rows;
}

typedef struct
{
	guint count;
	gboolean reverse_titles;
	gboolean block_first;
	gint calls;
} PrepareFixture;

static GPtrArray *fixture_snapshot(gpointer data, GCancellable *cancellable)
{
	PrepareFixture *fixture = data;
	gint call = g_atomic_int_add(&fixture->calls, 1);

	if (fixture->block_first && call == 0)
	{
		guint i;

		for (i = 0; i < 5000 && !g_cancellable_is_cancelled(cancellable);
		     i++)
			g_usleep(1000);
		if (g_cancellable_is_cancelled(cancellable))
			return NULL;
	}
	return make_rows(fixture->count, fixture->reverse_titles);
}

typedef struct
{
	GMainLoop *loop;
	guint callbacks;
	guint expected_callbacks;
	guint64 expected_generation;
	guint64 last_generation;
	guint last_length;
	gint first_position;
	gint last_position;
	gchar *first_title;
	gchar *last_title;
	gboolean timeout;
	gint64 submitted_us;
	gint64 completion_us;
} PrepareProbe;

static void probe_result(JtfPreparedResult *result, gpointer user_data)
{
	PrepareProbe *probe = user_data;
	const PlaylistRow *first, *last;
	guint length = jtf_prepared_result_length(result);

	probe->callbacks++;
	probe->last_generation = result->generation;
	probe->last_length = length;
	g_clear_pointer(&probe->first_title, g_free);
	g_clear_pointer(&probe->last_title, g_free);
	first = jtf_prepared_result_row_at(result, 0);
	last = length ? jtf_prepared_result_row_at(result, length - 1) : NULL;
	probe->first_position = first ? first->position : -1;
	probe->last_position = last ? last->position : -1;
	probe->first_title = first ? g_strdup(first->title) : NULL;
	probe->last_title = last ? g_strdup(last->title) : NULL;
	probe->completion_us = probe->submitted_us ?
		g_get_monotonic_time() - probe->submitted_us : 0;
	jtf_prepared_result_free(result);
	if (probe->callbacks >= probe->expected_callbacks &&
	    (probe->expected_generation == 0 ||
	     probe->last_generation == probe->expected_generation) &&
	    probe->loop)
		g_main_loop_quit(probe->loop);
}

static gboolean probe_timeout(gpointer data)
{
	PrepareProbe *probe = data;

	probe->timeout = TRUE;
	if (probe->loop)
		g_main_loop_quit(probe->loop);
	return G_SOURCE_REMOVE;
}

static void wait_for_calls(PrepareFixture *fixture, gint calls)
{
	guint i;
	gint seen = 0;

	for (i = 0; i < 5000 && seen < calls; i++)
	{
		seen = g_atomic_int_get(&fixture->calls);
		g_usleep(1000);
	}
	g_assert_cmpint(seen, >=, calls);
}

static void test_search_cancellable(void)
{
	const JtfSearchEntry entries[] = {
		{ "Alpha", "/music/alpha.mp3" },
		{ "Beta", "/music/beta.mp3" },
	};
	GCancellable *cancellable = g_cancellable_new();
	GError *error = NULL;
	GArray *positions;

	g_cancellable_cancel(cancellable);
	positions = jtf_search_positions_cancellable(entries,
						     G_N_ELEMENTS(entries),
						     "alpha", cancellable,
						     &error);
	g_assert_null(positions);
	g_assert_error(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
	g_clear_error(&error);
	g_object_unref(cancellable);
}

static void test_prepare_latest_query(void)
{
	PrepareFixture fixture = { .count = 100000, .block_first = TRUE };
	PrepareProbe probe = { 0 };
	JtfPrepare *prepare;
	gint64 input_started, input_us;
	guint timeout_id;

	probe.loop = g_main_loop_new(NULL, FALSE);
	probe.expected_callbacks = 1;
	probe.expected_generation = 2;
	prepare = jtf_prepare_new(fixture_snapshot, &fixture, NULL,
				  probe_result, &probe, NULL);
	jtf_prepare_submit(prepare, 1, "Track 00000", FALSE);
	wait_for_calls(&fixture, 1);
	input_started = g_get_monotonic_time();
	probe.submitted_us = input_started;
	jtf_prepare_submit(prepare, 2, "Track 99999", FALSE);
	input_us = g_get_monotonic_time() - input_started;
	timeout_id = g_timeout_add_seconds(5, probe_timeout, &probe);
	g_main_loop_run(probe.loop);
	g_source_remove(timeout_id);
	jtf_prepare_free(prepare);
	g_assert_false(probe.timeout);
	g_assert_cmpuint(probe.callbacks, ==, 1);
	g_assert_cmpuint(probe.last_generation, ==, 2);
	g_assert_cmpuint(probe.last_length, ==, 1);
	g_assert_cmpint(probe.first_position, ==, 99999);
	g_assert_cmpstr(probe.first_title, ==, "Track 99999");
	g_test_message("jtf latest input=%" G_GINT64_FORMAT
		       "us completion=%" G_GINT64_FORMAT "us",
		       input_us, probe.completion_us);
	g_assert_cmpint(input_us, <, 100000);
	g_main_loop_unref(probe.loop);
	g_free(probe.first_title);
	g_free(probe.last_title);
}

static void test_prepare_sort_100k(void)
{
	PrepareFixture fixture = { .count = 100000, .reverse_titles = TRUE };
	PrepareProbe probe = { 0 };
	JtfPrepare *prepare;
	guint timeout_id;

	probe.loop = g_main_loop_new(NULL, FALSE);
	probe.expected_callbacks = 1;
	probe.expected_generation = 1;
	prepare = jtf_prepare_new(fixture_snapshot, &fixture, NULL,
				  probe_result, &probe, NULL);
	probe.submitted_us = g_get_monotonic_time();
	jtf_prepare_submit(prepare, 1, "track", TRUE);
	timeout_id = g_timeout_add_seconds(10, probe_timeout, &probe);
	g_main_loop_run(probe.loop);
	g_source_remove(timeout_id);
	jtf_prepare_free(prepare);
	g_assert_false(probe.timeout);
	g_assert_cmpuint(probe.callbacks, ==, 1);
	g_assert_cmpuint(probe.last_length, ==, 100000);
	g_assert_cmpint(probe.first_position, ==, 99999);
	g_assert_cmpstr(probe.first_title, ==, "Track 00000");
	g_assert_cmpint(probe.last_position, ==, 0);
	g_assert_cmpstr(probe.last_title, ==, "Track 99999");
	g_main_loop_unref(probe.loop);
	g_free(probe.first_title);
	g_free(probe.last_title);
}

static void test_prepare_cancel_on_free(void)
{
	PrepareFixture fixture = { .count = 100000, .block_first = TRUE };
	PrepareProbe probe = { 0 };
	JtfPrepare *prepare;
	gint64 started, elapsed;

	prepare = jtf_prepare_new(fixture_snapshot, &fixture, NULL,
				  probe_result, &probe, NULL);
	jtf_prepare_submit(prepare, 1, "", FALSE);
	wait_for_calls(&fixture, 1);
	started = g_get_monotonic_time();
	jtf_prepare_free(prepare);
	elapsed = g_get_monotonic_time() - started;
	g_assert_cmpint(elapsed, <, 1000000);
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_cmpuint(probe.callbacks, ==, 0);
}

typedef struct
{
	guint changes;
	guint removed;
	guint added;
} ModelChanges;

static void model_changed(GListModel *model, guint position, guint removed,
			  guint added, gpointer user_data)
{
	ModelChanges *changes = user_data;

	(void) model;
	(void) position;
	changes->changes++;
	changes->removed = removed;
	changes->added = added;
}

static void test_result_model_lazy(void)
{
	JtfPreparedResult *result = g_new0(JtfPreparedResult, 1);
	JtfPreparedResult *small = g_new0(JtfPreparedResult, 1);
	JtfResultModel *model = jtf_result_model_new();
	GListModel *list = G_LIST_MODEL(model);
	JtfResultItem *item, *again;
	ModelChanges changed = { 0 };
	guint i;

	result->rows = make_rows(100000, FALSE);
	result->positions = g_array_sized_new(FALSE, FALSE, sizeof(guint),
					      100000);
	for (i = 0; i < 100000; i++)
		g_array_append_val(result->positions, i);
	g_signal_connect(model, "items-changed",
			 G_CALLBACK(model_changed), &changed);
	jtf_result_model_take_result(model, result);
	g_assert_cmpuint(g_list_model_get_n_items(list), ==, 100000);
	g_assert_cmpuint(changed.changes, ==, 1);
	g_assert_cmpuint(changed.removed, ==, 0);
	g_assert_cmpuint(changed.added, ==, 100000);
	item = JTF_RESULT_ITEM(g_list_model_get_item(list, 99999));
	again = JTF_RESULT_ITEM(g_list_model_get_item(list, 99999));
	g_assert_true(item == again);
	g_assert_cmpstr(jtf_result_item_get_title(item), ==, "Track 99999");
	g_assert_cmpint(jtf_result_item_get_position(item), ==, 99999);
	g_assert_cmpuint(jtf_result_item_get_id(item), ==, 100000);
	g_assert_cmpstr(jtf_result_item_get_queue(item), ==, " ");
	g_object_unref(again);
	g_object_unref(item);
	small->rows = make_rows(1, FALSE);
	small->positions = g_array_new(FALSE, FALSE, sizeof(guint));
	i = 0;
	g_array_append_val(small->positions, i);
	jtf_result_model_take_result(model, small);
	g_assert_cmpuint(g_list_model_get_n_items(list), ==, 1);
	g_assert_cmpuint(changed.changes, ==, 2);
	g_assert_cmpuint(changed.removed, ==, 100000);
	g_assert_cmpuint(changed.added, ==, 1);
	g_assert_cmpint(jtf_result_model_find_id(model, 1), ==, 0);
	g_assert_cmpint(jtf_result_model_find_id(model, 2), ==, -1);
	g_object_unref(model);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/jtf/search-empty-query",
			test_empty_query_matches_every_entry);
	g_test_add_func("/jtf/search-all-words",
			test_every_word_must_match_title_or_filename);
	g_test_add_func("/jtf/search-case-insensitive",
			test_match_is_case_insensitive);
	g_test_add_func("/jtf/search-single-letter",
			test_single_letter_matches_anywhere_in_title_or_filename);
	g_test_add_func("/jtf/search-missing-title",
			test_missing_title_is_treated_as_empty);
	g_test_add_func("/jtf/search-blank-query",
			test_blank_query_matches_every_entry);
	g_test_add_func("/jtf/search-cancellable", test_search_cancellable);
	g_test_add_func("/jtf/prepare-latest-query",
			test_prepare_latest_query);
	g_test_add_func("/jtf/prepare-sort-100k", test_prepare_sort_100k);
	g_test_add_func("/jtf/prepare-cancel-on-free",
			test_prepare_cancel_on_free);
	g_test_add_func("/jtf/result-model-lazy", test_result_model_lazy);
	return g_test_run();
}
