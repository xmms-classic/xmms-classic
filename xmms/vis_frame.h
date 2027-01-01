#ifndef VIS_FRAME_H
#define VIS_FRAME_H

#include <glib.h>

/* Frame math shared by in-process vis plugins and vis clients. */
#define VIS_FRAME_PCM_SAMPLES 512
#define VIS_FRAME_FREQ_BINS 256
#define VIS_FRAME_RING_CAPACITY 2048

typedef struct
{
	gboolean pcm;
	gint pcm_channels;
	gboolean freq;
	gint freq_channels;
} VisFormatRequest;

void vis_frame_capture(const void *pcm_data, gint nch);
#ifdef XMMS_VIS_FRAME_TEST_HOOK
extern guint vis_frame_select_work;
#endif
void vis_frame_push(gint time_ms, const void *pcm_data, gint nch,
		    gint length);
void vis_frame_push_interleaved(gint time_ms, const gint16 *pcm_data,
				gint nch, gint frames);
void vis_frame_set_inprocess_consumer(gboolean active);
void vis_frame_set_stream_clients(gint clients);
gboolean vis_frame_capture_active(void);
void vis_frame_reset_capture_state(void);
void vis_frame_set_request_clock(gint64 (*clock)(void));
gboolean vis_frame_select(gint time_ms);
gboolean vis_frame_selected(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			    gint *nch, gint *length);
gboolean vis_frame_select_copy(gint time_ms,
			       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			       gint *nch, gint *length);
gboolean vis_frame_select_compute(gint time_ms,
				  const VisFormatRequest *request,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint16 freq[2][VIS_FRAME_FREQ_BINS],
				  guint64 *serial_out);
gboolean vis_frame_read_prepared(gint time_ms,
				 const VisFormatRequest *request,
				 gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				 gint16 freq[2][VIS_FRAME_FREQ_BINS]);
gboolean vis_frame_read_prepared_serial(
	gint time_ms, const VisFormatRequest *request,
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
	gint16 freq[2][VIS_FRAME_FREQ_BINS], guint64 *serial);
void vis_frame_request_formats(const VisFormatRequest *request);
void vis_frame_prepare_requested(void);
void vis_frame_clear(void);
void vis_frame_set_title(const gchar *title);
guint16 vis_frame_read_title(guint16 revision, gchar *dest, gsize size);
gboolean vis_frame_available(void);
guint64 vis_frame_selected_serial(void);
void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS]);
void vis_frame_compute_frame(guint64 serial,
			     gint16 raw[2][VIS_FRAME_PCM_SAMPLES],
			     gint nch, const VisFormatRequest *request,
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
