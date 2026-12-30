/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "placeholder.h"

#include <math.h>
#include <string.h>

typedef struct
{
	gint x;
	gint y;
	gint radius;
	guint8 r;
	guint8 g;
	guint8 b;
} Ornament;

static const Ornament ornaments[] = {
	{ -95, 275, 11, 235, 48, 52 },
	{ 60, 250, 10, 250, 196, 62 },
	{ -20, 340, 12, 235, 48, 52 },
	{ 105, 365, 11, 72, 146, 242 },
	{ -125, 420, 12, 250, 196, 62 },
	{ -45, 465, 13, 72, 146, 242 },
	{ 85, 485, 12, 235, 48, 52 },
	{ -105, 535, 13, 235, 48, 52 },
	{ 20, 555, 12, 250, 196, 62 },
	{ 130, 545, 11, 72, 146, 242 }
};

static guint8 clamp_channel(gfloat value)
{
	if (value <= 0.0f)
		return 0;
	if (value >= 255.0f)
		return 255;
	return (guint8) value;
}

static guint hash_u32(guint value)
{
	value ^= value >> 16;
	value *= 0x7feb352du;
	value ^= value >> 15;
	value *= 0x846ca68bu;
	value ^= value >> 16;
	return value;
}

static void fill_span(guint8 *pixels, guint stride, guint width, guint height,
		      gint y, gint x0, gint x1, guint8 r, guint8 g, guint8 b)
{
	guint8 *row;
	gint x;

	if (y < 0 || (guint) y >= height || x1 <= x0)
		return;
	if (x0 < 0)
		x0 = 0;
	if (x1 > (gint) width)
		x1 = (gint) width;
	if (x0 >= x1)
		return;
	row = pixels + (gsize) y * stride + (gsize) x0 * 4;
	for (x = x0; x < x1; x++)
	{
		row[0] = r;
		row[1] = g;
		row[2] = b;
		row[3] = 255;
		row += 4;
	}
}

static void draw_background(guint8 *pixels, guint width, guint height,
			    guint stride)
{
	guint y;
	guint x;

	for (y = 0; y < height; y++)
	{
		gfloat t = height > 1 ? (gfloat) y / (gfloat) (height - 1) :
					0.0f;
		guint8 r = clamp_channel(7.0f + 11.0f * t);
		guint8 g = clamp_channel(15.0f + 29.0f * t);
		guint8 b = clamp_channel(44.0f + 62.0f * t);
		guint8 *row = pixels + (gsize) y * stride;

		for (x = 0; x < width; x++)
		{
			row[0] = r;
			row[1] = g;
			row[2] = b;
			row[3] = 255;
			row += 4;
		}
	}
}

static void draw_stars(guint8 *pixels, guint width, guint height,
		       guint stride, const ChristmasAudioAnalysis *animation,
		       guint count)
{
	guint i;

	for (i = 0; i < count; i++)
	{
		guint h1 = hash_u32(i * 2654435761u + 17u);
		guint h2 = hash_u32(i * 2246822519u + 53u);
		gint x = (gint) (h1 % width);
		gint y = (gint) (h2 % (height * 2 / 3 + 1));
		gfloat twinkle = 0.55f +
			0.45f * sinf(animation->time * (0.8f + (i % 5) * 0.21f) +
				    (gfloat) i);
		guint8 value = clamp_channel(150.0f + 105.0f * twinkle +
					     20.0f * animation->star_pulse);
		gint size = (i % 11 == 0) ? 2 : 1;

		fill_span(pixels, stride, width, height, y, x, x + size,
			  value, value, 255);
		if (size > 1)
			fill_span(pixels, stride, width, height, y + 1, x,
				  x + size, value, value, 255);
	}
}

static void draw_snow_mound(guint8 *pixels, guint width, guint height,
			    guint stride)
{
	gfloat cx = width * 0.5f;
	gfloat cy = height * 0.845f;
	gfloat rx = width * 0.34f;
	gfloat ry = height * 0.060f;
	gint y;

	for (y = (gint) floorf(cy - ry); y <= (gint) ceilf(cy + ry); y++)
	{
		gfloat dy = ((gfloat) y - cy) / ry;
		gfloat span;

		if (dy < -1.0f || dy > 1.0f)
			continue;
		span = sqrtf(MAX(0.0f, 1.0f - dy * dy));
		fill_span(pixels, stride, width, height, y,
			  (gint) (cx - rx * span), (gint) (cx + rx * span),
			  208, 224, 244);
	}
}

