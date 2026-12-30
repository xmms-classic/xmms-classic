/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include <math.h>
#include <string.h>

#include "../xmms/xmms.h"
#include "../xmms/eq_display.h"
#include "../xmms/eq_graph.h"
#include "../xmms/eq_state.h"
#include "../xmms/defskin/eqmain.xpm"

#ifndef EQ_TEST_SOURCE_DIR
#define EQ_TEST_SOURCE_DIR ".."
#endif

static void test_nominal_frequencies(void)
{
	static const gdouble expected[EQ_DISPLAY_BANDS] = {
		31.25, 62.5, 125.0, 250.0, 500.0,
		1000.0, 2000.0, 4000.0, 8000.0, 16000.0
	};
	gint i;

	for (i = 0; i < EQ_DISPLAY_BANDS; i++)
		g_assert_cmpfloat_with_epsilon(eq_display_nominal_hz[i],
					       expected[i], 1e-9);
}

static void test_feedback_labels(void)
{
	InputEqInfo info = { 0 };
	gchar *text;

	text = eq_display_feedback(EQ_STATE_PREAMP, 1.25f, &info);
	g_assert_cmpstr(text, ==, "EQ: PREAMP: +1.2 DB");
	g_free(text);

	text = eq_display_feedback(0, -3.04f, &info);
	g_assert_cmpstr(text, ==, "EQ: 31.25HZ: -3.0 DB");
	g_free(text);

	text = eq_display_feedback(9, 12.0f, &info);
	g_assert_cmpstr(text, ==, "EQ: 16KHZ: +12.0 DB");
	g_free(text);

	info.playing = TRUE;
	info.available = TRUE;
	text = eq_display_feedback(1, 0.96f, &info);
	g_assert_cmpstr(text, ==, "EQ: 62.5HZ: +1.0 DB");
	g_free(text);

	text = eq_display_feedback(5, 0.0f, &info);
	g_assert_cmpstr(text, ==, "EQ: 1KHZ: +0.0 DB");
	g_free(text);

	info.native = TRUE;
	info.has_frequencies = TRUE;
	info.frequencies[0] = 21.5332;
	info.frequencies[5] = 1687.5;
	text = eq_display_feedback(0, 0.96f, &info);
	g_assert_cmpstr(text, ==, "EQ: 21.53HZ: +1.0 DB");
	g_free(text);

	text = eq_display_feedback(5, -0.96f, &info);
	g_assert_cmpstr(text, ==, "EQ: 1.688KHZ: -1.0 DB");
	g_free(text);

	info.available = FALSE;
	text = eq_display_feedback(2, 0.96f, &info);
	g_assert_cmpstr(text, ==, "EQ UNAVAILABLE: 125HZ: +1.0 DB");
	g_free(text);

	info.playing = FALSE;
	text = eq_display_feedback(2, -0.96f, &info);
	g_assert_cmpstr(text, ==, "EQ: 125HZ: -1.0 DB");
	g_free(text);
}

static void test_frequency_formatting(void)
{
	gchar buf[32];

	eq_display_format_frequency(31.25, buf, sizeof (buf));
	g_assert_cmpstr(buf, ==, "31.25HZ");
	eq_display_format_frequency(62.5, buf, sizeof (buf));
	g_assert_cmpstr(buf, ==, "62.5HZ");
	eq_display_format_frequency(1000.0, buf, sizeof (buf));
	g_assert_cmpstr(buf, ==, "1KHZ");
	eq_display_format_frequency(16000.0, buf, sizeof (buf));
	g_assert_cmpstr(buf, ==, "16KHZ");
	eq_display_format_frequency(0.0, buf, sizeof (buf));
	g_assert_cmpstr(buf, ==, "");
}

static void test_graph_mapping(void)
{
	g_assert_cmpint(eq_graph_preamp_y(0.0f), ==, 9);
	g_assert_cmpint(eq_graph_preamp_y(12.0f), ==, 0);
	g_assert_cmpint(eq_graph_preamp_y(-12.0f), ==, 18);
	g_assert_cmpint(eq_graph_preamp_y(6.0f), ==, 4);
	g_assert_cmpint(eq_graph_preamp_y(-100.0f), ==, 18);
	g_assert_cmpint(eq_graph_band_y(0.0f), ==, 9);
	g_assert_cmpint(eq_graph_band_y(12.0f), ==, 0);
	g_assert_cmpint(eq_graph_band_y(-12.0f), ==, 18);
	g_assert_cmpint(eq_graph_band_y(6.0f), ==, 4);
	g_assert_cmpint(eq_graph_band_y(-6.0f), ==, 14);
	g_assert_cmpint(eq_graph_band_y(NAN), ==, 9);
}

