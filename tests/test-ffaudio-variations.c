#include <locale.h>
#include <stdio.h>
#include <glib/gstdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/policy.h"

typedef struct
{
	gchar *title;
	gchar *info[7];
	int length;
	int rate;
	int channels;
	int end;
	GByteArray *pcm;
} Observation;

typedef enum
{
	TRAILING,
	UNKNOWN_CHUNK,
	MISLEADING_SUFFIX,
	DAMAGED_TAG,
	TRUNCATED
} Variation;

static const char *const info_fields[] = {
	"artist", "title", "album", "duration", "rate", "channels", "bitrate"
};

static guint32 get_le32(const guint8 *p)
{
	return (guint32) p[0] | (guint32) p[1] << 8 |
		(guint32) p[2] << 16 | (guint32) p[3] << 24;
}

static void set_le32(guint8 *p, guint32 value)
{
	p[0] = value;
	p[1] = value >> 8;
	p[2] = value >> 16;
	p[3] = value >> 24;
}

static void insert_bytes(GByteArray *bytes, gsize at,
			 const guint8 *data, gsize length)
{
	gsize old_length = bytes->len;

	g_byte_array_set_size(bytes, old_length + length);
	memmove(bytes->data + at + length, bytes->data + at, old_length - at);
	memcpy(bytes->data + at, data, length);
}

static gsize wav_chunk(const GByteArray *data, const char id[4])
{
	gsize pos = 12;

	g_assert_cmpuint(data->len, >=, 12);
	g_assert_cmpmem(data->data, 4, "RIFF", 4);
	g_assert_cmpmem(data->data + 8, 4, "WAVE", 4);
	while (pos + 8 <= data->len)
	{
		gsize size = get_le32(data->data + pos + 4);

		if (!memcmp(data->data + pos, id, 4))
			return pos;
		g_assert_cmpuint(size, <=, data->len - pos - 8);
		pos += 8 + size + (size & 1);
	}
	return 0;
}

