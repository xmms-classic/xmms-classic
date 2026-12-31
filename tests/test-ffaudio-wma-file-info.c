#include <locale.h>
#include <string.h>
#include "asf-fixture.h"
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static gchar *make_wma_info(AudioFixtureContext *ctx, const char *name,
			    guint channels, const char *tags, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000,
						       channels, 440.0);
	g_autofree gchar *filename = g_strdup_printf("%s.wma", name);

	return audio_fixture_encode_custom(ctx, &spec, filename, "wmav2",
					   "-c:a wmav2 -f asf", tags, error);
}

static void assert_blank(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "");
}

static void assert_known_bitrate(GtkWidget *dialog)
{
	int kbps = 0;
	int matched = sscanf(input_harness_info_field(dialog, "bitrate"),
			     "%d kbps", &kbps);

	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

typedef enum
{
	INFO_MISSING_DURATION,
	INFO_HUGE_DURATION,
	INFO_MISSING_BITRATE,
	INFO_HUGE_BITRATE
} InfoMutation;

static gchar *mutate_properties(AudioFixtureContext *ctx, const char *source,
				const char *name, InfoMutation mutation)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(source, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) data, length);
	gsize file_offset = 0, file_size = 0;
	gsize stream_offset = 0, stream_size = 0;

	g_assert_true(asf_find_object(bytes->data, bytes->len,
				      asf_file_properties_guid, &file_offset,
				      &file_size));
	g_assert_true(asf_find_object(bytes->data, bytes->len,
				      asf_stream_properties_guid, &stream_offset,
				      &stream_size));
	gsize file_payload = file_offset + 24;
	gsize stream_payload = stream_offset + 24;
	gsize wave = stream_payload + 54;

	g_assert_cmpuint(file_payload + 80, <=, file_offset + file_size);
	g_assert_cmpuint(wave + 18, <=, stream_offset + stream_size);
	if (mutation == INFO_MISSING_DURATION ||
	    mutation == INFO_HUGE_DURATION)
	{
		guint64 duration = mutation == INFO_HUGE_DURATION ?
			((guint64) G_MAXINT + 1000) * 20000 : 0;

		asf_put_le64(bytes->data + file_payload + 40, duration);
		asf_put_le64(bytes->data + file_payload + 48, duration);
		if (!duration)
			asf_put_le64(bytes->data + file_payload + 56, 0);
	}
	else
	{
		guint32 bitrate = mutation == INFO_HUGE_BITRATE ?
			0xffffffffu : 0;

		asf_put_le32(bytes->data + file_payload + 76, bitrate);
		asf_put_le32(bytes->data + wave + 8, bitrate);
	}
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);

	gboolean written = g_file_set_contents(
		path, (const gchar *) bytes->data, bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	return g_steal_pointer(&path);
}

static void test_wma(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-wma");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "wma");
	g_autofree gchar *tagged = make_wma_info(ctx, "tagged", 1,
						 ffaudio_fixture_flac_tags,
						 &error);
	g_assert_no_error(error);
	g_assert_nonnull(tagged);
	g_autofree gchar *plain = make_wma_info(ctx, "plain", 2, NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(plain);
	const char *native_tags =
		"-metadata title=Rain -metadata author=Trio "
		"-metadata 'WM/AlbumTitle=Weather' -metadata track=3 "
		"-metadata 'WM/PartOfSet=2/3' -metadata genre=Jazz "
		"-metadata 'WM/Year=2025' -metadata comment=Live "
		"-metadata composer=Frédéric";
	g_autofree gchar *native = make_wma_info(ctx, "native", 1,
						 native_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(native);
	g_autofree gchar *missing_duration = mutate_properties(
		ctx, plain, "missing-duration.wma", INFO_MISSING_DURATION);
	g_autofree gchar *huge_duration = mutate_properties(
		ctx, tagged, "huge-duration.wma", INFO_HUGE_DURATION);
	g_autofree gchar *missing_bitrate = mutate_properties(
		ctx, tagged, "missing-bitrate.wma", INFO_MISSING_BITRATE);
	g_autofree gchar *huge_bitrate = mutate_properties(
		ctx, tagged, "huge-bitrate.wma", INFO_HUGE_BITRATE);
	gsize before_length = 0, after_length = 0;
	g_autofree gchar *before = NULL;

	gboolean read = g_file_get_contents(tagged, &before, &before_length,
					    &error);

	g_assert_true(read);
	g_assert_no_error(error);
	InputCapture audio;

	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(tagged);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==, tagged);
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Weather People");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "Rain");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==,
			"Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==,
			"2025-04-12");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric Chopin");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "Live");
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_known_bitrate(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_blank(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_known_bitrate(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Stereo");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(native);
	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==,
			"Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "2025");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "Live");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric");
	input_harness_close_file_info(dialog);

	const struct {
		const char *path;
		const char *duration;
		const char *bitrate;
		const char *rate;
		const char *channels;
		gboolean accepted;
		const char *fallback;
	} bounded[] = {
		{ missing_duration, "N/A", "128 kbps", "48000 Hz", "Stereo",
		  TRUE, "missing-duration.wma" },
		{ huge_duration, "N/A", "128 kbps", "48000 Hz", "Mono",
		  TRUE, "Trio - Rain" },
		{ missing_bitrate, "N/A", "N/A", "N/A", "N/A", FALSE, NULL },
		{ huge_bitrate, "N/A", "N/A", "N/A", "N/A", FALSE, NULL },
	};
	for (gsize i = 0; i < G_N_ELEMENTS(bounded); i++)
	{
		dialog = input_harness_file_info(bounded[i].path);
		g_assert_true(input_harness_info_readonly(dialog));
		g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==,
				bounded[i].duration);
		g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==,
				bounded[i].bitrate);
		g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==,
				bounded[i].rate);
		g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
				bounded[i].channels);
		input_harness_close_file_info(dialog);
		g_autofree gchar *title = NULL;
		int length = 0;

		g_assert_cmpint(plugin->is_our_file(bounded[i].path), ==,
				bounded[i].accepted);
		plugin->get_song_info(bounded[i].path, &title, &length);
		if (bounded[i].accepted)
		{
			g_assert_cmpstr(title, ==, bounded[i].fallback);
			g_assert_cmpint(length, ==, -1);
		}
		else
		{
			g_assert_null(title);
			g_assert_cmpint(length, ==, -1);
		}
		plugin->stop();
	}
	g_autofree gchar *after = NULL;

	read = g_file_get_contents(tagged, &after, &after_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(after_length, ==, before_length);
	g_assert_cmpmem(after, after_length, before, before_length);
	input_harness_close();
}

void ffaudio_register_wma_file_info_tests(void)
{
	g_test_add_func("/ffaudio-file-info/wma", test_wma);
}
