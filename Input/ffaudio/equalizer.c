#include "equalizer.h"

#include <math.h>
#include <string.h>

const double ffaudio_eq_band_hz[FFAUDIO_EQ_BANDS] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

#define FFAUDIO_EQ_Q 1.0
#define FFAUDIO_EQ_DB_PER_STEP (20.0 * log10(2.0) / 10.0)

static void biquad_peaking(FfBiquad *b, double rate, double hz, double db)
{
	double w0 = 2.0 * M_PI * hz / rate;
	double alpha = sin(w0) / (2.0 * FFAUDIO_EQ_Q);
	double A = pow(10.0, db / 40.0);
	double cos_w0 = cos(w0);
	double two_sqrt_A_alpha = 2.0 * sqrt(A) * alpha;
	double a0 = 1.0 + alpha / A;

	b->b0 = (1.0 + A * alpha) / a0;
	b->b1 = (-2.0 * cos_w0) / a0;
	b->b2 = (1.0 - A * alpha) / a0;
	b->a1 = (-2.0 * cos_w0) / a0;
	b->a2 = (1.0 - alpha / A) / a0;
	b->x1 = b->x2 = b->y1 = b->y2 = 0.0;
}

void ff_equalizer_set(FfEqualizer *eq, gboolean active, float preamp,
		      const float *bands, int rate)
{
	g_return_if_fail(eq != NULL);
	g_return_if_fail(bands != NULL);
	g_return_if_fail(rate > 0);

	eq->active = active;
	if (!active)
		return;
	eq->rate = rate;
	eq->preamp = pow(2.0, CLAMP((double) preamp, -20.0, 20.0) / 10.0);
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double step = CLAMP((double) bands[i], -20.0, 20.0);

			if (ffaudio_eq_band_hz[i] >= rate / 2.0)
		{
			for (int c = 0; c < 2; c++)
				eq->band[c][i] = (FfBiquad){ .b0 = 1.0 };
			continue;
		}
		for (int c = 0; c < 2; c++)
			biquad_peaking(&eq->band[c][i], rate,
				       ffaudio_eq_band_hz[i],
				       step * FFAUDIO_EQ_DB_PER_STEP);
	}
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

	if (!eq->active)
		return;
	for (int i = 0; i < frames; i++)
		for (int c = 0; c < channels; c++)
		{
			double value = eq->preamp * samples[i * channels + c];

			for (int band = 0; band < FFAUDIO_EQ_BANDS; band++)
				value = biquad_tick(&eq->band[c][band], value);
			samples[i * channels + c] = value;
		}
}
