#include <glib.h>
#include <string.h>

#include "main_internal.h"

Config cfg;

TButton *mainwin_shuffle;
TButton *mainwin_repeat;

static GString *events;
static gint playlist_length;
static gboolean input_paused;
static gboolean input_playing;

static void event(const gchar *name)
{
	if (events->len)
		g_string_append_c(events, ' ');
	g_string_append(events, name);
}

static void event_int(const gchar *name, gint value)
{
	gchar *text = g_strdup_printf("%s:%d", name, value);

	event(text);
	g_free(text);
}

static void event_text(const gchar *name, const gchar *value)
{
	gchar *text = g_strdup_printf("%s:%s", name, value);

	event(text);
	g_free(text);
}

static void reset_events(void)
{
	events = g_string_new(NULL);
	playlist_length = 0;
	input_paused = FALSE;
	input_playing = FALSE;
	memset(&cfg, 0, sizeof cfg);
}

static void clear_events(void)
{
	g_string_free(events, TRUE);
	events = NULL;
}

static GList *make_files(const gchar *const *names)
{
	GList *files = NULL;

	for (; *names; names++)
		files = g_list_append(files, g_strdup(*names));
	return files;
}

gint ctrlsocket_get_session_id(void) { return 0; }

gint get_playlist_length(void) { return playlist_length; }
void playlist_clear(void)
{
	event("local:clear");
	playlist_length = 0;
}
guint playlist_ins_url_string(gchar *string, glong pos)
{
	(void) pos;
	event_text("local:add", string);
	playlist_length++;
	return 1;
}
void playlist_queue_position(gint pos) { event_int("local:queue", pos); }
void playlist_set_position(gint pos) { event_int("local:set-pos", pos); }
void playlist_play(void) { event("local:play"); }
void playlist_import_cancel_deferred_play(void)
{
	event("local:cancel-deferred");
}
void playlist_prev(void) { event("local:prev"); }
void playlist_next(void) { event("local:next"); }
gboolean get_input_paused(void) { return input_paused; }
gboolean get_input_playing(void) { return input_playing; }
void input_pause(void) { event("local:pause"); }
void input_stop(void) { event("local:stop"); }
void mainwin_clear_song_info(void) { event("local:clear-info"); }
void mainwin_set_info_text(void) { event("local:info-text"); }
void mainwin_eject_pushed(void) { event("local:eject"); }
void mainwin_shuffle_pushed(gboolean toggled)
{
	event(toggled ? "local:shuffle-on" : "local:shuffle-off");
}
void mainwin_repeat_pushed(gboolean toggled)
{
	event(toggled ? "local:repeat-on" : "local:repeat-off");
}
void mainwin_advance_pushed(gboolean toggled)
{
	event(toggled ? "local:advance-on" : "local:advance-off");
}
void tbutton_set_toggled(TButton *button, gboolean toggled)
{
	event(button == mainwin_shuffle ? "local:shuffle-button" :
	      button == mainwin_repeat ? "local:repeat-button" :
	      "local:unknown-button");
	if (toggled)
		event("local:button-on");
}
void mainwin_show(gboolean show) { event(show ? "local:show" : "local:hide"); }
void mainwin_show_all_windows(void) { event("local:show-all"); }
void mainwin_show_skinned_windows(void) { event("local:show-skinned"); }
void mainwin_quit_cb(void) { event("local:quit"); }

void xmms_remote_playlist_add(gint session, GList *list)
{
	GList *node;

	event_int("remote:add-session", session);
	for (node = list; node; node = g_list_next(node))
	{
		event_text("remote:add", node->data);
		playlist_length++;
	}
}
void xmms_remote_play(gint session) { event_int("remote:play", session); }
void xmms_remote_set_playlist_pos(gint session, gint pos)
{
	event_int("remote:set-pos-session", session);
	event_int("remote:set-pos", pos);
}
gint xmms_remote_get_playlist_length(gint session)
{
	event_int("remote:length-session", session);
	return playlist_length;
}
void xmms_remote_playlist_clear(gint session)
{
	event_int("remote:clear", session);
}
void xmms_remote_playqueue_add(gint session, gint pos)
{
	event_int("remote:queue-session", session);
	event_int("remote:queue", pos);
}
void xmms_remote_playlist_prev(gint session) { event_int("remote:prev", session); }
void xmms_remote_playlist_next(gint session) { event_int("remote:next", session); }
void xmms_remote_pause(gint session) { event_int("remote:pause", session); }
void xmms_remote_stop(gint session) { event_int("remote:stop", session); }
void xmms_remote_play_pause(gint session)
{
	event_int("remote:play-pause", session);
}
void xmms_remote_toggle_shuffle(gint session)
{
	event_int("remote:toggle-shuffle", session);
}
void xmms_remote_toggle_repeat(gint session)
{
	event_int("remote:toggle-repeat", session);
}
void xmms_remote_toggle_advance(gint session)
{
	event_int("remote:toggle-advance", session);
}
gboolean xmms_remote_is_shuffle(gint session)
{
	event_int("remote:is-shuffle", session);
	return cfg.shuffle;
}
gboolean xmms_remote_is_repeat(gint session)
{
	event_int("remote:is-repeat", session);
	return cfg.repeat;
}
gboolean xmms_remote_is_advance(gint session)
{
	event_int("remote:is-advance", session);
	return !cfg.no_playlist_advance;
}
void xmms_remote_main_win_toggle(gint session, gboolean show)
{
	event_int("remote:show-session", session);
	event(show ? "remote:show" : "remote:hide");
}
void xmms_remote_show_all_windows(gint session)
{
	event_int("remote:show-all", session);
}
void xmms_remote_show_skinned_windows(gint session)
{
	event_int("remote:show-skinned", session);
}
void xmms_remote_quit(gint session) { event_int("remote:quit", session); }

