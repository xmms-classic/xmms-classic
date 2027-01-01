#include "equalizer.h"

#include <math.h>
#include <string.h>

#include "xmms/eq_gain.h"

const double ffaudio_eq_band_hz[FFAUDIO_EQ_BANDS] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

#define FFAUDIO_EQ_Q 1.0

static double clamp_db(double db)
{
	return CLAMP(db, EQ_GAIN_DB_MIN, EQ_GAIN_DB_MAX);
}

static void biquad_peaking(FfBiquad *b, double rate, double hz, double db)
{
	double w0 = 2.0 * M_PI * hz / rate;
	double alpha = sin(w0) / (2.0 * FFAUDIO_EQ_Q);
	double gain = pow(10.0, db / 20.0);
	double A = sqrt(gain);
	double cos_w0 = cos(w0);
	double a0 = 1.0 + alpha / A;

	b->b0 = (1.0 + A * alpha) / a0;
	b->b1 = (-2.0 * cos_w0) / a0;
	b->b2 = (1.0 - A * alpha) / a0;
	b->a1 = (-2.0 * cos_w0) / a0;
	b->a2 = (1.0 - alpha / A) / a0;
	b->x1 = b->x2 = b->y1 = b->y2 = 0.0;
}

void ff_equalizer_set(FfEqualizer *eq, gboolean active, float preamp_db,
		      const float *bands_db, int rate)
{
	g_return_if_fail(eq != NULL);
	g_return_if_fail(bands_db != NULL);
	g_return_if_fail(rate > 0);

	memset(eq, 0, sizeof *eq);
	eq->active = active;
	eq->active_count = 0;
	memset(eq->active_band, 0, sizeof eq->active_band);
	if (!active)
	{
		eq->bypass = TRUE;
		return;
	}
	eq->rate = rate;
	eq->preamp = pow(10.0, clamp_db((double) preamp_db) / 20.0);
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double db = clamp_db((double) bands_db[i]);

		if (db == 0.0 || ffaudio_eq_band_hz[i] >= rate / 2.0)
		{
			for (int c = 0; c < 2; c++)
				eq->band[c][i] = (FfBiquad){ .b0 = 1.0 };
			continue;
		}
		eq->active_band[eq->active_count++] = (guint8) i;
		for (int c = 0; c < 2; c++)
			biquad_peaking(&eq->band[c][i], rate,
				       ffaudio_eq_band_hz[i], db);
	}
	eq->bypass = eq->active_count == 0 && eq->preamp == 1.0;
}

static double biquad_tick(FfBiquad *b, double x)
{
	double y = b->b0 * x + b->b1 * b->x1 + b->b2 * b->x2 -
		   b->a1 * b->y1 - b->a2 * b->y2;

	b->x2 = b->x1;
	b->x1 = x;
	b->y2 = b->y1;
	b->y1 = y;
	return y;
}

void ff_equalizer_process(FfEqualizer *eq, float *samples, int frames,
			  int channels)
{
	g_return_if_fail(eq != NULL);
	g_return_if_fail(samples != NULL);
	g_return_if_fail(frames >= 0);
	g_return_if_fail(channels >= 1 && channels <= 2);

	if (!eq->active || eq->bypass)
		return;
	for (int i = 0; i < frames; i++)
		for (int c = 0; c < channels; c++)
		{
			double value = eq->preamp * samples[i * channels + c];

			for (int k = 0; k < eq->active_count; k++)
			{
				int band = eq->active_band[k];

				value = biquad_tick(&eq->band[c][band], value);
			}
			samples[i * channels + c] = value;
		}
}
