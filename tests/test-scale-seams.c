/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#include <glib.h>
#include <unistd.h>

#include "test-scale-seams-support.h"
#include "test-sync-gate-support.h"
#include "test-spawn-common.h"

static void default_boxes(gint scale, gboolean eq_linked,
			  gboolean cover, Box out[4])
{
	expected_enlarged_default(scale, eq_linked, FALSE, out);
	if (!cover)
		out[CVR_BOX] = (Box) { 0, 0, 0, 0, FALSE };
}

static void run_roundtrip(const Layout *l, gint new_scale)
{
	Fixture f;
	Box old_boxes[4], new_boxes[4];

	start_fixture(&f, layout_config(l), l->cover_enabled);
	expected_layout(l, l->scale, old_boxes);
	default_boxes(new_scale, l->eq_linked, l->cover_enabled, new_boxes);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	toggle_scale(&f, old_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

static void test_main_top_cover_right_1x_2x(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, FALSE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };

	run_roundtrip(&l, 2);
}

static void test_eq_top_cover_left_2x_3x(void)
{
	Layout l = { 2, 60, 40, FALSE, FALSE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };

	run_roundtrip(&l, 3);
}

static void test_main_top_cover_left_1x_2x(void)
{
	Layout l = { 1, 70, 45, TRUE, FALSE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };

	run_roundtrip(&l, 2);
}

static void test_eq_top_cover_right_2x_3x(void)
{
	Layout l = { 2, 80, 40, FALSE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };

	run_roundtrip(&l, 3);
}

static void test_detached_cover_5px_gap_stays_independent(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 5, 275 };

	run_roundtrip(&l, 2);
}

