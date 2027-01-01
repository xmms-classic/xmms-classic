#ifndef VIS_FORMAT_H
#define VIS_FORMAT_H

#include <glib.h>

#include "vis_frame.h"

#define VIS_FORMAT_PCM_MONO (1u << 0)
#define VIS_FORMAT_PCM_STEREO (1u << 1)
#define VIS_FORMAT_FREQ_MONO (1u << 2)
#define VIS_FORMAT_FREQ_STEREO (1u << 3)
#define VIS_FORMAT_PCM_BOTH (VIS_FORMAT_PCM_MONO | VIS_FORMAT_PCM_STEREO)
#define VIS_FORMAT_FREQ_BOTH (VIS_FORMAT_FREQ_MONO | VIS_FORMAT_FREQ_STEREO)

gboolean vis_frame_selected_snapshot(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				     gint *nch, guint64 *serial);
gboolean vis_frame_due_frame(gint time_ms,
			     gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			     gint *nch, guint64 *serial);

guint vis_format_mask(const VisFormatRequest *request);
void vis_format_compute(guint64 serial,
			gint16 raw[2][VIS_FRAME_PCM_SAMPLES], gint nch,
			const VisFormatRequest *request,
			gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			gint16 freq[2][VIS_FRAME_FREQ_BINS]);
void vis_format_prepare(guint64 serial,
			gint16 raw[2][VIS_FRAME_PCM_SAMPLES], gint nch,
			guint mask);
gboolean vis_format_read(guint64 serial,
			 const VisFormatRequest *request,
			 gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			 gint16 freq[2][VIS_FRAME_FREQ_BINS]);
void vis_format_clear(void);

#endif