static void draw_trunk(guint8 *pixels, guint width, guint height,
		       guint stride)
{
	gint x0 = (gint) (width * 0.478f);
	gint x1 = (gint) (width * 0.522f);
	gint y0 = (gint) (height * 0.715f);
	gint y1 = (gint) (height * 0.835f);
	gint y;

	if (x1 <= x0)
		x1 = x0 + 1;
	for (y = y0; y < y1; y++)
		fill_span(pixels, stride, width, height, y, x0, x1,
			  126, 74, 40);
	fill_span(pixels, stride, width, height, y0, x0, x0 + 1,
		  158, 98, 56);
}

static void draw_tree_tier(guint8 *pixels, guint width, guint height,
			   guint stride, gfloat top, gfloat base, gfloat half,
			   guint8 r, guint8 g, guint8 b)
{
	gint y0 = (gint) (height * top);
	gint y1 = (gint) (height * base);
	gint y;

	if (y1 <= y0)
		y1 = y0 + 1;
	for (y = y0; y <= y1; y++)
	{
		gfloat t = (gfloat) (y - y0) / (gfloat) (y1 - y0);
		gfloat extent = width * half * t;
		gint x0 = (gint) (width * 0.5f - extent);
		gint x1 = (gint) (width * 0.5f + extent + 1.0f);
		gfloat shade = 0.86f + 0.14f * t;

		fill_span(pixels, stride, width, height, y, x0, x1,
			  clamp_channel(r * shade), clamp_channel(g * shade),
			  clamp_channel(b * shade));
	}
}

static void draw_tree(guint8 *pixels, guint width, guint height,
		      guint stride, const ChristmasAudioAnalysis *animation)
{
	gfloat pulse = 0.82f + 0.28f * animation->mid +
		0.22f * animation->beat_surge + 0.10f * animation->energy;
	guint8 r = clamp_channel(32.0f * pulse);
	guint8 g = clamp_channel(168.0f * pulse);

	draw_trunk(pixels, width, height, stride);
	draw_tree_tier(pixels, width, height, stride, 0.19f, 0.44f, 0.125f,
		       r, g, 72);
	draw_tree_tier(pixels, width, height, stride, 0.33f, 0.61f, 0.175f,
		       r, g, 74);
	draw_tree_tier(pixels, width, height, stride, 0.48f, 0.79f, 0.225f,
		       r, g, 78);
}

static void draw_star(guint8 *pixels, guint width, guint height,
		      guint stride, const ChristmasAudioAnalysis *animation)
{
	gfloat radius = MAX(5.0f, height * 0.044f) *
		(1.0f + 0.22f * animation->star_pulse +
		 0.30f * animation->beat_surge);
	gint cx = (gint) (width * 0.5f);
	gint cy = (gint) (height * 0.145f);
	gint ry = (gint) ceilf(radius * 1.35f);
	gint y;

	for (y = cy - ry; y <= cy + ry; y++)
	{
		gint rx = (gint) ceilf(radius * 1.35f);
		gint x;

		for (x = cx - rx; x <= cx + rx; x++)
		{
			gfloat dx = fabsf((gfloat) (x - cx)) / radius;
			gfloat dy = fabsf((gfloat) (y - cy)) / radius;
			gfloat dist;
			guint8 r;
			guint8 g;
			guint8 b;

			if (dx + dy <= 1.05f ||
			    (dx < 0.28f && dy < 1.35f) ||
			    (dy < 0.28f && dx < 1.35f))
			{
				r = 255;
				g = 232;
				b = 88;
			}
			else
			{
				dist = dx + dy;
				if (dist > 2.15f)
					continue;
				r = 205;
				g = 162;
				b = 52;
			}
			fill_span(pixels, stride, width, height, y, x, x + 1,
				  r, g, b);
		}
	}
	fill_span(pixels, stride, width, height, cy, cx - 1, cx + 2,
		  255, 250, 205);
}

