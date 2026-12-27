#include <string.h>
#include "ffaudio-playlist-test.h"

typedef struct
{
	guint runs;
}
IdleFlood;

static IdleFlood idle_flood;

static gboolean idle_flood_cb(gpointer data)
{
	IdleFlood *flood = data;
	gint64 until = g_get_monotonic_time() +
		G_TIME_SPAN_MILLISECOND / 5;

	while (g_get_monotonic_time() < until)
		g_thread_yield();
	flood->runs++;
	return G_SOURCE_CONTINUE;
}

static gboolean pump_eof_with_flood(guint *opens_seen,
				    gboolean *reached_second)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		if (get_input_playing() && input_get_time() == -1)
			playlist_eof_reached();
		if (capture.opens >= 2 && current_title() &&
		    strcmp(current_title(), "Host - Second") == 0)
			*reached_second = TRUE;
		if (*reached_second && !get_input_playing())
		{
			*opens_seen = capture.opens;
			return TRUE;
		}
		g_usleep(100);
	}
	return FALSE;
}

static void test_eof_advances_during_idle_flood(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-eof-flood");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	GSource *source;
	guint source_id;
	guint opens_seen = 0;
	gboolean reached_second = FALSE;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
						"Second", &second_pcm);
	setup_host(&plugin);
	add_entry(first);
	add_entry(second);
	memset(&idle_flood, 0, sizeof (idle_flood));
	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT_IDLE);
	g_source_set_callback(source, idle_flood_cb, &idle_flood, NULL);
	source_id = g_source_attach(source, NULL);
	g_source_unref(source);
	playlist_play();
	{
		gboolean done = pump_eof_with_flood(&opens_seen,
						     &reached_second);

		g_assert_true(done);
	}
	g_assert_cmpuint(idle_flood.runs, >, 0);
	g_assert_cmpuint(opens_seen, ==, 2);
	g_assert_true(reached_second);
	g_assert_cmpuint(capture.opens, ==, 2);
	g_source_remove(source_id);
	teardown_host(plugin);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
}

void playlist_ffaudio_eof_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/eof-during-idle-flood",
			test_eof_advances_during_idle_flood);
}
