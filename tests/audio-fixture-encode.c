#include <glib/gstdio.h>
#include <string.h>
#include "audio-fixture-internal.h"

static const AudioFixtureFormatInfo formats[AUDIO_FIXTURE_FORMAT_COUNT] = {
	[AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE] = {
		"wav-pcm-s16le", ".wav", "pcm_s16le", "wav", NULL, TRUE, FALSE, NULL
	},
	[AUDIO_FIXTURE_FORMAT_M4A_AAC] = {
		"m4a-aac", ".m4a", "aac", "ipod", NULL, FALSE, FALSE, NULL
	},
	[AUDIO_FIXTURE_FORMAT_M4A_ALAC] = {
		"m4a-alac", ".m4a", "alac", "ipod", NULL, TRUE, FALSE, NULL
	},
	[AUDIO_FIXTURE_FORMAT_ADTS_AAC] = {
		"adts-aac", ".aac", "aac", "adts", NULL, FALSE, FALSE, NULL
	},
	[AUDIO_FIXTURE_FORMAT_APE] = {
		"ape", ".ape", NULL, "ape", NULL, TRUE, TRUE,
		"decode-only format: FFmpeg has no Monkey's Audio encoder"
	},
};

const AudioFixtureFormatInfo *audio_fixture_format_info(AudioFixtureFormat format)
{
	g_return_val_if_fail(format >= 0 && format < AUDIO_FIXTURE_FORMAT_COUNT, NULL);
	return &formats[format];
}

gboolean audio_fixture_format_supported(AudioFixtureContext *ctx,
					AudioFixtureFormat format,
					gchar **reason)
{
	const AudioFixtureFormatInfo *info = audio_fixture_format_info(format);
	GError *error = NULL;

	if (reason)
		*reason = NULL;
	if (!info)
	{
		if (reason)
			*reason = g_strdup("unsupported: unknown fixture format");
		return FALSE;
	}
	if (info->decode_only || !info->encoder)
	{
		if (reason)
			*reason = g_strdup_printf("unsupported generation for %s: %s",
						  info->name,
						  info->unsupported_reason ?
						  info->unsupported_reason :
						  "decode-only format");
		return FALSE;
	}
	if (!audio_fixture_require_encoder(ctx, info->encoder, &error))
	{
		if (reason)
			*reason = g_strdup_printf("unsupported generation for %s: %s",
						  info->name, error->message);
		g_clear_error(&error);
		return FALSE;
	}
	return TRUE;
}

gboolean audio_fixture_require_encoder(AudioFixtureContext *ctx,
				       const char *encoder, GError **error)
{
	if (!audio_fixture_load_encoders(ctx, error))
		return FALSE;
	if (g_hash_table_contains(ctx->encoders, encoder))
		return TRUE;
	g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
		    "FFmpeg encoder '%s' is unavailable; install an FFmpeg build with that encoder",
		    encoder);
	return FALSE;
}

