/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_PLACEHOLDER_H
#define CHRISTMAS_TREE_PLACEHOLDER_H

#include <glib.h>

#include "audio_analysis.h"
#include "render_quality.h"

void christmas_placeholder_fill(guint8 *pixels, guint width, guint height,
				guint stride,
				const ChristmasAudioAnalysis *animation);
void christmas_placeholder_fill_quality(guint8 *pixels, guint width,
					guint height, guint stride,
					const ChristmasAudioAnalysis *animation,
					ChristmasRenderQuality quality);

#endif
