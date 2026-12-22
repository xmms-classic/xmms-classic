#include <gtk/gtk.h>
#include <glib.h>
#include <string.h>

#include "../xmms/util_text.h"

static void test_filters_typographic_punctuation(void)
{
	gchar *out;

	out = util_filter_text("The world\xe2\x80\x99s #1");
	g_assert_cmpstr(out, ==, "The world's #1");
	g_free(out);

	out = util_filter_text("\xe2\x80\x9cquoted\xe2\x80\x9d");
	g_assert_cmpstr(out, ==, "\"quoted\"");
	g_free(out);

	out = util_filter_text("a\342\200\223" "b\342\200\224" "c");
	g_assert_cmpstr(out, ==, "a-b-c");
	g_free(out);

	out = util_filter_text("wait\342\200\246");
	g_assert_cmpstr(out, ==, "wait...");
	g_free(out);

	out = util_filter_text("low\342\200\232" "quote");
	g_assert_cmpstr(out, ==, "low,quote");
	g_free(out);
}

static void test_leaves_other_text_untouched(void)
{
	static const gchar *const cases[] = {
		"plain ascii 1998",
		"caf\xc3\xa9",
		"\xe3\x81\x82\xe3\x81\x84\xe3\x81\x86",
		"r\xe2\x82\xac Euro",
		"",
	};
	gchar *out;
	gsize i;

	for (i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		out = util_filter_text(cases[i]);
		g_assert_nonnull(out);
		g_assert_cmpstr(out, ==, cases[i]);
		g_free(out);
	}
}

static void test_filter_is_idempotent(void)
{
	const gchar garbled[] = "The world\xe2\x80\x99s (a\xe2\x80\x93"
				"b\xe2\x80\xa6)";
	gchar *once, *twice;

	once = util_filter_text(garbled);
	twice = util_filter_text(once);
	g_assert_cmpstr(once, ==, twice);
	g_free(twice);
	g_free(once);
}

static void test_handles_null(void)
{
	g_assert_null(util_filter_text(NULL));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/text/filter-typographic-punctuation",
	                test_filters_typographic_punctuation);
	g_test_add_func("/text/leaves-other-text-untouched",
	                test_leaves_other_text_untouched);
	g_test_add_func("/text/filter-is-idempotent", test_filter_is_idempotent);
	g_test_add_func("/text/handles-null", test_handles_null);
	return g_test_run();
}
