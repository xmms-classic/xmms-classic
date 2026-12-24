#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "audio-fixture-internal.h"


static const AudioFixtureEditInfo edits[AUDIO_FIXTURE_EDIT_COUNT] = {
	[AUDIO_FIXTURE_EDIT_TRAILING_DATA] = {
		AUDIO_FIXTURE_EDIT_TRAILING_DATA, "trailing-data",
		AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED,
		"equivalent decoded audio", "bytes appended after the last container unit",
		4096
	},
	[AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG] = {
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG, "broken-optional-tag",
		AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK,
		"metadata fallback to filename with unchanged audio",
		"optional metadata tag type replaced in place", 0
	},
	[AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE] = {
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, "damage-required-structure",
		AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER,
		"graceful rejection or bounded recovery",
		"required container structure corrupted in place", 0
	},
};

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (!dir)
	{
		g_remove(path);
		return;
	}
	while ((name = g_dir_read_name(dir)))
	{
		g_autofree gchar *child = g_build_filename(path, name, NULL);

		if (g_file_test(child, G_FILE_TEST_IS_DIR))
			remove_tree(child);
		else
			g_remove(child);
	}
	g_dir_close(dir);
	g_rmdir(path);
}

gchar *audio_fixture_argv_to_string(gchar **argv)
{
	GString *out = g_string_new(NULL);

	for (guint i = 0; argv && argv[i]; i++)
	{
		g_autofree gchar *quoted = g_shell_quote(argv[i]);

		if (i)
			g_string_append_c(out, ' ');
		g_string_append(out, quoted);
	}
	return g_string_free(out, FALSE);
}

gboolean audio_fixture_run_command(gchar **argv, gchar **standard_output,
			    gsize *standard_length, GError **error)
{
	g_autofree gchar *command = audio_fixture_argv_to_string(argv);
	g_autofree gchar *stderr_text = NULL;
	gchar *stdout_text = NULL;
	GError *spawn_error = NULL;
	GError *status_error = NULL;
	int status = 0;

	if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
			  &stdout_text, &stderr_text, &status, &spawn_error))
	{
		g_set_error(error, G_SPAWN_ERROR, spawn_error->code,
			    "cannot run %s: %s", command, spawn_error->message);
		g_clear_error(&spawn_error);
		g_free(stdout_text);
		return FALSE;
	}
	if (standard_output)
	{
		gsize len = strlen(stdout_text);

		*standard_output = g_strndup(stdout_text, len);
		if (standard_length)
			*standard_length = len;
	}
	if (!g_spawn_check_wait_status(status, &status_error))
	{
		g_autofree gchar *trimmed = g_strstrip(g_strdup(stderr_text ? stderr_text : ""));

		g_set_error(error, G_SPAWN_ERROR, status_error->code,
			    "%s failed: %s%s%s", command, status_error->message,
			    *trimmed ? ": " : "", trimmed);
		g_clear_error(&status_error);
		g_free(stdout_text);
		if (standard_output)
			*standard_output = NULL;
		if (standard_length)
			*standard_length = 0;
		return FALSE;
	}
	g_free(stdout_text);
	return TRUE;
}

gboolean audio_fixture_load_tool(AudioFixtureContext *ctx, GError **error)
{
	if (ctx->tool_version)
		return TRUE;
	g_autofree gchar *exe = g_find_program_in_path("ffmpeg");

	if (!exe)
	{
		g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_NOENT,
			    "ffmpeg CLI not found in PATH; install ffmpeg to generate audio fixtures");
		return FALSE;
	}
	gchar *argv[] = { exe, "-version", NULL };
	gchar *output = NULL;
	gsize length = 0;

	if (!audio_fixture_run_command(argv, &output, &length, error))
		return FALSE;
	g_autofree gchar *line = g_strndup(output, strcspn(output, "\r\n"));

	ctx->tool_version = g_strdup(line);
	g_free(output);
	g_test_message("audio-fixture: tool=\"%s\"; recipe=\"%s\"; seed=%s; mutation=none; rerun=\"%s\"",
		       ctx->tool_version, ctx->label, "none", ctx->rerun);
	return TRUE;
}