static void assert_no_remote_events(void)
{
	g_assert_null(strstr(events->str, "remote:"));
}

static void test_local_open_clears_adds_and_plays(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 1;
	opt.session = -1;
	{
		const gchar *names[] = { "a.wav", "b.wav", NULL };

		opt.filenames = make_files(names);
	}

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"local:clear local:clear-info local:info-text "
		"local:add:a.wav local:add:b.wav local:play");
	assert_no_remote_events();
	clear_events();
}

static void test_local_enqueue_and_play_position_order(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 2;
	opt.session = -1;
	opt.enqueue = TRUE;
	opt.play = TRUE;
	{
		const gchar *names[] = { "c.wav", NULL };

		opt.filenames = make_files(names);
	}

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"local:add:c.wav local:set-pos:2 local:play");
	assert_no_remote_events();
	clear_events();
}

static void test_local_queue_marks_added_positions(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 2;
	opt.session = -1;
	opt.queue = TRUE;
	{
		const gchar *names[] = { "c.wav", "d.wav", NULL };

		opt.filenames = make_files(names);
	}

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"local:add:c.wav local:add:d.wav "
		"local:queue:2 local:queue:3");
	assert_no_remote_events();
	clear_events();
}

static void test_local_playback_controls_and_windows(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 1;
	opt.session = -1;
	opt.rew = TRUE;
	opt.play = TRUE;
	opt.pause = TRUE;
	opt.stop = TRUE;
	opt.fwd = TRUE;
	opt.play_pause = TRUE;
	opt.mainwin = TRUE;
	opt.show_all_windows = TRUE;
	opt.show_skinned_windows = TRUE;

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"local:prev local:play local:pause local:cancel-deferred "
		"local:stop local:clear-info local:next local:play "
		"local:show local:show-all local:show-skinned");
	assert_no_remote_events();
	clear_events();
}

static void test_local_play_when_paused_resumes(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 1;
	input_paused = TRUE;
	opt.session = -1;
	opt.play = TRUE;

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==, "local:pause");
	assert_no_remote_events();
	clear_events();
}

static void test_local_toggles_use_local_actions(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	opt.session = -1;
	opt.toggle_shuffle = TRUE;
	opt.shuffle = g_strdup("on");
	opt.toggle_repeat = TRUE;
	opt.repeat = g_strdup("on");
	opt.toggle_advance = TRUE;
	opt.advance = g_strdup("off");

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"local:shuffle-on local:shuffle-button local:button-on "
		"local:repeat-on local:repeat-button local:button-on "
		"local:advance-on");
	assert_no_remote_events();
	g_free(opt.shuffle);
	g_free(opt.repeat);
	g_free(opt.advance);
	clear_events();
}

static void test_session_targeted_invocation_stays_remote(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 2;
	opt.session = 2;
	opt.enqueue = TRUE;
	opt.play = TRUE;
	{
		const gchar *names[] = { "c.wav", NULL };

		opt.filenames = make_files(names);
	}

	handle_cmd_line_options(&opt, FALSE);

	g_assert_cmpstr(events->str, ==,
		"remote:length-session:2 remote:add-session:2 remote:add:c.wav "
		"remote:length-session:2 remote:set-pos-session:2 "
		"remote:set-pos:2 remote:play:2");
	g_assert_null(strstr(events->str, "local:"));
	clear_events();
}

static void test_remote_default_session_zero(void)
{
	struct cmdlineopt opt = {0};

	reset_events();
	playlist_length = 2;
	opt.session = -1;
	opt.stop = TRUE;

	handle_cmd_line_options(&opt, TRUE);

	g_assert_cmpstr(events->str, ==, "remote:stop:0");
	g_assert_null(strstr(events->str, "local:"));
	clear_events();
}

int main(int argc, char **argv)
{
	TButton shuffle_button = {0};
	TButton repeat_button = {0};

	mainwin_shuffle = &shuffle_button;
	mainwin_repeat = &repeat_button;
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cmdline/local-open-clears-adds-and-plays",
			test_local_open_clears_adds_and_plays);
	g_test_add_func("/cmdline/local-enqueue-and-play-position-order",
			test_local_enqueue_and_play_position_order);
	g_test_add_func("/cmdline/local-queue-marks-added-positions",
			test_local_queue_marks_added_positions);
	g_test_add_func("/cmdline/local-playback-controls-and-windows",
			test_local_playback_controls_and_windows);
	g_test_add_func("/cmdline/local-play-when-paused-resumes",
			test_local_play_when_paused_resumes);
	g_test_add_func("/cmdline/local-toggles-use-local-actions",
			test_local_toggles_use_local_actions);
	g_test_add_func("/cmdline/session-targeted-invocation-stays-remote",
			test_session_targeted_invocation_stays_remote);
	g_test_add_func("/cmdline/remote-default-session-zero",
			test_remote_default_session_zero);
	return g_test_run();
}