static void draw_ornaments(guint8 *pixels, guint width, guint height,
			   guint stride, const ChristmasAudioAnalysis *animation,
			   guint count)
{
	gfloat scale_x = (gfloat) width / 960.0f;
	gfloat scale_y = (gfloat) height / 720.0f;
	gfloat radius_scale = 0.85f + 0.22f * animation->light_twinkle +
		0.30f * animation->beat_surge;
	guint i;

	for (i = 0; i < count; i++)
	{
		const Ornament *ornament = &ornaments[i];
		gint cx = (gint) (width * 0.5f + ornament->x * scale_x);
		gint cy = (gint) (ornament->y * scale_y);
		gint radius = MAX(3, (gint) (ornament->radius *
					     MIN(scale_x, scale_y) *
					     radius_scale));
		gfloat boost = 0.82f + 0.25f * animation->light_twinkle +
			0.30f * animation->beat_surge;
		guint8 r = clamp_channel(ornament->r * boost);
		guint8 g = clamp_channel(ornament->g * boost);
		guint8 b = clamp_channel(ornament->b * boost);
		gint y;

		for (y = cy - radius; y <= cy + radius; y++)
		{
			gfloat dy = (gfloat) (y - cy);
			gfloat remain = (gfloat) (radius * radius) - dy * dy;
			gint extent;

			if (remain <= 0.0f)
				continue;
			extent = (gint) sqrtf(remain);
			fill_span(pixels, stride, width, height, y,
				  cx - extent, cx + extent + 1, r, g, b);
		}
		fill_span(pixels, stride, width, height, cy - radius / 2,
			  cx - radius / 3, cx, 255, 245, 225);
	}
}

static void draw_snowfall(guint8 *pixels, guint width, guint height,
			  guint stride,
			  const ChristmasAudioAnalysis *animation)
{
	guint i;

	for (i = 0; i < 64; i++)
	{
		guint h1 = hash_u32(i * 747796405u + 9u);
		guint h2 = hash_u32(i * 2891336453u + 31u);
		gfloat base_x = (gfloat) (h1 % width);
		gfloat speed = 0.35f + (gfloat) (h2 % 100) / 100.0f;
		gfloat fall = animation->time * speed * height * 0.14f;
		gint x = (gint) (base_x +
				 sinf(animation->time * 0.7f + i) *
					 (width * 0.006f));
		gint y = (gint) fmodf((gfloat) (h2 % height) + fall,
				      (gfloat) height);
		gint size = (i % 9 == 0) ? 3 : 2;

		fill_span(pixels, stride, width, height, y, x, x + size,
			  224, 235, 250);
		if (size > 2)
			fill_span(pixels, stride, width, height, y + 1, x,
				  x + size, 224, 235, 250);
	}
}

void christmas_placeholder_fill_quality(guint8 *pixels, guint width,
					guint height, guint stride,
					const ChristmasAudioAnalysis *animation,
					ChristmasRenderQuality quality)
{
	ChristmasAudioAnalysis idle;
	guint stars;
	guint ornaments_drawn;

	if (!pixels || width == 0 || height == 0 || stride < width * 4)
		return;
	if (!animation)
	{
		christmas_audio_analysis_init(&idle);
		animation = &idle;
	}
	stars = christmas_render_quality_count(quality, 72);
	ornaments_drawn = christmas_render_quality_count(
		quality, G_N_ELEMENTS(ornaments));
	memset(pixels, 0, (gsize) stride * height);
	draw_background(pixels, width, height, stride);
	draw_stars(pixels, width, height, stride, animation, stars);
	draw_snow_mound(pixels, width, height, stride);
	draw_tree(pixels, width, height, stride, animation);
	draw_star(pixels, width, height, stride, animation);
	draw_ornaments(pixels, width, height, stride, animation,
			ornaments_drawn);
	if (quality == CHRISTMAS_QUALITY_FULL)
		draw_snowfall(pixels, width, height, stride, animation);
}

void christmas_placeholder_fill(guint8 *pixels, guint width, guint height,
				guint stride,
				const ChristmasAudioAnalysis *animation)
{
	christmas_placeholder_fill_quality(pixels, width, height, stride,
					   animation, CHRISTMAS_QUALITY_FULL);
}
