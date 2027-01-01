#include <string.h>
#include "audio-fixture-internal.h"
#include "test-ffaudio-fixture.h"

static gboolean write_case_bytes(AudioFixtureContext *ctx, const char *name,
				 GByteArray *bytes, gchar **path, GError **error)
{
	if (!ctx->case_dir)
		audio_fixture_begin_case(ctx, "case");
	*path = g_build_filename(ctx->case_dir, name, NULL);
	if (!g_file_set_contents(*path, (const gchar *) bytes->data, bytes->len,
				 error))
	{
		g_clear_pointer(path, g_free);
		return FALSE;
	}
	return TRUE;
}

static gchar *generate_mpeg(guint frames, const char *name, gboolean layer1,
			    const char *tags, AudioFixtureContext *ctx,
			    GError **error)
{
	if (frames == 0 || frames % 384 != 0)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "MPEG Layer I fixture requires a multiple of 384 frames");
		return NULL;
	}
	GByteArray *bytes = g_byte_array_new();

	if (tags)
	{
		GByteArray *tag = ffaudio_fixture_id3v24_tag();

		g_byte_array_append(bytes, tag->data, tag->len);
		g_byte_array_unref(tag);
	}
	static const guint8 frame[4] = { 0xff, 0xff, 0x14, 0xc0 };

	for (guint i = 0; i < frames / 384; i++)
	{
		g_byte_array_append(bytes, frame, sizeof frame);
		guint8 zeros[28] = { 0 };

		g_byte_array_append(bytes, zeros, sizeof zeros);
	}
	gchar *path = NULL;
	gboolean ok = write_case_bytes(ctx, name, bytes, &path, error);

	g_byte_array_unref(bytes);
	if (ok)
		g_test_message("audio-fixture: recipe=\"deterministic MPEG-1 Layer I silent frames 48 kHz mono 32 kbps\"; tool=\"byte-writer\"; seed=none; mutation=none; rerun=\"%s\"",
			       audio_fixture_rerun_command(ctx));
	return ok ? path : NULL;
}

static gchar *generate_mp2(AudioFixtureContext *ctx,
			   const AudioFixturePcm *spec,
			   const FfAudioFixtureFormat *format, guint output_channels,
			   const char *name, const char *tags, GError **error)
{
	g_autofree gchar *options = g_strdup_printf("-ac %u %s",
						    output_channels,
						    format->options);
	gchar *path = audio_fixture_encode_custom(ctx, spec, name,
						  format->encoder, options, NULL,
						  error);

	if (!path || !tags)
		return path;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	if (!g_file_get_contents(path, &data, &length, error))
	{
		g_free(path);
		return NULL;
	}
	GByteArray *bytes = g_byte_array_new();
	GByteArray *tag = ffaudio_fixture_id3v24_tag();

	g_byte_array_append(bytes, tag->data, tag->len);
	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_byte_array_unref(tag);
	gboolean written = g_file_set_contents(path,
					       (const gchar *) bytes->data,
					       bytes->len, error);

	g_byte_array_unref(bytes);
	if (!written)
	{
		g_free(path);
		return NULL;
	}
	return path;
}

gchar *ffaudio_fixture_generate(const FfAudioFixtureFormat *format,
				AudioFixtureContext *ctx,
				const AudioFixturePcm *spec, guint output_channels,
				const char *name, const char *tags,
				GError **error)
{
	switch (format->generator)
	{
	case FFAUDIO_GENERATOR_MP1:
		if (spec->channels != 1 || output_channels != 1 ||
		    spec->sample_rate != 48000)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "deterministic MPEG Layer I supports 48 kHz mono");
			return NULL;
		}
		return generate_mpeg(spec->frames, name, TRUE, tags, ctx, error);
	case FFAUDIO_GENERATOR_MP2_ID3:
		return generate_mp2(ctx, spec, format, output_channels, name, tags,
				    error);
	case FFAUDIO_GENERATOR_MPC7:
		if (spec->channels != 2 || output_channels != 2 ||
		    spec->sample_rate != 48000)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "deterministic Musepack SV7 supports 48 kHz stereo");
			return NULL;
		}
		{
			GByteArray *bytes = ffaudio_fixture_build_mpc7(spec->frames);

			if (!bytes)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "cannot build Musepack SV7 fixture");
				return NULL;
			}
			if (tags)
				ffaudio_fixture_append_ape_tag(bytes);
			gchar *path = NULL;
			gboolean ok = write_case_bytes(ctx, name, bytes, &path,
						       error);

			g_byte_array_unref(bytes);
			if (ok)
				g_test_message("audio-fixture: recipe=\"deterministic Musepack SV7 silent frames 48 kHz stereo\"; tool=\"byte-writer\"; seed=none; mutation=none; rerun=\"%s\"",
					       audio_fixture_rerun_command(ctx));
			return ok ? path : NULL;
		}
	case FFAUDIO_GENERATOR_MPC8:
		if (spec->sample_rate != 48000)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "deterministic Musepack SV8 supports 48 kHz");
			return NULL;
		}
		{
			GByteArray *bytes = ffaudio_fixture_build_mpc8(spec->frames,
							       output_channels);

			if (!bytes)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "cannot build Musepack SV8 fixture");
				return NULL;
			}
			if (tags)
				ffaudio_fixture_append_ape_tag(bytes);
			gchar *path = NULL;
			gboolean ok = write_case_bytes(ctx, name, bytes, &path,
						       error);

			g_byte_array_unref(bytes);
			if (ok)
				g_test_message("audio-fixture: recipe=\"deterministic Musepack SV8 silent frames 48 kHz\"; tool=\"byte-writer\"; seed=none; mutation=none; rerun=\"%s\"",
					       audio_fixture_rerun_command(ctx));
			return ok ? path : NULL;
		}
	case FFAUDIO_GENERATOR_APE:
		if (spec->sample_rate != 48000 || spec->channels != output_channels ||
		    output_channels < 1 || output_channels > 2)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "deterministic Monkey's Audio APE supports 48 kHz mono or stereo");
			return NULL;
		}
		{
			GByteArray *bytes = ffaudio_fixture_build_ape(spec->frames,
							       output_channels, 3990, 16);

			if (!bytes)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "cannot build Monkey's Audio fixture");
				return NULL;
			}
			if (tags)
				ffaudio_fixture_append_ape_tag(bytes);
			gchar *path = NULL;
			gboolean ok = write_case_bytes(ctx, name, bytes, &path,
						       error);

			g_byte_array_unref(bytes);
			if (ok)
				g_test_message("audio-fixture: recipe=\"deterministic Monkey's Audio APE 3.99 silent frames 48 kHz\"; tool=\"byte-writer\"; seed=none; mutation=none; rerun=\"%s\"",
					       audio_fixture_rerun_command(ctx));
			return ok ? path : NULL;
		}
	default:
		break;
	}
	g_autofree gchar *options = g_strdup_printf("-ac %u %s",
						    output_channels,
						    format->options);
	const char *encoder = format->encoder ? format->encoder : format->codec;

	return audio_fixture_encode_custom(ctx, spec, name, encoder, options,
					   tags, error);
}