static const gchar *const skin_font[128][6] = {
	['0'] = { ".##.", "#..#", "#..#", "#..#", "#..#", ".##." },
	['1'] = { ".#..", "##..", ".#..", ".#..", ".#..", "###." },
	['2'] = { ".##.", "#..#", "...#", "..#.", ".#..", "####" },
	['3'] = { ".##.", "#..#", "...#", ".##.", "#..#", ".##." },
	['4'] = { "#..#", "#..#", "#..#", "####", "...#", "...#" },
	['5'] = { "####", "#...", "###.", "...#", "#..#", ".##." },
	['6'] = { ".##.", "#...", "#...", "###.", "#..#", ".##." },
	['7'] = { "####", "...#", "..#.", "..#.", ".#..", ".#.." },
	['8'] = { ".##.", "#..#", "#..#", ".##.", "#..#", ".##." },
	['9'] = { ".##.", "#..#", "#..#", ".###", "...#", ".##." },
	['K'] = { "#..#", "#.#.", "##..", "#.#.", "#..#", "#..#" },
	['+'] = { "....", "..#.", "..#.", "###.", "..#.", "...." },
	['-'] = { "....", "....", "....", "###.", "....", "...." },
	['b'] = { "#...", "#...", "###.", "#..#", "#..#", ".##." },
	['d'] = { "...#", "...#", ".###", "#..#", "#..#", ".###" },
	[' '] = { "....", "....", "....", "....", "....", "...." },
};

static gboolean xpm_pixel_is_white(const gchar * const *rows, gint cpp,
				   gint nc, gint x, gint y)
{
	gchar key[8];
	gint i;

	memcpy(key, rows[y] + x * cpp, (gsize) cpp);
	key[cpp] = '\0';
	for (i = 0; i < nc; i++)
		if (!strncmp(skin_eqmain[1 + i], key, (gsize) cpp))
			return strstr(skin_eqmain[1 + i], "#FFFFFF") != NULL;
	return FALSE;
}

static void check_skin_label(gint x0, gint y0, gint w, const gchar * text)
{
	gchar expected[6][64] = { { 0 } };
	gint sheet_w, sheet_h, nc, cpp;
	const gchar * const *rows;
	gint start_x, i, x, y;
	gint text_width = (gint) strlen(text) * 5 - 1;
	gint parsed;

	parsed = sscanf(skin_eqmain[0], "%d %d %d %d",
			&sheet_w, &sheet_h, &nc, &cpp);
	g_assert_cmpint(parsed, ==, 4);
	g_assert_cmpint(sheet_w, ==, 275);
	g_assert_cmpint(sheet_h, ==, 315);
	g_assert_cmpint(cpp, ==, 2);
	rows = (const gchar * const *) (skin_eqmain + 1 + nc);

	start_x = (w - text_width) / 2;
	for (i = 0; i < (gint) strlen(text); i++)
		for (y = 0; y < 6; y++)
			for (x = 0; x < 4; x++)
				if (skin_font[(guchar) text[i]][y][x] == '#')
					expected[y][start_x + i * 5 + x] = '#';

	for (y = 0; y < 6; y++)
		for (x = 0; x < w; x++)
		{
			gboolean white = xpm_pixel_is_white(rows, cpp, nc,
							    x0 + x, y0 + y);
			g_assert_cmpint(white, ==,
					expected[y][x] == '#' ? 1 : 0);
		}
}

static const gchar *const skin_db_font[128][5] = {
	['0'] = { ".##.", "#..#", "#..#", "#..#", ".##." },
	['1'] = { ".#.", "##.", ".#.", ".#.", "###" },
	['2'] = { "##.", "..#", "###", "#..", "###" },
	['+'] = { "...", ".#.", "###", ".#.", "..." },
	['-'] = { "...", "...", "###", "...", "..." },
	['A'] = { ".#.", "#.#", "###", "#.#", "#.#" },
	['E'] = { "###", "#..", "##.", "#..", "###" },
	['M'] = { "#.#", "###", "###", "#.#", "#.#" },
	['P'] = { "##.", "#.#", "##.", "#..", "#.." },
	['R'] = { "##.", "#.#", "##.", "#.#", "#.#" },
	['d'] = { "..#", "..#", "###", "#.#", "###" },
	['b'] = { "#..", "#..", "###", "#.#", "###" },
	[' '] = { "", "", "", "", "" },
};

static void expect_skin_text(gchar *expected, gint stride, gint origin_x,
			     gint origin_y, gint text_x, gint text_y,
			     const gchar *text, gint advance)
{
	gint x = text_x, i, dx, dy;

	for (i = 0; text[i]; i++)
	{
		gint w = (gint) strlen(skin_db_font[(guchar) text[i]][0]);
		gint step = advance > 0 ? advance : (w ? w + 2 : 3);

		for (dy = 0; dy < 5; dy++)
			for (dx = 0; dx < w; dx++)
				if (skin_db_font[(guchar) text[i]][dy][dx] == '#')
					expected[(text_y - origin_y + dy) * stride +
						 (x - origin_x + dx)] = '#';
		x += step;
	}
}