static gchar *write_variation(AudioFixtureContext *ctx, const char *clean_path,
			      const FfAudioFixtureFormat *format, Variation variation)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(clean_path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();
	g_byte_array_append(bytes, (guint8 *) data, length);
	g_autofree gchar *name = NULL;
	const char *mutation = NULL;

	switch (variation)
	{
	case TRAILING:
		name = g_strdup_printf("trailing.%s", format->extension);
		mutation = "313 deterministic trailing bytes";
		for (guint i = 0; i < 313; i++)
		{
			guint8 value = (i * 37 + 0x29) & 0xff;
			g_byte_array_append(bytes, &value, 1);
		}
		g_assert_cmpuint(bytes->len, ==, length + 313);
		g_assert_cmpmem(bytes->data, length, data, length);
		break;
	case UNKNOWN_CHUNK:
		name = g_strdup_printf("unknown.%s", format->extension);
		mutation = "unknown optional container metadata";
		if (!g_strcmp0(format->demuxer, "wav"))
		{
			gsize at = wav_chunk(bytes, "data");
			guint8 chunk[12] = { 'J', 'U', 'N', 'K', 3, 0, 0, 0,
					     0x11, 0x22, 0x33, 0 };

			g_assert_cmpuint(at, >, 0);
			insert_bytes(bytes, at, chunk, sizeof chunk);
			set_le32(bytes->data + 4, bytes->len - 8);
			g_assert_cmpuint(wav_chunk(bytes, "JUNK"), ==, at);
			g_assert_cmpuint(wav_chunk(bytes, "data"), >, at);
			g_assert_cmpuint(get_le32(bytes->data + 4), ==, bytes->len - 8);
		}
		else
		{
			guint8 chunk[7] = { 0x7f, 0, 0, 3, 0x11, 0x22, 0x33 };

			g_assert_cmpuint(bytes->len, >, 42);
			g_assert_cmpmem(bytes->data, 4, "fLaC", 4);
			g_assert_cmpint(bytes->data[4] & 0x7f, ==, 0);
			g_assert_cmpint(bytes->data[5] << 16 | bytes->data[6] << 8 |
					bytes->data[7], ==, 34);
			insert_bytes(bytes, 42, chunk, sizeof chunk);
			g_assert_cmpint(bytes->data[42] & 0x7f, ==, 0x7f);
			g_assert_cmpint(bytes->data[43] << 16 | bytes->data[44] << 8 |
					bytes->data[45], ==, 3);
		}
		break;
	case MISLEADING_SUFFIX:
		name = g_strdup("misleading.mp3");
		mutation = "content unchanged; suffix changed to .mp3";
		break;
	case DAMAGED_TAG:
		name = g_strdup_printf("damaged-tag.%s", format->extension);
		mutation = "optional tag type replaced; audio untouched";
		if (!g_strcmp0(format->demuxer, "wav"))
		{
			gsize at = wav_chunk(bytes, "LIST");

			g_assert_cmpuint(at, >, 0);
			memcpy(bytes->data + at, "JUNK", 4);
			g_assert_cmpuint(wav_chunk(bytes, "JUNK"), ==, at);
			g_assert_cmpuint(wav_chunk(bytes, "LIST"), ==, 0);
		}
		else
		{
			gsize pos = 4;
			gboolean found = FALSE;

			while (pos + 4 <= bytes->len)
			{
				gsize size = bytes->data[pos + 1] << 16 |
					bytes->data[pos + 2] << 8 | bytes->data[pos + 3];
				gboolean last = bytes->data[pos] & 0x80;
				guint type = bytes->data[pos] & 0x7f;

				g_assert_cmpuint(size, <=, bytes->len - pos - 4);
				if (type == 4)
				{
					bytes->data[pos] = (last ? 0x80 : 0) | 0x7f;
					found = TRUE;
					break;
				}
				pos += 4 + size;
				if (last)
					break;
			}
			g_assert_true(found);
		}
		break;
	case TRUNCATED:
		name = g_strdup_printf("truncated.%s", format->extension);
		mutation = "required audio structure truncated without header repair";
		if (!g_strcmp0(format->demuxer, "wav"))
		{
			gsize at = wav_chunk(bytes, "data");

			g_assert_cmpuint(at, >, 0);
			g_assert_cmpuint(bytes->len, >, at + 8 + 4800);
			g_byte_array_set_size(bytes, at + 8 + 4800);
			g_assert_cmpuint(get_le32(bytes->data + at + 4), >,
					 bytes->len - at - 8);
		}
		else
		{
			g_assert_cmpuint(bytes->len, >, 128);
			g_byte_array_set_size(bytes, bytes->len / 2);
			g_assert_cmpuint(bytes->len, <, length);
		}
		break;
	}
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);
	gboolean written = g_file_set_contents(path, (gchar *) bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *check = NULL;
	gsize check_length = 0;
	read = g_file_get_contents(path, &check, &check_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(check_length, ==, bytes->len);
	g_assert_cmpmem(check, check_length, bytes->data, bytes->len);
	g_test_message("audio-fixture: recipe=\"ffaudio-variations/%s/%s\"; tool=\"%s\"; mutation=\"%s\"; seed=0x00000029; rerun=\"%s\"",
		       format->demuxer, format->codec, audio_fixture_tool_version(ctx),
		       mutation, audio_fixture_rerun_command(ctx));
	g_byte_array_unref(bytes);
	return g_steal_pointer(&path);
}

static void observation_clear(Observation *observation)
{
	g_free(observation->title);
	for (guint i = 0; i < G_N_ELEMENTS(observation->info); i++)
		g_free(observation->info[i]);
	if (observation->pcm)
		g_byte_array_unref(observation->pcm);
	memset(observation, 0, sizeof *observation);
}

static void observe(const char *path, gboolean seek, Observation *result)
{
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file((char *) path));
	plugin->get_song_info((char *) path, &title, &length);
	g_assert_nonnull(title);
	g_assert_cmpint(length, ==, 2000);
	GtkWidget *dialog = input_harness_file_info(path);

	g_assert_true(input_harness_info_readonly(dialog));
	for (guint i = 0; i < G_N_ELEMENTS(result->info); i++)
		result->info[i] = g_strdup(input_harness_info_field(dialog, info_fields[i]));
	input_harness_close_file_info(dialog);
	if (seek)
	{
		input_harness_set_capacity(&audio, 0);
		input_harness_set_busy(&audio, TRUE);
	}
	plugin->play_file((char *) path);
	if (seek)
	{
		input_harness_wait_for(&audio.polls, 2, "variation backpressure");
		plugin->seek(1);
		input_harness_wait_flush(&audio, 1000, "variation seek");
		input_harness_set_capacity(&audio, 65536);
		input_harness_set_busy(&audio, FALSE);
	}
	result->end = input_harness_wait_end();
	plugin->stop();
	g_assert_cmpint(result->end, ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.info_calls, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpint(audio.length, ==, 2000);
	g_assert_cmpstr(audio.title, ==, title);
	result->title = g_strdup(audio.title);
	result->length = audio.length;
	result->rate = audio.rate;
	result->channels = audio.channels;
	result->pcm = g_byte_array_ref(audio.pcm);
	input_harness_close();
}

static void compare_observation(const Observation *reference,
				const Observation *candidate,
				const char *path, Variation variation)
{
	gboolean fallback = variation == DAMAGED_TAG;
	int kbps = 0;
	int matched = sscanf(candidate->info[6], "%d kbps", &kbps);

	g_assert_cmpint(candidate->length, ==, reference->length);
	g_assert_cmpint(candidate->rate, ==, reference->rate);
	g_assert_cmpint(candidate->channels, ==, reference->channels);
	g_assert_cmpint(candidate->end, ==, reference->end);
	g_assert_cmpuint(candidate->pcm->len, ==, reference->pcm->len);
	g_assert_cmpmem(candidate->pcm->data, candidate->pcm->len,
			reference->pcm->data, reference->pcm->len);
	for (guint i = 3; i <= 5; i++)
		g_assert_cmpstr(candidate->info[i], ==, reference->info[i]);
	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
	if (variation == MISLEADING_SUFFIX || variation == DAMAGED_TAG)
		g_assert_cmpstr(candidate->info[6], ==, reference->info[6]);
	if (fallback)
	{
		g_autofree gchar *basename = g_path_get_basename(path);

		g_assert_cmpstr(candidate->title, ==, basename);
		g_assert_cmpstr(candidate->info[0], ==, "");
		g_assert_cmpstr(candidate->info[1], ==, "");
		g_assert_cmpstr(candidate->info[2], ==, "");
	}
	else
	{
		g_assert_cmpstr(candidate->title, ==, reference->title);
		for (guint i = 0; i <= 2; i++)
			g_assert_cmpstr(candidate->info[i], ==, reference->info[i]);
	}
}

static void observe_truncated(const char *path, const Observation *reference)
{
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	gboolean recognized = plugin->is_our_file((char *) path);

	plugin->get_song_info((char *) path, &title, &length);
	if (recognized)
	{
		g_assert_nonnull(title);
		g_assert_cmpint(length, >=, 0);
	}
	else
	{
		g_assert_null(title);
		g_assert_cmpint(length, ==, -1);
	}
	plugin->play_file((char *) path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, <=, 1);
	g_assert_cmpint(audio.info_calls, <=, 1);
	g_assert_cmpuint(audio.pcm->len, <=, reference->pcm->len);
	input_harness_close();
}

static void check_probe_limit(AudioFixtureContext *ctx, const char *clean,
			      gsize comment_length, gboolean accepted)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();
	g_byte_array_append(bytes, (guint8 *) data, length);
	const gsize block_length = 12 + comment_length;
	g_autofree guint8 *comment = g_malloc(16 + comment_length);

	/* Replace the encoder's Vorbis comment immediately after STREAMINFO. */
	g_assert_cmpuint(length, >=, 46);
	g_assert_cmpint(bytes->data[42] & 0x7f, ==, 4);
	guint old_size = 4 + ((bytes->data[43] << 16) |
			      (bytes->data[44] << 8) | bytes->data[45]);
	g_assert_cmpuint(42 + old_size, <=, length);
	memset(comment, 'x', 16 + comment_length);
	comment[0] = bytes->data[42];
	g_byte_array_remove_range(bytes, 42, old_size);
	comment[1] = (block_length >> 16) & 0xff;
	comment[2] = (block_length >> 8) & 0xff;
	comment[3] = block_length & 0xff;
	set_le32(comment + 4, 0);
	set_le32(comment + 8, 1);
	set_le32(comment + 12, comment_length);
	memcpy(comment + 16, "comment=", 8);
	insert_bytes(bytes, 42, comment, 16 + comment_length);
	g_assert_cmpuint(bytes->len, ==, length - old_size + 16 + comment_length);
	g_assert_cmpint(bytes->data[42] & 0x7f, ==, 4);
	g_assert_cmpint(bytes->data[43] << 16 | bytes->data[44] << 8 |
			bytes->data[45], ==, block_length);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx),
		accepted ? "probe-under.flac" : "probe-limit.flac", NULL);
	gboolean written = g_file_set_contents(path, (gchar *) bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	if (accepted)
	{
		g_assert_true(plugin->is_our_file(path));
		plugin->play_file(path);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpuint(audio.pcm->len, >, 0);
	}
	else
		ffaudio_fixture_reject(plugin, path);
	input_harness_close();
	g_byte_array_unref(bytes);
}

