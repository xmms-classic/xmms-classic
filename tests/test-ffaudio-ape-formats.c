#include <glib/gstdio.h>
#include <string.h>
#include "Input/ffmpeg/decoder.h"
#include "test-ffaudio-policy.h"

static gsize decode_ape_file(const char *path, guint channels)
{
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_nonnull(input);
	g_assert_cmpint(input->sample_rate, ==, 48000);
	g_assert_cmpint(input->channels, ==, channels);
	g_assert_cmpint(input->duration_ms, ==, 1000);
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	gsize frames = 0;
	gboolean done = FALSE;

	for (guint reads = 0; reads < 200 && !done; reads++)
	{
		FfPcm pcm;
		int ret = ff_decoder_read(decoder, &pcm);

		if (ret == AVERROR_EOF)
		{
			done = TRUE;
			break;
		}
		g_assert_cmpint(ret, ==, 0);
		g_assert_cmpint(pcm.channels, ==, channels);
		g_assert_cmpint(pcm.sample_rate, ==, 48000);
		g_assert_cmpint(pcm.frames, >, 0);
		frames += pcm.frames;
	}
	g_assert_true(done);
	ff_decoder_close(decoder);
	ff_input_close(input);
	return frames;
}

static gchar *write_ape_fixture(AudioFixtureContext *ctx, GByteArray *bytes,
				const char *name)
{
	gchar *path = g_build_filename(audio_fixture_case_dir(ctx), name, NULL);

	gboolean written = g_file_set_contents(path, (const gchar *) bytes->data,
					      bytes->len, NULL);

	g_assert_true(written);
	return path;
}

static void test_ape_versions(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-versions");
	static const guint versions[] = {
		3800, 3810, 3820, 3860, 3900, 3930, 3950, 3980, 3990
	};

	audio_fixture_begin_case(ctx, "versions");
	for (gsize i = 0; i < G_N_ELEMENTS(versions); i++)
	{
		GByteArray *bytes = ffaudio_fixture_build_ape(48000, 1,
							 versions[i], 16);

		g_assert_nonnull(bytes);
		ffaudio_fixture_append_ape_tag(bytes);
		g_autofree gchar *name = g_strdup_printf("v%u.ape",
							 versions[i]);
		g_autofree gchar *path = write_ape_fixture(ctx, bytes, name);

		g_assert_cmpuint(decode_ape_file(path, 1), ==, 48000);
		g_byte_array_unref(bytes);
	}
}

static void test_ape_bit_depths(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-bit-depths");
	static const guint depths[] = { 8, 16, 24 };

	audio_fixture_begin_case(ctx, "bit-depths");
	for (gsize i = 0; i < G_N_ELEMENTS(depths); i++)
	{
		GByteArray *bytes = ffaudio_fixture_build_ape(48000, 1,
							 3990, depths[i]);

		g_assert_nonnull(bytes);
		g_autofree gchar *name = g_strdup_printf("bits%u.ape",
							 depths[i]);
		g_autofree gchar *path = write_ape_fixture(ctx, bytes, name);

		g_assert_cmpuint(decode_ape_file(path, 1), ==, 48000);
		g_byte_array_unref(bytes);
	}
	GByteArray *bytes = ffaudio_fixture_build_ape(48000, 1, 3990, 16);

	g_assert_nonnull(bytes);
	g_assert_cmpuint(bytes->len, >, 80);
	bytes->data[68] = 32;
	bytes->data[69] = 0;
	g_autofree gchar *path = write_ape_fixture(ctx, bytes, "bits32.ape");
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), <, 0);
	g_assert_null(input);
	g_byte_array_unref(bytes);
}

static void test_ape_malformed(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-malformed");
	GByteArray *clean = ffaudio_fixture_build_ape(48000, 1, 3990, 16);

	g_assert_nonnull(clean);
	audio_fixture_begin_case(ctx, "malformed");
	struct
	{
		const char *name;
		gsize offset;
		guint32 value;
	} cases[] = {
		{ "version-low", 4, 3799 },
		{ "version-high", 4, 3991 },
		{ "descriptor", 8, 40 },
		{ "compression", 52, 2500 },
		{ "totalframes", 64, 0 },
		{ "channels", 70, 6 },
	};
	for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		GByteArray *bytes = g_byte_array_new();

		g_byte_array_append(bytes, clean->data, clean->len);
		guint8 *p = bytes->data + cases[i].offset;

		if (cases[i].offset == 4 || cases[i].offset == 70)
		{
			p[0] = cases[i].value & 0xff;
			p[1] = (cases[i].value >> 8) & 0xff;
		}
		else
		{
			p[0] = cases[i].value & 0xff;
			p[1] = (cases[i].value >> 8) & 0xff;
			p[2] = (cases[i].value >> 16) & 0xff;
			p[3] = cases[i].value >> 24;
		}
		g_autofree gchar *name = g_strdup_printf("%s.ape", cases[i].name);
		g_autofree gchar *path = write_ape_fixture(ctx, bytes, name);
		FfInput *input = NULL;

		g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input),
				<, 0);
		g_assert_null(input);
		g_byte_array_unref(bytes);
	}
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) "MAX ", 4);
	g_byte_array_append(bytes, clean->data + 4, clean->len - 4);
	g_autofree gchar *wrong_magic = write_ape_fixture(ctx, bytes,
							  "magic.ape");
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(wrong_magic, &ffaudio_policy, NULL,
				      &input), <, 0);
	g_assert_null(input);
	g_byte_array_unref(bytes);
	bytes = g_byte_array_new();
	g_assert_cmpuint(clean->len, >, 64);
	g_byte_array_append(bytes, clean->data, 64);
	g_autofree gchar *truncated = write_ape_fixture(ctx, bytes,
							"truncated.ape");

	g_assert_cmpint(ff_input_open(truncated, &ffaudio_policy, NULL,
				      &input), <, 0);
	g_assert_null(input);
	g_byte_array_unref(bytes);
	g_byte_array_unref(clean);
	g_autofree gchar *unrelated = g_build_filename(
		audio_fixture_case_dir(ctx), "plain.txt", NULL);

	gboolean written = g_file_set_contents(unrelated, "not monkey audio\n",
					     17, NULL);

	g_assert_true(written);
	g_assert_cmpint(ff_input_open(unrelated, &ffaudio_policy, NULL, &input),
			<, 0);
	g_assert_null(input);
}

void ffaudio_register_ape_format_tests(void)
{
	g_test_add_func("/ffaudio/policy/ape-format/versions", test_ape_versions);
	g_test_add_func("/ffaudio/policy/ape-format/bit-depths", test_ape_bit_depths);
	g_test_add_func("/ffaudio/policy/ape-format/malformed", test_ape_malformed);
}