gboolean audio_fixture_load_encoders(AudioFixtureContext *ctx, GError **error)
{
	if (ctx->encoders)
		return TRUE;
	if (!audio_fixture_load_tool(ctx, error))
		return FALSE;
	g_autofree gchar *exe = g_find_program_in_path("ffmpeg");
	gchar *argv[] = { exe, "-hide_banner", "-encoders", NULL };
	gchar *output = NULL;
	gsize length = 0;

	if (!audio_fixture_run_command(argv, &output, &length, error))
		return FALSE;
	GHashTable *encoders = g_hash_table_new(g_str_hash, g_str_equal);
	g_auto(GStrv) lines = g_strsplit(output, "\n", -1);

	for (guint i = 0; lines[i]; i++)
	{
		g_auto(GStrv) tokens = g_strsplit_set(lines[i], " \t", -1);
		const gchar *flags = NULL, *name = NULL;

		for (guint j = 0; tokens[j] && (!flags || !name); j++)
		{
			if (!*tokens[j])
				continue;
			if (!flags)
				flags = tokens[j];
			else
				name = tokens[j];
		}
		if (flags && name && strlen(flags) == 6 &&
		    strchr("VFASX", flags[0]))
			g_hash_table_add(encoders, (gpointer) g_intern_string(name));
	}
	g_free(output);
	ctx->encoders = encoders;
	return TRUE;
}

gboolean audio_fixture_ensure_case(AudioFixtureContext *ctx, GError **error)
{
	if (ctx->case_dir)
		return TRUE;
	if (!ctx->root)
	{
		GError *tmp = NULL;

		ctx->root = g_dir_make_tmp("xmms-audio-fixture-XXXXXX", &tmp);
		if (!ctx->root)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
				    "cannot create fixture temp directory: %s",
				    tmp->message);
			g_clear_error(&tmp);
			return FALSE;
		}
	}
	audio_fixture_begin_case(ctx, "case");
	return TRUE;
}

AudioFixtureContext *audio_fixture_context_new(const char *label)
{
	AudioFixtureContext *ctx = g_new0(AudioFixtureContext, 1);
	const gchar *program = g_get_prgname();
	const gchar *path = g_test_get_path();

	ctx->label = g_strdup(label ? label : "audio-fixture");
	ctx->rerun = g_strdup_printf("%s -p %s",
				     program ? program : "test",
				     path ? path : "/audio-fixture");
	ctx->seed = 0x240u;
	return ctx;
}

void audio_fixture_context_free(AudioFixtureContext *ctx)
{
	if (!ctx)
		return;
	if (ctx->root)
		remove_tree(ctx->root);
	g_free(ctx->root);
	g_free(ctx->case_dir);
	g_free(ctx->label);
	g_free(ctx->rerun);
	g_free(ctx->tool_version);
	if (ctx->encoders)
		g_hash_table_unref(ctx->encoders);
	g_free(ctx);
}

const char *audio_fixture_tool_version(AudioFixtureContext *ctx)
{
	return audio_fixture_load_tool(ctx, NULL) ? ctx->tool_version : "unavailable";
}

const char *audio_fixture_rerun_command(const AudioFixtureContext *ctx)
{
	return ctx->rerun;
}

void audio_fixture_set_seed(AudioFixtureContext *ctx, guint32 seed)
{
	ctx->seed = seed;
}

void audio_fixture_begin_case(AudioFixtureContext *ctx, const char *name)
{
	if (ctx->case_dir)
	{
		remove_tree(ctx->case_dir);
		g_clear_pointer(&ctx->case_dir, g_free);
	}
	if (!ctx->root)
	{
		GError *error = NULL;

		ctx->root = g_dir_make_tmp("xmms-audio-fixture-XXXXXX", &error);
		if (!ctx->root)
			g_error("Cannot create fixture temp directory: %s",
				error->message);
	}
	ctx->case_index++;
	g_autofree gchar *clean = g_strdup_printf("%02u-%s", ctx->case_index,
						  name ? name : "case");

	ctx->case_dir = g_build_filename(ctx->root, clean, NULL);
	if (g_mkdir_with_parents(ctx->case_dir, 0700) != 0)
		g_error("Cannot create fixture case directory %s", ctx->case_dir);
}

const char *audio_fixture_case_dir(const AudioFixtureContext *ctx)
{
	return ctx->case_dir;
}

