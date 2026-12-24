#include "replaygain.h"

#include <libavutil/common.h>
#include <libavutil/dict.h>
#include <libxmms/configfile.h>
#include <math.h>

/* Legacy booster ceiling from the Ogg Vorbis plugin. */
#define FF_REPLAYGAIN_MAX_SCALE 15.0

void ff_replaygain_load_config(FfReplayGainConfig *config)
{
	ConfigFile *cfg;

	memset(config, 0, sizeof *config);
	cfg = xmms_cfg_open_default_file();
	xmms_cfg_read_boolean(cfg, "vorbis", "use_replaygain",
			      &config->use_replaygain);
	xmms_cfg_read_boolean(cfg, "vorbis", "use_anticlip",
			      &config->use_anticlip);
	xmms_cfg_read_boolean(cfg, "vorbis", "use_booster",
			      &config->use_booster);
	xmms_cfg_read_int(cfg, "vorbis", "replaygain_mode",
			  &config->replaygain_mode);
	xmms_cfg_free(cfg);
}

static const char *lookup_tag(const AVFormatContext *format,
			      int stream_index, const char *key)
{
	const AVDictionaryEntry *entry = NULL;

	/* Vorbis comments often sit on the stream, but older muxers put
	 * them on the container. av_dict_get matches case-insensitively
	 * by default, which covers upper-case legacy taggers. */
	if (stream_index >= 0 && stream_index < format->nb_streams)
		entry = av_dict_get(format->streams[stream_index]->metadata,
				    key, NULL, 0);
	if (!entry)
		entry = av_dict_get(format->metadata, key, NULL, 0);
	return entry ? entry->value : NULL;
}

FfReplayGainParams ff_replaygain_setup(const FfReplayGainConfig *config,
				       const AVFormatContext *format,
				       int stream_index)
{
	FfReplayGainParams params = { FALSE, FALSE, 1.0f };
	gboolean album_mode = config->replaygain_mode != 0;
	const char *gain = NULL, *peak_text = NULL;
	float peak = 1.0f;

	if (!format || (!config->use_replaygain && !config->use_anticlip))
		return params;
	if (config->use_replaygain)
	{
		if (album_mode)
		{
			gain = lookup_tag(format, stream_index,
					  "replaygain_album_gain");
			if (!gain)
				gain = lookup_tag(format, stream_index,
						  "rg_audiophile");
		}
		if (!gain)
			gain = lookup_tag(format, stream_index,
					  "replaygain_track_gain");
		if (!gain)
			gain = lookup_tag(format, stream_index, "rg_radio");
		if (gain)
			params.scale = powf(10.0f, (float)atof(gain) / 20.0f);
	}
	if (config->use_anticlip)
	{
		if (album_mode)
			peak_text = lookup_tag(format, stream_index,
					       "replaygain_album_peak");
		if (!peak_text)
			peak_text = lookup_tag(format, stream_index,
					       "replaygain_track_peak");
		if (!peak_text)
			peak_text = lookup_tag(format, stream_index,
					       "rg_peak");
		if (peak_text)
			peak = (float)atof(peak_text);
		if (params.scale * peak > 1.0f)
			params.scale = 1.0f / peak;
	}
	/* Legacy behavior: the booster only engages when a gain tag exists. */
	if (params.scale == 1.0f &&
	    !(config->use_booster && config->use_replaygain && gain))
		return params;
	if (params.scale > FF_REPLAYGAIN_MAX_SCALE)
		params.scale = FF_REPLAYGAIN_MAX_SCALE;
	params.booster = config->use_booster && config->use_replaygain && gain;
	params.active = TRUE;
	return params;
}

static float boost(float sample)
{
	/* Legacy booster: double, then soft-clip beyond half scale. */
	sample *= 2.0f;
	if (sample > 0.5f)
		return tanhf((sample - 0.5f) / 0.5f) * 0.5f + 0.5f;
	if (sample < -0.5f)
		return tanhf((sample + 0.5f) / 0.5f) * 0.5f - 0.5f;
	return sample;
}

void ff_replaygain_apply(const FfReplayGainParams *params, gint16 *samples,
			 int count)
{
	for (int i = 0; i < count; i++)
	{
		float sample = samples[i] / 32768.0f * params->scale;

		if (params->booster)
			sample = boost(sample);
		samples[i] = av_clip_int16(lrintf(sample * 32768.0f));
	}
}

void ff_replaygain_apply_float(const FfReplayGainParams *params,
			       float *samples, int count)
{
	for (int i = 0; i < count; i++)
	{
		float sample = samples[i] * params->scale;

		if (params->booster)
			sample = boost(sample);
		samples[i] = av_clipf(sample, -1.0f, 1.0f);
	}
}
