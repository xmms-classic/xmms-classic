#include "replaygain.h"
#include "../replaygain-tags.h"

#include <libavutil/common.h>
#include <libavutil/dict.h>
#include <libxmms/configfile.h>
#include <math.h>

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

	if (stream_index >= 0 && stream_index < format->nb_streams)
		entry = av_dict_get(format->streams[stream_index]->metadata,
				    key, NULL, 0);
	if (!entry)
		entry = av_dict_get(format->metadata, key, NULL, 0);
	return entry ? entry->value : NULL;
}

static gboolean lookup_gain(const AVFormatContext *format, int stream_index,
			    gboolean album_mode, gdouble *gain_db)
{
	const char *keys[4];
	int count = 0;

	if (album_mode)
	{
		keys[count++] = "replaygain_album_gain";
		keys[count++] = "rg_audiophile";
	}
	keys[count++] = "replaygain_track_gain";
	keys[count++] = "rg_radio";
	for (int i = 0; i < count; i++)
	{
		const char *value = lookup_tag(format, stream_index, keys[i]);

		if (value && replaygain_parse_gain(value, gain_db))
			return TRUE;
	}
	return FALSE;
}

static gboolean lookup_peak(const AVFormatContext *format, int stream_index,
			    gboolean album_mode, gdouble *peak)
{
	const char *keys[3];
	int count = 0;

	if (album_mode)
		keys[count++] = "replaygain_album_peak";
	keys[count++] = "replaygain_track_peak";
	keys[count++] = "rg_peak";
	for (int i = 0; i < count; i++)
	{
		const char *value = lookup_tag(format, stream_index, keys[i]);

		if (value && replaygain_parse_peak(value, peak))
			return TRUE;
	}
	return FALSE;
}

FfReplayGainParams ff_replaygain_setup(const FfReplayGainConfig *config,
				       const AVFormatContext *format,
				       int stream_index)
{
	FfReplayGainParams params = { FALSE, FALSE, 1.0f };
	gboolean album_mode = config->replaygain_mode != 0;
	gboolean have_gain = FALSE;
	gdouble gain_db = 0.0;
	gdouble peak = 1.0;

	if (!format || (!config->use_replaygain && !config->use_anticlip))
		return params;
	if (config->use_replaygain && lookup_gain(format, stream_index,
						  album_mode, &gain_db))
	{
		have_gain = TRUE;
		params.scale = (float)pow(10.0, gain_db / 20.0);
	}
	if (config->use_anticlip)
	{
		if (lookup_peak(format, stream_index, album_mode, &peak) &&
		    params.scale * peak > 1.0f)
			params.scale = (float)(1.0 / peak);
	}
	if (params.scale == 1.0f &&
	    !(config->use_booster && config->use_replaygain && have_gain))
		return params;
	if (params.scale > FF_REPLAYGAIN_MAX_SCALE)
		params.scale = FF_REPLAYGAIN_MAX_SCALE;
	params.booster = config->use_booster && config->use_replaygain &&
		have_gain;
	params.active = TRUE;
	return params;
}

static float boost(float sample)
{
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
