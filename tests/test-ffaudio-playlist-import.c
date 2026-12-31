#include <glib/gstdio.h>
#include <string.h>
#include "ffaudio-playlist-test.h"
#include "playlist_internal.h"
#include "test-tree-support.h"

static gchar *make_audio_tree(const gchar *source, guint count)
{
	GError *error = NULL;
	gchar *root = g_dir_make_tmp("xmms-ffaudio-import-XXXXXX", &error);
	gchar *contents = NULL;
	gsize length = 0;
	gboolean read_ok;
	gboolean written;

	g_assert_no_error(error);
	g_assert_nonnull(root);
	read_ok = g_file_get_contents(source, &contents, &length, NULL);
	g_assert_true(read_ok);
	for (guint i = 0; i < count; i++)
	{
		gchar *name = g_strdup_printf("track-%03u.wav", i);
		gchar *subdir = g_build_filename(root,
			i % 2 ? "right" : "left", NULL);
		gchar *path;

		g_mkdir_with_parents(subdir, 0700);
		path = g_build_filename(subdir, name, NULL);
		written = g_file_set_contents(path, contents, length, NULL);
		g_assert_true(written);
		g_free(path);
		g_free(subdir);
		g_free(name);
	}
	g_free(contents);
	return root;
}

static gboolean pump_import_without_eof(guint target, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		if ((guint) get_playlist_length() >= target)
			return TRUE;
		g_usleep(1000);
	}
	return (guint) get_playlist_length() >= target;
}

static void test_import_during_playback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-import");
	GByteArray *first_pcm, *second_pcm, *imported_pcm;
	InputPlugin *plugin;
	gchar *root;
	gchar *first_imported;
	guint total = 130;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
						"Second", &second_pcm);
	g_autofree gchar *imported = encode_track(ctx, "imported.wav", 4800,
						  550, "Imported",
						  &imported_pcm);
	root = make_audio_tree(imported, total);
	first_imported = g_build_filename(root, "left", "track-000.wav", NULL);
	setup_host(&plugin);
	add_entry(first);
	add_entry(second);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(pump_import_without_eof(3, 5000));
	g_assert_true(get_input_playing());
	g_assert_true(pump_until(1, 2, FALSE));
	g_assert_cmpstr(current_title(), ==, "Host - Second");
	g_assert_true(pump_until(2, 3, FALSE));
	g_assert_cmpstr(current_title(), ==, "Host - Imported");
	g_autofree gchar *got = playlist_get_filename(2);

	g_assert_cmpstr(got, ==, first_imported);
	g_assert_true(pump_import_without_eof(2 + total, 10000));
	g_assert_cmpint(get_playlist_length(), ==, (gint) (2 + total));
	g_clear_pointer(&got, g_free);
	got = playlist_get_filename(2);
	g_assert_cmpstr(got, ==, first_imported);
	teardown_host(plugin);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
	g_byte_array_unref(imported_pcm);
	g_free(first_imported);
	test_remove_tree(root);
	g_free(root);
}


static gboolean wait_until_input_ended(gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (get_input_playing() && input_get_time() == -1)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void test_import_eof_before_first_batch(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-import-eof");
	GByteArray *last_pcm, *imported_pcm;
	InputPlugin *plugin;
	gchar *root;
	gchar *first_imported;
	guint total = 130;
	gint64 deadline;
	gboolean resumed = FALSE;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *last = encode_track(ctx, "last.wav", 4800, 440,
					      "Last", &last_pcm);
	g_autofree gchar *imported = encode_track(ctx, "imported.wav", 4800,
						  550, "Imported",
						  &imported_pcm);
	root = make_audio_tree(imported, total);
	first_imported = g_build_filename(root, "left", "track-000.wav",
					  NULL);
	setup_host(&plugin);
	add_entry(last);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(get_input_playing());
	g_assert_true(wait_until_input_ended(2000));
	g_assert_cmpint(get_playlist_length(), ==, 1);
	playlist_eof_reached();
	g_assert_false(get_input_playing());
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		if (get_playlist_length() > 1 && get_input_playing() &&
		    get_playlist_position() == 1 &&
		    g_strcmp0(current_title(), "Host - Imported") == 0)
		{
			resumed = TRUE;
			break;
		}
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	g_assert_true(resumed);
	g_assert_cmpint(get_playlist_length(), >, 1);
	g_assert_cmpint(get_playlist_position(), ==, 1);
	g_autofree gchar *got = playlist_get_filename(get_playlist_position());

	g_assert_cmpstr(got, ==, first_imported);
	g_assert_cmpstr(current_title(), ==, "Host - Imported");
	teardown_host(plugin);
	g_byte_array_unref(last_pcm);
	g_byte_array_unref(imported_pcm);
	g_free(first_imported);
	test_remove_tree(root);
	g_free(root);
}

static void test_import_eof_no_advance(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-import-no-advance");
	GByteArray *last_pcm, *imported_pcm;
	InputPlugin *plugin;
	gchar *root;
	guint total = 130;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *last = encode_track(ctx, "last.wav", 4800, 440,
					      "Last", &last_pcm);
	g_autofree gchar *imported = encode_track(ctx, "imported.wav", 4800,
						  550, "Imported",
						  &imported_pcm);
	root = make_audio_tree(imported, total);
	setup_host(&plugin);
	cfg.no_playlist_advance = TRUE;
	add_entry(last);
	playlist_ins_dir(root, -1, TRUE);
	playlist_play();
	g_assert_true(get_input_playing());
	g_assert_true(wait_until_input_ended(2000));
	g_assert_cmpint(get_playlist_length(), ==, 1);
	playlist_eof_reached();
	g_assert_false(get_input_playing());
	g_assert_true(pump_import_without_eof(1 + total, 10000));
	g_assert_false(get_input_playing());
	g_assert_cmpint(capture.opens, ==, 1);
	teardown_host(plugin);
	g_byte_array_unref(last_pcm);
	g_byte_array_unref(imported_pcm);
	test_remove_tree(root);
	g_free(root);
}

void playlist_ffaudio_import_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/import-during-playback",
			test_import_during_playback);
	g_test_add_func("/ffaudio-playlist/import-eof-before-batch",
			test_import_eof_before_first_batch);
	g_test_add_func("/ffaudio-playlist/import-eof-no-advance",
			test_import_eof_no_advance);
}
