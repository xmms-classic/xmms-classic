#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "audio-fixture-internal.h"

gboolean audio_fixture_decode(AudioFixtureContext *ctx, const char *path,
			      AudioFixtureDecoded *decoded, GError **error)
{
	if (!audio_fixture_load_tool(ctx, error))
		return FALSE;
	g_autofree gchar *ffprobe = g_find_program_in_path("ffprobe");

	if (!ffprobe)
	{
		g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_NOENT,
			    "ffprobe CLI not found in PATH; install ffmpeg to inspect audio fixtures");
		return FALSE;
	}
	gchar *probe_argv[] = {
		ffprobe, "-v", "error", "-select_streams", "a:0",
		"-show_entries", "stream=sample_rate,channels",
		"-of", "csv=p=0:s=,", (gchar *) path, NULL
	};
	gchar *probe = NULL;
	gsize probe_len = 0;

	if (!audio_fixture_run_command(probe_argv, &probe, &probe_len, error))
		return FALSE;
	g_strstrip(probe);
	guint rate = 0, channels = 0;
	g_auto(GStrv) fields = g_strsplit(probe, ",", -1);
	if (g_strv_length(fields) < 2 ||
	    sscanf(fields[0], "%u", &rate) != 1 ||
	    sscanf(fields[1], "%u", &channels) != 1 ||
	    rate == 0 || channels < 1 || channels > 2)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "cannot parse audio probe '%s' for %s", probe, path);
		g_free(probe);
		return FALSE;
	}
	g_free(probe);
	if (!audio_fixture_ensure_case(ctx, error))
		return FALSE;
	g_autofree gchar *rate_s = g_strdup_printf("%u", rate);
	g_autofree gchar *channels_s = g_strdup_printf("%u", channels);
	g_autofree gchar *raw_name = g_strdup_printf(".decoded-%d.s16le",
						      (gint) getpid());
	g_autofree gchar *raw_path = g_build_filename(ctx->case_dir, raw_name,
						      NULL);
	gchar *decode_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i",
		(gchar *) path, "-map", "0:a:0", "-f", "s16le", "-acodec",
		"pcm_s16le", "-ar", rate_s, "-ac", channels_s, raw_path, NULL
	};

	if (!audio_fixture_run_command(decode_argv, NULL, NULL, error))
		return FALSE;
	gchar *output = NULL;
	gsize length = 0;
	if (!g_file_get_contents(raw_path, &output, &length, error))
	{
		g_remove(raw_path);
		return FALSE;
	}
	g_remove(raw_path);
	gsize sample_size = channels * sizeof(gint16);
	if (length % sample_size != 0)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "decoded PCM length %zu is not aligned", length);
		g_free(output);
		return FALSE;
	}
	decoded->pcm = g_byte_array_new_take((guint8 *) output, length);
	decoded->sample_rate = rate;
	decoded->channels = channels;
	decoded->frames = length / sample_size;
	return TRUE;
}

void audio_fixture_decoded_clear(AudioFixtureDecoded *decoded)
{
	if (!decoded)
		return;
	if (decoded->pcm)
		g_byte_array_unref(decoded->pcm);
	*decoded = (AudioFixtureDecoded){ 0 };
}

gboolean audio_fixture_verify_clean(AudioFixtureContext *ctx,
				    const AudioFixturePcm *spec,
				    const char *path, gboolean lossless,
				    GError **error)
{
	AudioFixtureDecoded decoded = { 0 };
	gsize source_bytes = 0;
	g_autofree gint16 *source = audio_fixture_render_pcm(spec, &source_bytes);

	if (!audio_fixture_pcm_verify(spec, source, source_bytes, error))
		return FALSE;
	if (!audio_fixture_decode(ctx, path, &decoded, error))
		return FALSE;
	gboolean ok = FALSE;
	if (decoded.sample_rate != spec->sample_rate ||
	    decoded.channels != spec->channels)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "clean fixture %s has rate/channels %u/%u, expected %u/%u",
			    path, decoded.sample_rate, decoded.channels,
			    spec->sample_rate, spec->channels);
		goto done;
	}
	if (lossless)
	{
		if (decoded.frames != spec->frames ||
		    decoded.pcm->len != source_bytes ||
		    memcmp(decoded.pcm->data, source, source_bytes) != 0)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean lossless fixture %s does not match source PCM (%u vs %u frames)",
				    path, decoded.frames, spec->frames);
			goto done;
		}
		ok = TRUE;
		goto done;
	}
	if (decoded.frames < spec->frames ||
	    decoded.frames > spec->frames + 4096)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "clean lossy fixture %s has %u frames, expected about %u",
			    path, decoded.frames, spec->frames);
		goto done;
	}
	const gint16 *pcm = (const gint16 *) decoded.pcm->data;
	for (guint c = 0; c < spec->channels; c++)
	{
		const AudioFixtureChannel *channel = &spec->channel[c];
		gint peak = 0;

		for (guint frame = 0; frame < decoded.frames; frame++)
			peak = MAX(peak, ABS(pcm[frame * spec->channels + c]));
		if (channel->wave == AUDIO_FIXTURE_SILENCE && peak > 1024)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean lossy fixture %s channel %u is not silent (peak %d)",
				    path, c, peak);
			goto done;
		}
		if (channel->wave == AUDIO_FIXTURE_TONE && peak < 1000)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean lossy fixture %s channel %u tone peak %d is too low",
				    path, c, peak);
			goto done;
		}
	}
	ok = TRUE;
done:
	audio_fixture_decoded_clear(&decoded);
	return ok;
}
