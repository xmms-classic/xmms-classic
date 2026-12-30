/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_RENDER_QUALITY_H
#define CHRISTMAS_TREE_RENDER_QUALITY_H

#include <glib.h>

typedef enum
{
	CHRISTMAS_QUALITY_FULL = 0,
	CHRISTMAS_QUALITY_REDUCED = 1
} ChristmasRenderQuality;

#define CHRISTMAS_QUALITY_ENTER_FRAMES 12u
#define CHRISTMAS_QUALITY_RECOVER_FRAMES 30u
#define CHRISTMAS_QUALITY_RESUME_GAP_US G_GINT64_CONSTANT(250000)

typedef struct
{
	gint64 budget_us;
	guint slow_frames;
	guint fast_frames;
	ChristmasRenderQuality quality;
} ChristmasRenderQualityState;

void christmas_render_quality_init(ChristmasRenderQualityState *state,
				   guint refresh_ms);
ChristmasRenderQuality christmas_render_quality_update(
	ChristmasRenderQualityState *state, gint64 callback_us,
	gint64 interval_us);
guint christmas_render_quality_count(ChristmasRenderQuality quality,
				     guint full_count);
gboolean christmas_render_quality_allow_title_upload(
	ChristmasRenderQuality quality, gboolean has_content);
const gchar *christmas_render_quality_name(ChristmasRenderQuality quality);

#endif
