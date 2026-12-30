/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "render_quality.h"

void christmas_render_quality_init(ChristmasRenderQualityState *state,
				   guint refresh_ms)
{
	if (!state)
		return;
	state->budget_us = (gint64) MAX(refresh_ms, 1u) * 1000;
	state->slow_frames = 0;
	state->fast_frames = 0;
	state->quality = CHRISTMAS_QUALITY_FULL;
}

ChristmasRenderQuality christmas_render_quality_update(
	ChristmasRenderQualityState *state, gint64 callback_us,
	gint64 interval_us)
{
	gboolean slow;
	gboolean fast;

	if (!state)
		return CHRISTMAS_QUALITY_FULL;
	if (interval_us <= 0 ||
	    interval_us > CHRISTMAS_QUALITY_RESUME_GAP_US)
	{
		state->slow_frames = 0;
		state->fast_frames = 0;
		return state->quality;
	}
	slow = callback_us > state->budget_us ||
	       interval_us * 2 > state->budget_us * 3;
	fast = callback_us * 4 <= state->budget_us * 3 &&
	       interval_us * 4 <= state->budget_us * 5;
	if (slow)
	{
		state->fast_frames = 0;
		if (state->slow_frames < G_MAXUINT)
			state->slow_frames++;
		if (state->quality == CHRISTMAS_QUALITY_FULL &&
		    state->slow_frames >= CHRISTMAS_QUALITY_ENTER_FRAMES)
			state->quality = CHRISTMAS_QUALITY_REDUCED;
	}
	else if (fast)
	{
		state->slow_frames = 0;
		if (state->fast_frames < G_MAXUINT)
			state->fast_frames++;
		if (state->quality == CHRISTMAS_QUALITY_REDUCED &&
		    state->fast_frames >= CHRISTMAS_QUALITY_RECOVER_FRAMES)
			state->quality = CHRISTMAS_QUALITY_FULL;
	}
	else
	{
		state->slow_frames = 0;
		state->fast_frames = 0;
	}
	return state->quality;
}

guint christmas_render_quality_count(ChristmasRenderQuality quality,
				     guint full_count)
{
	if (quality == CHRISTMAS_QUALITY_FULL || full_count <= 1)
		return full_count;
	return MAX(1u, full_count / 2);
}

gboolean christmas_render_quality_allow_title_upload(
	ChristmasRenderQuality quality, gboolean has_content)
{
	return quality == CHRISTMAS_QUALITY_FULL || !has_content;
}

const gchar *christmas_render_quality_name(ChristmasRenderQuality quality)
{
	return quality == CHRISTMAS_QUALITY_REDUCED ? "reduced" : "full";
}
