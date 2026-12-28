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
	VisFormatRequest formats;

	if (!request || !frame)
		return FALSE;
	formats.pcm = (request->wants & XMMS_CTRL_VIS_WANT_PCM) != 0;
	formats.freq = (request->wants & XMMS_CTRL_VIS_WANT_FREQ) != 0;
	formats.pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	formats.freq_channels = CLAMP(request->freq_channels, 1, 2);
	if (!formats.pcm && !formats.freq)
	{
		frame->pcm_channels = 0;
		frame->freq_channels = 0;
		frame->flags = 0;
		return FALSE;
	}
	frame->pcm_channels = formats.pcm ? formats.pcm_channels : 0;
	frame->freq_channels = formats.freq ? formats.freq_channels : 0;
	if (!vis_frame_read_prepared(time_ms, &formats, frame->pcm,
				     frame->freq))
	{
		vis_frame_request_formats(&formats);
		frame->flags = 0;
		return FALSE;
	}
	frame->flags = XMMS_CTRL_VIS_FRAME_VALID;
	return TRUE;
}
