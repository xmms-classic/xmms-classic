#include <glib.h>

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
	return g_test_run();
}
