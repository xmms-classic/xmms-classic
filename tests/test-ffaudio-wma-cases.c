#include <glib/gstdio.h>
#include <string.h>
#include "Input/ffmpeg/probe.h"
#include "Input/ffaudio/policy.h"
#include "asf-fixture.h"
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "test-ffaudio-wma.h"

static void test_metadata(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-metadata");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "native");
	g_autofree gchar *base = ffaudio_wma_make(ctx, "base", "wmav2", 4800, 1,
					  NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(base);
	GByteArray *base_bytes = NULL;

	ffaudio_wma_read_bytes(base, &base_bytes);
	static const struct {
		const char *key;
		guint16 stream;
		const char *value;
		int field;
	} cases[] = {
		{ "title", 0, "Native Title", 0 },
		{ "artist", 1, "Native Artist", 1 },
		{ "author", 0, "Native Author", 1 },
		{ "album", 1, "Native Album", 2 },
		{ "WM/AlbumTitle", 0, "WM Album", 2 },
		{ "track", 1, "7", 3 },
		{ "WM/PartOfSet", 0, "2/4", 4 },
		{ "genre", 1, "Jazz", 5 },
		{ "WM/Year", 0, "2025", 6 },
		{ "comment", 1, "Live comment", 7 },
		{ "composer", 0, "Frédéric Chopin", 8 },
	};

	for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		GByteArray *bytes = ffaudio_fixture_asf_metadata(
			base_bytes->data, base_bytes->len, cases[i].key,
			cases[i].stream, cases[i].value);
		g_autofree gchar *name = g_strdup_printf("native-%zu.wma", i);
		g_autofree gchar *path = ffaudio_wma_save_bytes(ctx, name, bytes);

		g_test_message("audio-fixture: recipe=\"ASF Metadata Library %s on stream %u\"; tool=\"byte-writer\"; mutation=\"insert descriptor\"; seed=none; rerun=\"%s\"",
			       cases[i].key, cases[i].stream,
			       audio_fixture_rerun_command(ctx));
		g_byte_array_unref(bytes);
		FfInput *input = NULL;

		g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL,
					      &input), ==, 0);
		g_assert_nonnull(input);
		switch (cases[i].field)
		{
		case 0:
			g_assert_cmpstr(input->tags.title, ==, cases[i].value);
			break;
		case 1:
			g_assert_cmpstr(input->tags.artist, ==, cases[i].value);
			break;
		case 2:
			g_assert_cmpstr(input->tags.album, ==, cases[i].value);
			break;
		case 3:
			g_assert_cmpint(input->tags.track, ==, 7);
			break;
		case 4:
			g_assert_cmpint(input->tags.disc, ==, 2);
			break;
		case 5:
			g_assert_cmpstr(input->tags.genre, ==, cases[i].value);
			break;
		case 6:
			g_assert_cmpstr(input->tags.date, ==, cases[i].value);
			g_assert_cmpint(input->tags.year, ==, 2025);
			break;
		case 7:
			g_assert_cmpstr(input->tags.comment, ==, cases[i].value);
			break;
		case 8:
			g_assert_cmpstr(input->tags.composer, ==, cases[i].value);
			break;
		}
		ff_input_close(input);
	}
	g_byte_array_unref(base_bytes);
}

static void reject_encoded_video(AudioFixtureContext *ctx, InputPlugin *plugin,
				 const char *name, gboolean with_audio)
{
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);
	g_autofree gchar *video = g_strdup_printf(
		"testsrc=size=64x64:rate=10:d=0.5");
	g_autofree gchar *audio = g_strdup_printf(
		"sine=frequency=440:sample_rate=48000:duration=0.5");
	gchar *argv[32];
	guint n = 0;

	argv[n++] = "ffmpeg";
	argv[n++] = "-nostdin";
	argv[n++] = "-loglevel";
	argv[n++] = "error";
	argv[n++] = "-y";
	argv[n++] = "-f";
	argv[n++] = "lavfi";
	argv[n++] = "-i";
	argv[n++] = video;
	if (with_audio)
	{
		argv[n++] = "-f";
		argv[n++] = "lavfi";
		argv[n++] = "-i";
		argv[n++] = audio;
		argv[n++] = "-c:v";
		argv[n++] = "wmv2";
		argv[n++] = "-c:a";
		argv[n++] = "wmav2";
	}
	else
	{
		argv[n++] = "-c:v";
		argv[n++] = "wmv2";
	}
	argv[n++] = "-f";
	argv[n++] = "asf";
	argv[n++] = path;
	argv[n] = NULL;
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_no_error(error);
	ffaudio_fixture_reject(plugin, path);
}

