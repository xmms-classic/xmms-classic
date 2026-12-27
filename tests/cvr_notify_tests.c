/* Local notification tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>

#include "General/coverviewerxp/cvr_notify.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_dirty_fixture.h"
#include "cvr_draw_work.h"
#include "cvr_notify_stub.h"
#include "cvr_notify_tests.h"
#include "xmms/main.h"

static CvrLrc *timed_lrc_new(void)
{
	return cvr_lrc_parse("[00:01.00]First\n[00:05.00]Second\n"
			     "[00:10.00]Third\n");
}

static void set_lyrics(CvrState *st, CvrLrc *lrc)
{
	cvr_lrc_free(st->lrc);
	st->lrc = lrc;
	st->active_line = -1;
	st->lyrics_scroll = 0;
	st->lyrics_visible = TRUE;
}

static gchar *fixture_track(DirtyFixture *f, const gchar *name)
{
	gchar *path = g_build_filename(f->album, name, NULL);
	gboolean written = g_file_set_contents(path, "audio", 5, NULL);

	g_assert_true(written);
	return path;
}

static void test_notify_track_and_position(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	gchar *other = fixture_track(f, "Other Song.mp3");

	st->cfg.show_title = FALSE;
	cvr_test_emit_metadata(41, other, "Other Song");
	g_assert_cmpstr(st->current_file, ==, other);
	g_assert_cmpuint(st->playback_id, ==, 41);
	g_assert_true(st->redraw_full_pending);

	set_lyrics(st, timed_lrc_new());
	cvr_draw_work_set_widget_size(300, 230);
	st->redraw_full_pending = FALSE;
	st->redraw_area_pending = FALSE;
	cvr_draw_work_reset();
	cvr_test_emit_position(41, 6000);
	g_assert_cmpint(st->active_line, ==, 1);
	g_assert_false(st->redraw_full_pending);
	g_assert_true(st->redraw_area_pending);

	cvr_test_emit_position(40, 1000);
	g_assert_cmpint(st->active_line, ==, 1);

	g_free(other);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_notify_clear_empty_playlist(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);

	g_assert_nonnull(st->current_file);
	cvr_test_playlist_clear();
	cvr_test_emit_list();
	g_assert_null(st->current_file);
	g_assert_null(st->info);
	g_assert_cmpint(st->active_line, ==, -1);
	g_assert_true(st->redraw_full_pending);

	cvr_test_playlist_set_current(f->track, "Dirty Song");
	cvr_test_emit_metadata(7, f->track, "Dirty Song");
	g_assert_cmpstr(st->current_file, ==, f->track);
	cvr_test_emit_metadata_clear();
	g_assert_null(st->current_file);
	g_assert_null(st->info);
	g_assert_cmpuint(st->playback_id, ==, 0);

	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_notify_disable_disconnects(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	gchar *saved = g_strdup(st->current_file);
	gboolean saved_shuffle = st->shuffle;
	gboolean saved_repeat = st->repeat;

	g_assert_cmpuint(cvr_test_listener_count_metadata(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_position(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_list(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_state(), ==, 1);
	cvr_notify_disconnect(st);
	g_assert_cmpuint(st->metadata_listener_id, ==, 0);
	g_assert_cmpuint(st->position_listener_id, ==, 0);
	g_assert_cmpuint(st->list_listener_id, ==, 0);
	g_assert_cmpuint(st->state_listener_id, ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_metadata(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_position(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_list(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_state(), ==, 0);

	cvr_test_emit_metadata(9, "/tmp/after-disable.mp3", "After");
	cvr_test_emit_position(9, 9000);
	cvr_test_emit_list();
	cvr_test_emit_state(!saved_shuffle, !saved_repeat, FALSE);
	g_assert_cmpstr(st->current_file, ==, saved);
	g_assert_cmpint(st->shuffle, ==, saved_shuffle);
	g_assert_cmpint(st->repeat, ==, saved_repeat);

	g_free(saved);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_notify_rapid_transitions(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	gchar *a = fixture_track(f, "one.mp3");
	gchar *b = fixture_track(f, "two.mp3");
	gchar *c = fixture_track(f, "three.mp3");

	st->cfg.show_title = FALSE;
	cvr_test_emit_metadata(10, a, "One");
	cvr_test_emit_metadata(11, b, "Two");
	cvr_test_emit_metadata(12, c, "Three");
	g_assert_cmpstr(st->current_file, ==, c);
	g_assert_cmpuint(st->playback_id, ==, 12);

	set_lyrics(st, timed_lrc_new());
	cvr_test_emit_position(11, 10000);
	g_assert_cmpint(st->active_line, ==, -1);
	cvr_test_emit_position(12, 6000);
	g_assert_cmpint(st->active_line, ==, 1);

	g_free(a);
	g_free(b);
	g_free(c);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_notify_button_changes(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);

	st->cfg.show_buttons = TRUE;
	st->cfg.show_title = FALSE;
	cfg.shuffle = FALSE;
	cfg.repeat = FALSE;
	st->shuffle = FALSE;
	st->repeat = FALSE;
	st->redraw_full_pending = FALSE;
	cvr_window_tick(st);
	g_assert_false(st->redraw_full_pending);

	cvr_test_emit_state(TRUE, FALSE, TRUE);
	g_assert_true(st->shuffle);
	g_assert_false(st->repeat);
	g_assert_true(st->redraw_full_pending);

	st->redraw_full_pending = FALSE;
	cvr_test_emit_state(TRUE, TRUE, TRUE);
	g_assert_true(st->shuffle);
	g_assert_true(st->repeat);
	g_assert_true(st->redraw_full_pending);

	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_notify_tests(void)
{
	g_test_add_func("/coverviewerxp/notify-button-changes",
			test_notify_button_changes);
	g_test_add_func("/coverviewerxp/notify-clear-empty-playlist",
			test_notify_clear_empty_playlist);
	g_test_add_func("/coverviewerxp/notify-disable-disconnects",
			test_notify_disable_disconnects);
	g_test_add_func("/coverviewerxp/notify-rapid-transitions",
			test_notify_rapid_transitions);
	g_test_add_func("/coverviewerxp/notify-track-and-position",
			test_notify_track_and_position);
}
