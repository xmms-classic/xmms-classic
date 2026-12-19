#ifndef VIS_FRAME_H
#define VIS_FRAME_H

#include <glib.h>

/* Frame math shared by in-process vis plugins and vis clients. */
#define VIS_FRAME_PCM_SAMPLES 512
#define VIS_FRAME_FREQ_BINS 256

void vis_frame_capture(const void *pcm_data, gint nch);
void vis_frame_clear(void);
void vis_frame_set_title(const gchar *title);
guint16 vis_frame_read_title(guint16 revision, gchar *dest, gsize size);
gboolean vis_frame_available(void);
void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS]);

void vis_calc_stereo_pcm(gint16 dest[2][VIS_FRAME_PCM_SAMPLES],
			 gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch);
void vis_calc_mono_pcm(gint16 dest[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch);
void vis_calc_mono_freq(gint16 dest[2][VIS_FRAME_FREQ_BINS],
			gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch);
void vis_calc_stereo_freq(gint16 dest[2][VIS_FRAME_FREQ_BINS],
			  gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch);

#endif