static void check_format(const FfAudioFixtureFormat *format)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-variations");
	GError *error = NULL;
	const guint frames = 2 * 48000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	g_autofree gchar *case_name = g_strdup_printf("%s-%s",
						 format->demuxer, format->codec);
	audio_fixture_begin_case(ctx, case_name);
	g_autofree gchar *name = g_strdup_printf("clean.%s", format->extension);
	g_autofree gchar *options = g_strdup_printf("-ac 1 %s", format->options);
	g_autofree gchar *clean = audio_fixture_encode_custom(
		ctx, &spec, name, format->codec, options,
		ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(clean);
	AudioFixtureDecoded decoded = { 0 };
	g_assert_true(audio_fixture_decode(ctx, clean, &decoded, &error));
	g_assert_no_error(error);
	g_assert_cmpint(decoded.sample_rate, ==, 48000);
	g_assert_cmpint(decoded.channels, ==, 1);
	g_assert_cmpuint(decoded.frames, ==, frames);
	audio_fixture_decoded_clear(&decoded);
	Observation reference = { 0 }, reference_seek = { 0 };

	observe(clean, FALSE, &reference);
	observe(clean, TRUE, &reference_seek);
	for (guint i = TRAILING; i <= DAMAGED_TAG; i++)
	{
		g_autofree gchar *path = write_variation(ctx, clean, format, i);
		Observation full = { 0 }, sought = { 0 };

		observe(path, FALSE, &full);
		observe(path, TRUE, &sought);
		compare_observation(&reference, &full, path, i);
		compare_observation(&reference_seek, &sought, path, i);
		observation_clear(&full);
		observation_clear(&sought);
	}
	g_autofree gchar *truncated = write_variation(
		ctx, clean, format, TRUNCATED);
	observe_truncated(truncated, &reference);
	if (!g_strcmp0(format->demuxer, "flac"))
	{
		check_probe_limit(ctx, clean,
				  FFAUDIO_FLAC_PROBE_LIMIT - 65536, TRUE);
		check_probe_limit(ctx, clean, FFAUDIO_FLAC_PROBE_LIMIT, FALSE);
	}
	observation_clear(&reference);
	observation_clear(&reference_seek);
}

