#ifndef XMMS_FFAUDIO_EQUALIZER_H
#define XMMS_FFAUDIO_EQUALIZER_H

#include <glib.h>

#define FFAUDIO_EQ_BANDS 10

typedef struct
{
	double b0, b1, b2, a1, a2;
	double x1, x2, y1, y2;
} FfBiquad;

typedef struct
{
	gboolean active;
	gboolean bypass;
	int rate;
	guint8 active_count;
	guint8 active_band[FFAUDIO_EQ_BANDS];
	double preamp;
	FfBiquad band[2][FFAUDIO_EQ_BANDS];
} FfEqualizer;

extern const double ffaudio_eq_band_hz[FFAUDIO_EQ_BANDS];

void ff_equalizer_set(FfEqualizer *eq, gboolean active, float preamp_db,
		      const float *bands_db, int rate);

void ff_equalizer_process(FfEqualizer *eq, float *samples, int frames,
			  int channels);

#endif
