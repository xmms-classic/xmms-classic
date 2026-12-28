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
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_notify.h"
#include "General/coverviewerxp/cvr_paths.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_async_tests.h"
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

static void test_async_load_keeps_prior_image(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir_a = g_build_filename(f->root, "a", NULL);
	gchar *dir_b = g_build_filename(f->root, "b", NULL);
	gchar *track_a;
	gchar *track_b;
	gchar *cover;
	gchar *lyrics_a;
	gchar *lyrics_b;
	CvrState *st;
	guint64 next_gen;

	load_gate_init(&gate);
	cover = make_cover(dir_a, "red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_b, "blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	lyrics_a = write_lyrics(f, "Artist", "Song", "[00:01.00]First\n");
	lyrics_b = write_lyrics(f, "Artist", "Other", "[00:02.00]Second\n");
	track_a = write_track(dir_a, "Artist - Song.mp3");
	track_b = write_track(dir_b, "Artist - Other.mp3");
	st = async_state_new(f, dir_a, "Artist - Song.mp3", "Artist - Song");
	g_assert_nonnull(st->cover_pixbuf);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	g_assert_cmpint(gdk_pixbuf_get_width(st->cover_pixbuf), ==, 64);
	g_assert_nonnull(st->lrc);
	g_assert_cmpstr(((CvrLrcLine *) g_ptr_array_index(
		st->lrc->lines, 0))->text, ==, "First");
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	next_gen = st->load_generation + 1;
	load_gate_arm(&gate, next_gen);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_update_track(st, track_b, "Artist - Other");
	load_gate_wait(&gate);
	{
		GThread *main_thread = g_thread_self();

		g_assert_true(gate.worker_thread != main_thread);
	}
	g_assert_null(st->info);
	g_assert_cmpuint(st->covers->paths->len, ==, 0);
	g_assert_null(st->lrc);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0x0000ffffu);
	g_assert_cmpstr(st->info->title, ==, "Other");
	g_assert_cmpstr(((CvrLrcLine *) g_ptr_array_index(
		st->lrc->lines, 0))->text, ==, "Second");
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	cvr_state_free(st);
	load_gate_clear(&gate);
	g_free(lyrics_a);
	g_free(lyrics_b);
	g_free(track_a);
	g_free(track_b);
	g_free(dir_a);
	g_free(dir_b);
	dirty_fixture_free(f);
}