static void test_hidden_core_windows_rejoin_current_scale(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };
	Fixture f;
	Box old_boxes[4], def_boxes[4], hidden1[4], hidden2[4];

	start_fixture(&f, layout_config(&l), TRUE);
	expected_layout(&l, 1, old_boxes);
	default_boxes(2, TRUE, TRUE, def_boxes);
	wait_boxes(&f, old_boxes);
	click_main_button(&f, &old_boxes[MAIN_BOX], 230, 64);
	click_main_button(&f, &old_boxes[MAIN_BOX], 253, 64);
	memcpy(hidden1, old_boxes, sizeof (hidden1));
	hidden1[EQ_BOX].viewable = FALSE;
	hidden1[PL_BOX].viewable = FALSE;
	wait_boxes(&f, hidden1);
	memcpy(hidden2, def_boxes, sizeof (hidden2));
	hidden2[EQ_BOX].viewable = FALSE;
	hidden2[PL_BOX].viewable = FALSE;
	toggle_scale(&f, hidden2);
	click_main_button(&f, &def_boxes[MAIN_BOX], 230, 64);
	click_main_button(&f, &def_boxes[MAIN_BOX], 253, 64);
	wait_boxes(&f, def_boxes);
	toggle_scale(&f, old_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

static void test_hidden_cover_without_track_rejoins_current_scale(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE,
		     FALSE, 275, 232, 0 };
	Fixture f;
	Box old_boxes[4], def_boxes[4], hidden[4];
	gchar *wav = NULL;

	start_fixture(&f, layout_config(&l), FALSE);
	expected_layout(&l, 1, old_boxes);
	default_boxes(2, TRUE, TRUE, def_boxes);
	memcpy(hidden, old_boxes, sizeof (hidden));
	hidden[CVR_BOX] = (Box) { 0, 0, 0, 0, FALSE };
	wait_boxes(&f, hidden);
	memcpy(hidden, def_boxes, sizeof (hidden));
	hidden[CVR_BOX] = (Box) { 0, 0, 0, 0, FALSE };
	toggle_scale(&f, hidden);
	write_track_with_cover(&f, &wav);
	run_control_helper(&f, wav);
	wait_boxes(&f, def_boxes);
	toggle_scale(&f, old_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_free(wav);
	stop_fixture(&f);
}

static void test_shaded_window_survives_scale_and_restores(void)
{
	Fixture f;
	Box at1[4] = {
		{ 40, 40, 275, 14, TRUE },
		{ 40, 54, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 40, 170, 300, 232, TRUE },
	};
	Box at2[4], unshaded2[4], back1[4];

	start_fixture(&f, shaded_config(), FALSE);
	wait_boxes(&f, at1);
	default_boxes(2, TRUE, FALSE, at2);
	at2[MAIN_BOX].height = 28;
	memcpy(unshaded2, at2, sizeof (unshaded2));
	unshaded2[MAIN_BOX].height = 232;
	memcpy(back1, at1, sizeof (back1));
	back1[MAIN_BOX].height = 116;
	toggle_scale(&f, at2);
	click_main_button(&f, &at2[MAIN_BOX], 258, 7);
	wait_boxes(&f, unshaded2);
	toggle_scale(&f, back1);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

static void test_unlinked_equalizer_keeps_displayed_contacts(void)
{
	Fixture f;
	Box old_boxes[4] = {
		{ 40, 40, 275, 116, TRUE },
		{ 40, 156, 275, 116, TRUE },
		{ 0, 0, 0, 0, FALSE },
		{ 40, 272, 300, 232, TRUE },
	};
	Box new_boxes[4];

	default_boxes(2, FALSE, FALSE, new_boxes);
	start_fixture(&f, unlinked_config(), FALSE);
	wait_boxes(&f, old_boxes);
	toggle_scale(&f, new_boxes);
	toggle_scale(&f, old_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

static void test_matched_cover_size_roundtrips(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 300, 232, 0 };

	run_roundtrip(&l, 2);
}

static void test_hundred_toggles_without_drift(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };
	Fixture f;
	Box old_boxes[4], new_boxes[4];
	gint i;

	start_fixture(&f, layout_config(&l), TRUE);
	expected_layout(&l, 1, old_boxes);
	default_boxes(2, TRUE, TRUE, new_boxes);
	wait_boxes(&f, old_boxes);
	for (i = 0; i < 100; i++)
		toggle_scale(&f, (i % 2 == 0) ? new_boxes : old_boxes);
	assert_boxes(&f, old_boxes);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

static void test_stale_sync_snapshot_does_not_drop_toggle(void)
{
	Layout l = { 1, 40, 40, TRUE, TRUE, TRUE, TRUE, TRUE, FALSE,
		     FALSE, 275, 232, 0 };
	Fixture f;
	Box old_boxes[4], new_boxes[4];
	gchar *fifo1, *fifo2, *stale;
	gint writer1, writer2;

	start_fixture(&f, layout_config(&l), TRUE);
	expected_layout(&l, 1, old_boxes);
	default_boxes(2, TRUE, TRUE, new_boxes);
	wait_boxes(&f, old_boxes);
	install_sync_gate(&f, "gate1", &fifo1);
	writer1 = open_sync_gate_writer(fifo1);
	g_assert_cmpint(writer1, >=, 0);
	install_sync_gate(&f, "gate2", &fifo2);
	stale = sync_gate_payload(TRUE);
	write_sync_gate(writer1, stale);
	close(writer1);
	g_free(stale);
	writer2 = open_sync_gate_writer(fifo2);
	g_assert_cmpint(writer2, >=, 0);
	toggle_scale(&f, new_boxes);
	close(writer2);
	g_free(fifo1);
	g_free(fifo2);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	stop_fixture(&f);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_unsetenv("XMMS_USER_DIR");
	g_test_add_func("/scale-seams/main-top-cover-right-1x-2x",
			test_main_top_cover_right_1x_2x);
	g_test_add_func("/scale-seams/eq-top-cover-left-2x-3x",
			test_eq_top_cover_left_2x_3x);
	g_test_add_func("/scale-seams/main-top-cover-left-1x-2x",
			test_main_top_cover_left_1x_2x);
	g_test_add_func("/scale-seams/eq-top-cover-right-2x-3x",
			test_eq_top_cover_right_2x_3x);
	g_test_add_func("/scale-seams/detached-cover-5px-gap-independent",
			test_detached_cover_5px_gap_stays_independent);
	g_test_add_func("/scale-seams/hidden-core-rejoin-current-scale",
			test_hidden_core_windows_rejoin_current_scale);
	g_test_add_func("/scale-seams/hidden-cover-without-track-rejoins",
			test_hidden_cover_without_track_rejoins_current_scale);
	g_test_add_func("/scale-seams/shaded-window-survives-scale",
			test_shaded_window_survives_scale_and_restores);
	g_test_add_func("/scale-seams/unlinked-equalizer-displayed-contacts",
			test_unlinked_equalizer_keeps_displayed_contacts);
	g_test_add_func("/scale-seams/matched-cover-size-roundtrips",
			test_matched_cover_size_roundtrips);
	g_test_add_func("/scale-seams/hundred-toggles-without-drift",
			test_hundred_toggles_without_drift);
	g_test_add_func("/scale-seams/stale-sync-snapshot-keeps-toggle",
			test_stale_sync_snapshot_does_not_drop_toggle);
	return g_test_run();
}