gchar *audio_fixture_encode_custom(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec,
				   const char *name,
				   const char *required_encoder,
				   const char *options,
				   const char *extra_args,
				   GError **error)
{
	if (!audio_fixture_load_tool(ctx, error))
		return NULL;
	if (required_encoder &&
	    !audio_fixture_require_encoder(ctx, required_encoder, error))
		return NULL;
	if (!ctx->case_dir)
		audio_fixture_begin_case(ctx, "case");
	gsize pcm_bytes = 0;
	gint16 *samples = audio_fixture_render_pcm(spec, &pcm_bytes);
	g_autofree gchar *raw_name = g_strdup_printf("%s.s16le", name);
	g_autofree gchar *raw_path = g_build_filename(ctx->case_dir, raw_name, NULL);
	g_autofree gchar *path = g_build_filename(ctx->case_dir, name, NULL);

	if (!g_file_set_contents(raw_path, (const gchar *)samples, pcm_bytes, error))
	{
		g_free(samples);
		return NULL;
	}
	g_free(samples);
	g_autofree gchar *rate = g_strdup_printf("%u", spec->sample_rate);
	g_autofree gchar *channels = g_strdup_printf("%u", spec->channels);
	GPtrArray *args = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(args, g_strdup("ffmpeg"));
	g_ptr_array_add(args, g_strdup("-nostdin"));
	g_ptr_array_add(args, g_strdup("-loglevel"));
	g_ptr_array_add(args, g_strdup("error"));
	g_ptr_array_add(args, g_strdup("-y"));
	g_ptr_array_add(args, g_strdup("-f"));
	g_ptr_array_add(args, g_strdup("s16le"));
	g_ptr_array_add(args, g_strdup("-ar"));
	g_ptr_array_add(args, g_strdup(rate));
	g_ptr_array_add(args, g_strdup("-ac"));
	g_ptr_array_add(args, g_strdup(channels));
	g_ptr_array_add(args, g_strdup("-i"));
	g_ptr_array_add(args, g_strdup(raw_path));
	gint argc = 0;
	gchar **parsed = NULL;

	if (extra_args && *extra_args &&
	    (!g_shell_parse_argv(extra_args, &argc, &parsed, error) || !parsed))
	{
		g_ptr_array_unref(args);
		return NULL;
	}
	for (gint i = 0; i < argc; i++)
		g_ptr_array_add(args, parsed[i]);
	g_free(parsed);
	argc = 0;
	parsed = NULL;
	if (options && *options &&
	    (!g_shell_parse_argv(options, &argc, &parsed, error) || !parsed))
	{
		g_ptr_array_unref(args);
		return NULL;
	}
	for (gint i = 0; i < argc; i++)
		g_ptr_array_add(args, parsed[i]);
	g_free(parsed);
	g_ptr_array_add(args, g_strdup(path));
	g_ptr_array_add(args, NULL);
	gchar **argv = (gchar **) args->pdata;
	g_autofree gchar *command = audio_fixture_argv_to_string(argv);
	gboolean ok = audio_fixture_run_command(argv, NULL, NULL, error);

	g_remove(raw_path);
	g_ptr_array_unref(args);
	if (!ok)
		return NULL;
	g_autofree gchar *recipe = g_strdup_printf(
		"pcm(frames=%u rate=%u channels=%u)%s%s%s%s",
		spec->frames, spec->sample_rate, spec->channels,
		extra_args && *extra_args ? " " : "", extra_args ? extra_args : "",
		options && *options ? " " : "", options ? options : "");
	g_test_message("audio-fixture: recipe=\"%s\"; tool=\"%s\"; seed=none; mutation=none; rerun=\"%s\"",
		       recipe, ctx->tool_version, ctx->rerun);
	g_test_message("audio-fixture: command=\"%s\"", command);
	return g_strdup(path);
}

gchar *audio_fixture_encode(AudioFixtureContext *ctx,
			    const AudioFixturePcm *spec,
			    AudioFixtureFormat format, const char *name,
			    const char *extra_args, GError **error)
{
	const AudioFixtureFormatInfo *info = audio_fixture_format_info(format);
	g_autofree gchar *reason = NULL;

	if (!audio_fixture_format_supported(ctx, format, &reason))
	{
		g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED, "%s",
			    reason ? reason : "unsupported fixture generation");
		return NULL;
	}
	g_autofree gchar *options = g_strdup_printf("-c:a %s -f %s %s",
						    info->encoder, info->muxer,
						    info->extra_args ? info->extra_args : "");
	return audio_fixture_encode_custom(ctx, spec, name, info->encoder,
					   options, extra_args, error);
}

gchar *audio_fixture_encode_verified(AudioFixtureContext *ctx,
				     const AudioFixturePcm *spec,
				     AudioFixtureFormat format,
				     const char *name, const char *extra_args,
				     GError **error)
{
	const AudioFixtureFormatInfo *info = audio_fixture_format_info(format);
	gchar *path = audio_fixture_encode(ctx, spec, format, name, extra_args,
					   error);

	if (!path)
		return NULL;
	if (!audio_fixture_verify_clean(ctx, spec, path, info->lossless, error))
	{
		g_free(path);
		return NULL;
	}
	return path;
}