static void test_async_clear_empty_playlist(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir_a = g_build_filename(f->root, "a", NULL);
	gchar *dir_b = g_build_filename(f->root, "b", NULL);
	gchar *track_b;
	gchar *cover, *placeholder;
	CvrState *st;
	guint64 next_gen;

	load_gate_init(&gate);
	placeholder = make_cover(dir_a, "red.png", 0xff0000ffu, 64, 64);
	cover = make_cover(dir_b, "blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	track_b = write_track(dir_b, "Artist - Other.mp3");
	st = async_state_new(f, dir_a, "Artist - Song.mp3", "Artist - Song");
	g_assert_nonnull(st->cover_pixbuf);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	next_gen = st->load_generation + 1;
	load_gate_arm(&gate, next_gen);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_update_track(st, track_b, "Artist - Other");
	load_gate_wait(&gate);
	g_free(st->cfg.empty_picture);
	st->cfg.empty_picture = g_strdup(placeholder);
	cvr_window_update_track(st, NULL, NULL);
	g_assert_null(st->current_file);
	g_assert_null(st->info);
	g_assert_cmpuint(st->covers->paths->len, ==, 0);
	g_assert_null(st->lrc);
	g_assert_null(st->cover_pixbuf);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_null(st->current_file);
	g_assert_null(st->info);
	g_assert_cmpuint(st->covers->paths->len, ==, 0);
	g_assert_null(st->lrc);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	g_assert_cmpuint(st->loaded_generation, !=, next_gen);
	cvr_state_free(st);
	load_gate_clear(&gate);
	g_free(placeholder);
	g_free(track_b);
	g_free(dir_a);
	g_free(dir_b);
	dirty_fixture_free(f);
}

static void test_async_unload_while_loading(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir_a = g_build_filename(f->root, "a", NULL);
	gchar *dir_b = g_build_filename(f->root, "b", NULL);
	gchar *track_b;
	gchar *cover;
	CvrState *st;

	load_gate_init(&gate);
	gate.delay_ms = 100;
	cover = make_cover(dir_a, "red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_b, "blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	track_b = write_track(dir_b, "Artist - Other.mp3");
	st = async_state_new(f, dir_a, "Artist - Song.mp3", "Artist - Song");
	load_gate_arm(&gate, st->load_generation + 1);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_update_track(st, track_b, "Artist - Other");
	load_gate_wait(&gate);
	{
		GThread *main_thread = g_thread_self();

		g_assert_true(gate.worker_thread != main_thread);
	}
	cvr_state_free(st);
	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);
	load_gate_clear(&gate);
	g_free(track_b);
	g_free(dir_a);
	g_free(dir_b);
	dirty_fixture_free(f);
}


static void test_async_cold_folder(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *warm = g_build_filename(f->root, "warm", NULL);
	gchar *tracks = g_build_filename(f->root, "tracks", NULL);
	gchar *cold = g_build_filename(f->root, "cold", NULL);
	gchar *track_b, *track_c, *cover;
	CvrState *st;

	load_gate_init(&gate);
	cover = make_cover(warm, "red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	st = async_state_new(f, warm, "Artist - Alpha.mp3", "Artist - Alpha");
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	track_b = write_track(tracks, "Artist - Beta.mp3");
	track_c = write_track(tracks, "Artist - Gamma.mp3");
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(cold);
	load_gate_arm(&gate, st->load_generation + 1);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_update_track(st, track_b, "Artist - Beta");
	load_gate_wait(&gate);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_cmpstr(st->info->title, ==, "Beta");
	g_assert_cmpuint(st->covers->paths->len, ==, 0);
	g_assert_null(st->cover_pixbuf);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	g_mkdir_with_parents(cold, 0700);
	cvr_window_update_track(st, track_c, "Artist - Gamma");
	cvr_load_wait(st);
	g_assert_cmpstr(st->info->title, ==, "Gamma");
	g_assert_cmpuint(st->covers->paths->len, ==, 0);
	g_assert_null(st->cover_pixbuf);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	cvr_state_free(st);
	load_gate_clear(&gate);
	g_free(track_b);
	g_free(track_c);
	g_free(warm);
	g_free(tracks);
	g_free(cold);
	dirty_fixture_free(f);
}

static void test_async_refresh_while_track_loads(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir_a = g_build_filename(f->root, "a", NULL);
	gchar *dir_b = g_build_filename(f->root, "b", NULL);
	gchar *dir_c = g_build_filename(f->root, "c", NULL);
	gchar *track_b, *cover, *lyrics;
	CvrState *st;
	guint64 next_gen;

	load_gate_init(&gate);
	cover = make_cover(dir_a, "red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_b, "blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_c, "Artist - Beta green.png", 0x00ff00ffu,
			   64, 64);
	g_free(cover);
	track_b = write_track(dir_b, "Artist - Beta.mp3");
	lyrics = write_lyrics(f, "Artist", "Beta", "[00:01.00]Beta line\n");
	st = async_state_new(f, dir_a, "Artist - Alpha.mp3", "Artist - Alpha");
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	next_gen = st->load_generation + 1;
	load_gate_arm(&gate, next_gen);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_update_track(st, track_b, "Artist - Beta");
	load_gate_wait(&gate);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_c);
	cvr_window_refresh_covers(st);
	cvr_window_reload_cover(st);
	cvr_window_apply_config(st);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_nonnull(st->info);
	g_assert_cmpstr(st->info->title, ==, "Beta");
	g_assert_cmpuint(st->covers->paths->len, ==, 2);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0x0000ffffu);
	g_assert_nonnull(st->lrc);
	g_assert_cmpstr(((CvrLrcLine *) g_ptr_array_index(
		st->lrc->lines, 0))->text, ==, "Beta line");
	cvr_state_free(st);
	load_gate_clear(&gate);
	st = async_state_new(f, dir_a, "Artist - Alpha.mp3", "Artist - Alpha");
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	cvr_window_update_track(st, track_b, "Artist - Beta");
	load_wait_worker_idle(st);
	g_assert_null(st->info);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_c);
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	g_assert_nonnull(st->info);
	g_assert_cmpstr(st->info->title, ==, "Beta");
	g_assert_cmpuint(st->covers->paths->len, ==, 2);
	cvr_state_free(st);
	g_free(lyrics);
	g_free(track_b);
	g_free(dir_a);
	g_free(dir_b);
	g_free(dir_c);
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
	g_test_add_func("/coverviewerxp/async-load-keeps-prior-image",
			test_async_load_keeps_prior_image);
	g_test_add_func("/coverviewerxp/async-clear-empty-playlist",
			test_async_clear_empty_playlist);
	g_test_add_func("/coverviewerxp/async-unload-while-loading",
			test_async_unload_while_loading);
	g_test_add_func("/coverviewerxp/async-cold-folder",
			test_async_cold_folder);
	g_test_add_func("/coverviewerxp/async-refresh-preserves-track",
			test_async_refresh_while_track_loads);
}
