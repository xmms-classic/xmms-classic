/*  XMMS - Cross-platform multimedia player
 *
 *  Legacy visualization frame request adapter.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_frame_request.h"

#include <string.h>

#include "vis_frame.h"

gboolean vis_frame_serve_request(gint time_ms,
				 const XmmsCtrlVisRequest *request,
				 XmmsCtrlVisFrame *frame)
{
	gboolean want_pcm;
	gboolean want_freq;
	gint pcm_channels;
	gint freq_channels;

	if (!request || !frame)
		return FALSE;
	want_pcm = (request->wants & XMMS_CTRL_VIS_WANT_PCM) != 0;
	want_freq = (request->wants & XMMS_CTRL_VIS_WANT_FREQ) != 0;
	pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	freq_channels = CLAMP(request->freq_channels, 1, 2);
	if (!want_pcm && !want_freq)
	{
		frame->pcm_channels = 0;
		frame->freq_channels = 0;
		frame->flags = 0;
		return FALSE;
	}
	frame->pcm_channels = want_pcm ? pcm_channels : 0;
	frame->freq_channels = want_freq ? freq_channels : 0;
	if (!vis_frame_read_prepared(time_ms, want_pcm, pcm_channels,
				     want_freq, freq_channels, frame->pcm,
				     frame->freq))
	{
		vis_frame_request_formats(want_pcm, pcm_channels, want_freq,
					  freq_channels);
		frame->flags = 0;
		return FALSE;
	}
	frame->flags = XMMS_CTRL_VIS_FRAME_VALID;
	return TRUE;
}