gint16 *audio_fixture_render_pcm(const AudioFixturePcm *spec, gsize *bytes)
{
	g_assert_nonnull(spec);
	g_assert_cmpuint(spec->sample_rate, >, 0);
	g_assert_cmpuint(spec->frames, >, 0);
	g_assert_cmpuint(spec->channels, >=, 1);
	g_assert_cmpuint(spec->channels, <=, 2);
	gsize count = (gsize) spec->frames * spec->channels;
	gsize size = count * sizeof(gint16);
	gint16 *samples = g_new0(gint16, count);

	for (guint c = 0; c < spec->channels; c++)
	{
		const AudioFixtureChannel *channel = &spec->channel[c];
		gint16 impulse = (gint16) CLAMP(llround(channel->amplitude * 32767.0),
						 -32768, 32767);

		for (guint frame = 0; frame < spec->frames; frame++)
		{
			gdouble value = 0.0;

			if (channel->wave == AUDIO_FIXTURE_TONE)
				value = channel->amplitude * 32767.0 *
					sin(2.0 * G_PI * channel->frequency *
					    frame / spec->sample_rate);
			else if (channel->wave == AUDIO_FIXTURE_IMPULSE &&
				 frame == channel->impulse_frame)
				value = channel->amplitude * 32767.0;
			samples[frame * spec->channels + c] =
				(gint16) CLAMP(llround(value), -32768, 32767);
		}
		if (channel->wave == AUDIO_FIXTURE_IMPULSE &&
		    channel->impulse_frame < spec->frames)
			samples[channel->impulse_frame * spec->channels + c] =
				impulse;
	}
	if (bytes)
		*bytes = size;
	return samples;
}

gboolean audio_fixture_pcm_verify(const AudioFixturePcm *spec,
				  const gint16 *samples, gsize bytes,
				  GError **error)
{
	if (bytes != (gsize) spec->frames * spec->channels * sizeof(gint16))
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "PCM byte count %zu does not match %u frames x %u channels",
			    bytes, spec->frames, spec->channels);
		return FALSE;
	}
	for (guint c = 0; c < spec->channels; c++)
	{
		const AudioFixtureChannel *channel = &spec->channel[c];
		gint peak = 0, nonzero = 0, crossings = 0;
		gint last_sign = 0;

		for (guint frame = 0; frame < spec->frames; frame++)
		{
			gint value = samples[frame * spec->channels + c];

			peak = MAX(peak, ABS(value));
			if (value)
				nonzero++;
			gint sign = value > 0 ? 1 : value < 0 ? -1 : 0;

			if (sign && last_sign && sign != last_sign)
				crossings++;
			if (sign)
				last_sign = sign;
		}
		if (channel->wave == AUDIO_FIXTURE_SILENCE)
		{
			if (peak != 0)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "channel %u silence has peak %d", c, peak);
				return FALSE;
			}
		}
		else if (channel->wave == AUDIO_FIXTURE_IMPULSE)
		{
			gint expected = (gint16) CLAMP(llround(channel->amplitude * 32767.0),
						       -32768, 32767);
			gint actual = channel->impulse_frame < spec->frames ?
				samples[channel->impulse_frame * spec->channels + c] : 0;

			if (nonzero != 1 || actual != expected)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "channel %u impulse does not match frame %u",
					    c, channel->impulse_frame);
				return FALSE;
			}
		}
		else
		{
			gdouble expected_peak = fabs(channel->amplitude) * 32767.0;
			gdouble frequency = crossings * spec->sample_rate /
				(2.0 * spec->frames);

			if (peak + 2 < expected_peak ||
			    fabs(frequency - channel->frequency) >
			    MAX(2.0, channel->frequency * 0.02))
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "channel %u tone peak %d or frequency %.1f differs from %.1f",
					    c, peak, frequency, channel->frequency);
				return FALSE;
			}
		}
	}
	return TRUE;
}

AudioFixturePcm audio_fixture_tone_clip(guint rate, guint frames, guint channels, double frequency)
{
	AudioFixturePcm spec = {
		.sample_rate = rate,
		.frames = frames,
		.channels = channels,
		.channel = {
			{ .wave = AUDIO_FIXTURE_TONE, .frequency = frequency, .amplitude = 0.5 },
			{ .wave = AUDIO_FIXTURE_SILENCE },
		},
	};

	return spec;
}

const AudioFixtureEditInfo *audio_fixture_edit_info(AudioFixtureEditKind kind)
{
	g_return_val_if_fail(kind >= 0 && kind < AUDIO_FIXTURE_EDIT_COUNT, NULL);
	return &edits[kind];
}

const char *audio_fixture_expectation_name(AudioFixtureExpectation expectation)
{
	switch (expectation)
	{
	case AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED:
		return "equivalent-decoded";
	case AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK:
		return "metadata-fallback";
	case AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER:
		return "reject-or-recover";
	}
	return "unknown";
}
