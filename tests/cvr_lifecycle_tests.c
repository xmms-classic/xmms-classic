/* Headless close/Escape lifecycle seam tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_work.h"
#include "cvr_lifecycle_tests.h"
#include "cvr_notify_stub.h"
#include "cvr_stub_skin.h"

static guint disable_calls;

/* Link-time wrap of cvr_request_disable (see meson --wrap args). */
void __wrap_cvr_request_disable(void)
{
	disable_calls++;
}

void __wrap_cvr_config_save(const CvrConfig *cfg)
{
	(void) cfg;
}

void __wrap_cvr_window_apply_skin_size(CvrState *st, gint skin_w,
					      gint skin_h)
{
	(void) st;
	(void) skin_w;
	(void) skin_h;
}

static void reset_lifecycle(void)
{
	disable_calls = 0;
	cvr_test_visible_reset();
	cvr_test_key_reset();
	cvr_test_play_pause_reset();
}

static CvrState *lifecycle_state_new(gboolean fullscreen, gboolean auto_hide)
{
	CvrState *st = g_new0(CvrState, 1);

	cvr_test_notify_reset();
	st->active_line = -1;
	st->redraw_full_pending = TRUE;
	cvr_config_init_defaults(&st->cfg);
	st->cfg.fullscreen = fullscreen;
	st->cfg.auto_hide = auto_hide;
	return st;
}

static void lifecycle_state_free(CvrState *st)
{
	cvr_window_destroy(st);
	g_assert_cmpuint(cvr_test_listener_count_metadata(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_position(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_list(), ==, 0);
	g_assert_cmpuint(cvr_test_listener_count_state(), ==, 0);
	cvr_state_free(st);
	reset_lifecycle();
}

static void send_escape(CvrState *st)
{
	gboolean handled;

	(void) st;
	handled = cvr_test_send_key(GDK_KEY_Escape);
	g_assert_true(handled);
}

static void send_close_request(CvrState *st)
{
	gboolean handled = FALSE;

	g_signal_emit_by_name(st->window, "close-request", &handled);
	g_assert_true(handled);
}

static void test_close_request_disables(void)
{
	CvrState *st = lifecycle_state_new(FALSE, FALSE);

	cvr_window_create(st);
	g_assert_cmpuint(cvr_test_listener_count_metadata(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_position(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_list(), ==, 1);
	g_assert_cmpuint(cvr_test_listener_count_state(), ==, 1);
	send_close_request(st);
	g_assert_cmpuint(disable_calls, ==, 1);
	/* Closing must never merely hide the window. */
	g_assert_cmpuint(cvr_test_visible_hides(), ==, 0);
	lifecycle_state_free(st);
}

static void test_windowed_escape_disables(void)
{
	CvrState *st = lifecycle_state_new(FALSE, FALSE);

	cvr_window_create(st);
	send_escape(st);
	g_assert_cmpuint(disable_calls, ==, 1);
	/* Escape must not leave the window hidden but enabled. */
	g_assert_cmpuint(cvr_test_visible_hides(), ==, 0);
	lifecycle_state_free(st);
}

static void test_space_key_uses_local_action(void)
{
	CvrState *st = lifecycle_state_new(FALSE, FALSE);

	cvr_window_create(st);
	g_assert_true(cvr_test_send_key(GDK_KEY_space));
	g_assert_cmpuint(cvr_test_play_pause_calls(), ==, 1);
	lifecycle_state_free(st);
}

static void test_fullscreen_escape_exits_first(void)
{
	CvrState *st = lifecycle_state_new(TRUE, FALSE);

	cvr_window_create(st);
	send_escape(st);
	g_assert_cmpuint(disable_calls, ==, 0);
	g_assert_false(st->cfg.fullscreen);
	send_escape(st);
	g_assert_cmpuint(disable_calls, ==, 1);
	lifecycle_state_free(st);
}

static void test_auto_hide_reload_unchanged(void)
{
	CvrState *st = lifecycle_state_new(FALSE, TRUE);

	cvr_window_create(st);
	cvr_window_reload_cover(st);
	g_assert_cmpuint(cvr_test_visible_hides(), ==, 1);
	g_assert_true(cvr_test_visible_widget() == st->window);
	g_assert_false(cvr_test_visible_value());
	st->cfg.auto_hide = FALSE;
	cvr_window_reload_cover(st);
	g_assert_cmpuint(cvr_test_visible_shows(), ==, 1);
	lifecycle_state_free(st);
}

void cvr_add_lifecycle_tests(void)
{
	g_test_add_func("/coverviewerxp/close-request-disables",
			test_close_request_disables);
	g_test_add_func("/coverviewerxp/windowed-escape-disables",
			test_windowed_escape_disables);
	g_test_add_func("/coverviewerxp/space-key-local-action",
			test_space_key_uses_local_action);
	g_test_add_func("/coverviewerxp/fullscreen-escape-exits-first",
			test_fullscreen_escape_exits_first);
	g_test_add_func("/coverviewerxp/auto-hide-reload-unchanged",
			test_auto_hide_reload_unchanged);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	gtk_init();
	cvr_stub_skin_set(FALSE);
	cvr_add_lifecycle_tests();
	return g_test_run();
}