static void check_skin_expected(gint box_x, gint box_y, gint w, gint h,
				const gchar *expected, gint stride)
{
	gint sheet_w, sheet_h, nc, cpp, x, y, parsed;
	const gchar * const *rows;

	parsed = sscanf(skin_eqmain[0], "%d %d %d %d",
			&sheet_w, &sheet_h, &nc, &cpp);
	g_assert_cmpint(parsed, ==, 4);
	g_assert_cmpint(sheet_w, ==, 275);
	g_assert_cmpint(sheet_h, ==, 315);
	g_assert_cmpint(cpp, ==, 2);
	rows = (const gchar * const *) (skin_eqmain + 1 + nc);
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			g_assert_cmpint(xpm_pixel_is_white(rows, cpp, nc,
							    box_x + x, box_y + y),
					==, expected[y * stride + x] == '#' ? 1 : 0);
}

static void test_default_skin_markings(void)
{
	static const gchar *const bands[10] = {
		"31", "63", "125", "250", "500",
		"1K", "2K", "4K", "8K", "16K"
	};
	gchar labels[68 * 34] = { 0 };
	gchar preamp[7 * 32] = { 0 };
	gint i;

	expect_skin_text(labels, 34, 40, 33, 45, 36, "+12db", 0);
	expect_skin_text(labels, 34, 40, 33, 45, 65, "+0 db", 0);
	expect_skin_text(labels, 34, 40, 33, 45, 95, "-12db", 0);
	check_skin_expected(40, 33, 34, 68, labels, 34);

	expect_skin_text(preamp, 32, 14, 101, 18, 102, "PREAMP", 4);
	check_skin_expected(14, 101, 32, 7, preamp, 32);

	for (i = 0; i < 10; i++)
		check_skin_label(78 + i * 18, 101, 15, bands[i]);
}

static gboolean file_has_active_msgid(const gchar * path,
				      const gchar * msgid)
{
	gchar *contents = NULL;
	gchar **lines;
	gchar *needle;
	gboolean found = FALSE;
	guint i;

	if (!g_file_get_contents(path, &contents, NULL, NULL))
		return FALSE;
	needle = g_strconcat("msgid \"", msgid, "\"", NULL);
	lines = g_strsplit(contents, "\n", -1);
	for (i = 0; lines[i] && !found; i++)
		if (g_str_has_prefix(lines[i], needle))
			found = TRUE;
	g_strfreev(lines);
	g_free(needle);
	g_free(contents);
	return found;
}

static void test_translations(void)
{
	static const gchar *const msgids[] = {
		"EQ: %s: %+.1f DB",
		"EQ UNAVAILABLE: %s: %+.1f DB",
		"31.25HZ", "62.5HZ", "125HZ", "250HZ", "500HZ",
		"1KHZ", "2KHZ", "4KHZ", "8KHZ", "16KHZ"
	};
	static const gchar *const old_msgids[] = {
		"60HZ", "170HZ", "310HZ", "600HZ",
		"3KHZ", "6KHZ", "12KHZ", "14KHZ"
	};
	gchar *root = g_build_filename(EQ_TEST_SOURCE_DIR, "po", NULL);
	gchar *pot = g_build_filename(root, "xmms.pot", NULL);
	gchar *linguas_path = g_build_filename(root, "LINGUAS", NULL);
	gchar *linguas = NULL;
	gchar **languages;
	guint i, j;
	gboolean loaded;

	for (i = 0; i < G_N_ELEMENTS(msgids); i++)
		g_assert_true(file_has_active_msgid(pot, msgids[i]));
	for (i = 0; i < G_N_ELEMENTS(old_msgids); i++)
		g_assert_false(file_has_active_msgid(pot, old_msgids[i]));
	loaded = g_file_get_contents(linguas_path, &linguas, NULL, NULL);
	g_assert_true(loaded);
	languages = g_strsplit_set(linguas, " \t\r\n", -1);
	for (j = 0; languages[j]; j++)
	{
		gchar *po_path;

		if (!languages[j][0])
			continue;
		po_path = g_strconcat(root, "/", languages[j], ".po", NULL);
		for (i = 0; i < G_N_ELEMENTS(msgids); i++)
			g_assert_true(file_has_active_msgid(po_path,
							    msgids[i]));
		g_free(po_path);
	}
	g_strfreev(languages);
	g_free(linguas);
	g_free(linguas_path);
	g_free(pot);
	g_free(root);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/eq-display/nominal-frequencies",
			test_nominal_frequencies);
	g_test_add_func("/eq-display/feedback-labels",
			test_feedback_labels);
	g_test_add_func("/eq-display/frequency-formatting",
			test_frequency_formatting);
	g_test_add_func("/eq-display/graph-mapping", test_graph_mapping);
	g_test_add_func("/eq-display/default-skin-markings",
			test_default_skin_markings);
	g_test_add_func("/eq-display/translations", test_translations);

	return g_test_run();
}