static void test_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-reject");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "reject");
	g_autofree gchar *clean = ffaudio_wma_make(ctx, "clean", "wmav2", 2400, 1,
					   ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(clean);
	GByteArray *bytes = NULL;

	ffaudio_wma_read_bytes(clean, &bytes);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_autofree gchar *misleading = ffaudio_wma_save_bytes(ctx, "misleading.mp3",
						  bytes);
	g_assert_true(plugin->is_our_file(misleading));
	g_autofree gchar *title = NULL;
	int length = -1;

	plugin->get_song_info(misleading, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, >=, 0);
	plugin->play_file(misleading);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.pcm->len, >, 0);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);

	g_autofree gchar *random = g_build_filename(
		audio_fixture_case_dir(ctx), "random.bin", NULL);

	gboolean written = g_file_set_contents(random, "not asf audio", 13,
					      NULL);

	g_assert_true(written);
	ffaudio_fixture_reject(plugin, random);
	g_autofree gchar *truncated = ffaudio_wma_save_bytes(
		ctx, "truncated.wma", bytes);

	int removed = g_remove(truncated);

	g_assert_cmpint(removed, ==, 0);
	written = g_file_set_contents(truncated, bytes->data, 30, NULL);
	g_assert_true(written);
	ffaudio_fixture_reject(plugin, truncated);
	GByteArray *bad = g_byte_array_sized_new(bytes->len);

	g_byte_array_append(bad, bytes->data, bytes->len);
	asf_put_le64(bad->data + 16, bytes->len + 1);
	g_autofree gchar *bad_header = ffaudio_wma_save_bytes(
		ctx, "bad-header.wma", bad);
	g_byte_array_unref(bad);
	ffaudio_fixture_reject(plugin, bad_header);

	const guint8 *encryption_guids[] = {
		asf_content_encryption_guid, asf_extended_encryption_guid
	};
	for (gsize i = 0; i < G_N_ELEMENTS(encryption_guids); i++)
	{
		guint8 payload[28] = { 0 };
		GByteArray *encrypted = asf_insert_object(
			bytes->data, bytes->len, encryption_guids[i],
			payload, sizeof payload);
		g_autofree gchar *name = g_strdup_printf("encrypted-%zu.wma", i);
		g_autofree gchar *path = ffaudio_wma_save_bytes(ctx, name, encrypted);

		g_byte_array_unref(encrypted);
		ffaudio_fixture_reject(plugin, path);
	}

	gsize stream_offset = 0, stream_size = 0;

	g_assert_true(asf_find_object(bytes->data, bytes->len,
				      asf_stream_properties_guid, &stream_offset,
				      &stream_size));
	gsize wave = stream_offset + 24 + 54;

	g_assert_cmpuint(wave + 18, <=, stream_offset + stream_size);
	static const guint16 rejected_tags[] = { 0x0162, 0x0163, 0x000a };
	for (gsize i = 0; i < G_N_ELEMENTS(rejected_tags); i++)
	{
		GByteArray *variant = g_byte_array_sized_new(bytes->len);

		g_byte_array_append(variant, bytes->data, bytes->len);
		guint8 tag[2] = { rejected_tags[i] & 0xff,
				  rejected_tags[i] >> 8 };
		memcpy(variant->data + wave, tag, sizeof tag);
		g_autofree gchar *name = g_strdup_printf("variant-%zu.wma", i);
		g_autofree gchar *path = ffaudio_wma_save_bytes(ctx, name, variant);

		g_byte_array_unref(variant);
		ffaudio_fixture_reject(plugin, path);
	}
	GByteArray *multichannel = g_byte_array_sized_new(bytes->len);

	g_byte_array_append(multichannel, bytes->data, bytes->len);
	guint8 channels[2] = { 6, 0 };
	memcpy(multichannel->data + wave + 2, channels, sizeof channels);
	g_autofree gchar *multi = ffaudio_wma_save_bytes(ctx, "multichannel.wma",
					     multichannel);

	g_byte_array_unref(multichannel);
	ffaudio_fixture_reject(plugin, multi);
	reject_encoded_video(ctx, plugin, "video-only.wma", FALSE);
	reject_encoded_video(ctx, plugin, "audio-video.wma", TRUE);
	g_assert_true(plugin->is_our_file("https://example.invalid/track.wma"));
	ffaudio_fixture_reject(plugin, "file:///example.invalid/track.wma");
	g_assert_cmpint(audio.info_calls, ==, 1);
	g_byte_array_unref(bytes);
	input_harness_close();
}


void ffaudio_register_wma_case_tests(void)
{
	g_test_add_func("/ffaudio/wma/reject", test_reject);
	g_test_add_func("/ffaudio/wma/metadata", test_metadata);
}
