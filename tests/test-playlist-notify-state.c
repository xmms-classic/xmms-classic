/*
 * Playback state notification tests for the playlist model.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "playlist-notify-test.h"
#include "playback_notify.h"

typedef struct
{
	PlaylistNotifyState events[8];
	gint count;
	gboolean on_main;
}
StateCapture;

static GThread *state_thread;

static void on_state(const PlaylistNotifyState *state, gpointer user_data)
{
	StateCapture *capture = user_data;

	if (!state || capture->count >= 8)
		return;
	capture->events[capture->count] = *state;
	capture->count++;
	capture->on_main = g_thread_self() == state_thread;
}

static void test_notify_state_coalesces(void)
{
	StateCapture capture = {0};
	guint listener;

	reset_state();
	listener = playlist_notify_add_state_listener(on_state, &capture);
	playback_notify_state(TRUE, FALSE, TRUE);
	playback_notify_state(FALSE, TRUE, FALSE);
	g_assert_cmpint(capture.count, ==, 0);
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	pump_main();
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(capture.on_main);
	g_assert_false(capture.events[0].shuffle);
	g_assert_true(capture.events[0].repeat);
	g_assert_false(capture.events[0].advance);
	playlist_notify_remove_state_listener(listener);
	playback_notify_state(TRUE, TRUE, TRUE);
	pump_main();
	g_assert_cmpint(capture.count, ==, 1);
}

void playlist_model_notify_state_register_tests(void)
{
	state_thread = g_thread_self();
	g_test_add_func("/playlist-model/notify-state-coalesces",
			test_notify_state_coalesces);
}