static void test_format(gconstpointer data)
{
	check_format(data);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
	{
		/* MP3 tag and trailing-garbage variations need ID3v2-aware
		 * mutations; Ogg Vorbis needs page-aware ones. Both live
		 * in their format tests instead. */
		const char *demuxer = ffaudio_fixture_formats[i].demuxer;
		const char *codec = ffaudio_fixture_formats[i].codec;

		if (!g_strcmp0(demuxer, "mp3") || !g_strcmp0(demuxer, "asf") ||
		    !g_strcmp0(demuxer, "ogg") ||
		    !g_strcmp0(demuxer, "mov") ||
		    !g_strcmp0(demuxer, "aac") ||
		    !g_strcmp0(demuxer, "aiff") ||
		    !g_strcmp0(demuxer, "wv") ||
		    !g_strcmp0(demuxer, "mpc") ||
		    !g_strcmp0(demuxer, "mpc8") ||
		    !g_strcmp0(demuxer, "ac3") ||
		    !g_strcmp0(demuxer, "eac3") || !g_strcmp0(demuxer, "ape") ||
		    (!g_strcmp0(demuxer, "wav") &&
		     g_str_has_prefix(codec, "pcm_") == FALSE))
			continue;
		g_autofree gchar *path = g_strdup_printf(
			"/ffaudio-variations/%s/%s",
			ffaudio_fixture_formats[i].demuxer,
			ffaudio_fixture_formats[i].codec);
		g_test_add_data_func(path, (gpointer) &ffaudio_fixture_formats[i],
				     test_format);
	}
	return g_test_run();
}
