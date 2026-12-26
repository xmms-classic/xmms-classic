/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "libxmms/trace.h"
#include "xmms.h"

static gint svis_redraw_delays[] = {1, 2, 4, 8};
static guint8 svis_scope_colors[] = {20, 19, 18, 19, 20};
static guint8 svis_vu_normal_colors[] = {17, 17, 17, 12, 12, 12, 2, 2};

#define SVIS_HEIGHT 5
#define SVIS_WIDTH 38

void svis_timeout_func(SVis * svis, guchar * data)
{
	static GTimer *timer = NULL;
	gulong micros = 9999999;
	gboolean falloff = FALSE;
	gint i;

	if (!timer)
	{
		timer = g_timer_new();
		g_timer_start(timer);
	}
	else
	{
		g_timer_elapsed(timer, &micros);
		if (micros > 14000)
			g_timer_reset(timer);

	}

	if (cfg.vis_type == INPUT_VIS_ANALYZER)
	{
		if (micros > 14000)
			falloff = TRUE;

		for (i = 0; i < 2; i++)
		{
			if (falloff || data)
			{
				if (data && data[i] > svis->vs_data[i])
					svis->vs_data[i] = data[i];
				else if (falloff)
				{
					if (svis->vs_data[i] >= 2)
						svis->vs_data[i] -= 2;
					else
						svis->vs_data[i] = 0;
				}
			}

		}
	}
	else if (data)
	{
		for (i = 0; i < 75; i++)
			svis->vs_data[i] = data[i];
	}

	if (micros > 14000)
	{
		if (!svis->vs_refresh_delay)
		{
			draw_widget(&svis->vs_widget);
			svis->vs_refresh_delay = svis_redraw_delays[cfg.vis_refresh];

		}
		svis->vs_refresh_delay--;
	}
}

void svis_draw(Widget * w)
{
	xmms_trace_stage("vis.draw", "svis");
	SVis *svis = (SVis *) w;
	gint x, y, h, i, scale = cfg.doublesize + 1;
	guchar svis_color[24][3];
	guchar frame[SVIS_WIDTH * SVIS_HEIGHT], *ptr, c;
	guint32 colors[24], argb[SVIS_WIDTH * SVIS_HEIGHT];
	cairo_surface_t *frame_surface;
	cairo_t *cr;

	get_skin_viscolor(svis_color);
	for (y = 0; y < 24; y++)
	{
		colors[y] = svis_color[y][0] << 16 | svis_color[y][1] << 8 | svis_color[y][2];
	}

	{
		memset(frame, 0, sizeof (frame));
		if (cfg.vis_type == VIS_ANALYZER)
		{
			switch (cfg.vu_mode)
			{
				case VU_NORMAL:
					for (y = 0; y < 2; y++)
					{
						ptr = frame + ((y * 3) * SVIS_WIDTH);
						h = (svis->vs_data[y] * (scale > 1 ? 8 : 7)) / 37;
						for (x = 0; x < h; x++, ptr += 5)
						{
							c = svis_vu_normal_colors[x];
							*(ptr) = c;
							*(ptr + 1) = c;
							*(ptr + 2) = c;
							*(ptr + SVIS_WIDTH) = c;
							*(ptr + SVIS_WIDTH + 1) = c;
							*(ptr + SVIS_WIDTH + 2) = c;
						}
					}
					break;
				case VU_SMOOTH:
					for (y = 0; y < 2; y++)
					{
						ptr = frame + ((y * 3) * SVIS_WIDTH);
						for (x = 0; x < svis->vs_data[y]; x++, ptr++)
						{
							c = 17 - ((x * 15) / 37);
							*(ptr) = c;
							*(ptr + SVIS_WIDTH) = c;
						}
					}
					break;
			}
		}
		else if (cfg.vis_type == VIS_SCOPE)
		{
			for (x = 0; x < 38; x++)
			{
				h = svis->vs_data[x << 1] / 3;
				ptr = frame + ((4 - h) * SVIS_WIDTH) + x;
				*ptr = svis_scope_colors[h];
			}
		}
	}

	for (i = 0; i < SVIS_WIDTH * SVIS_HEIGHT; i++)
		argb[i] = 0xff000000u | colors[frame[i]];

	frame_surface = cairo_image_surface_create_for_data((guint8 *) argb,
							    CAIRO_FORMAT_ARGB32,
							    SVIS_WIDTH, SVIS_HEIGHT,
							    SVIS_WIDTH * 4);
	cr = cairo_create(svis->vs_widget.parent);
	cairo_set_source_surface(cr, frame_surface, svis->vs_widget.x,
				 svis->vs_widget.y);
	cairo_rectangle(cr, svis->vs_widget.x, svis->vs_widget.y,
			svis->vs_widget.width, svis->vs_widget.height);
	cairo_clip(cr);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(frame_surface);
}

void svis_clear_data(SVis * svis)
{
	gint i;

	for (i = 0; i < 75; i++)
	{
		svis->vs_data[i] = (cfg.vis_type == VIS_SCOPE) ? 6 : 0;
	}
}

void svis_clear(SVis * svis)
{
	if (svis->vs_clear_cb)
		svis->vs_clear_cb(svis->vs_widget.x, svis->vs_widget.y,
				  svis->vs_widget.width, svis->vs_widget.height);
}

SVis *create_svis(GList ** wlist, cairo_surface_t * parent, gint x, gint y)
{
	SVis *svis;

	svis = (SVis *) g_malloc0(sizeof (SVis));
	svis->vs_widget.parent = parent;
	svis->vs_widget.x = x;
	svis->vs_widget.y = y;
	svis->vs_widget.width = SVIS_WIDTH;
	svis->vs_widget.height = SVIS_HEIGHT;
	svis->vs_widget.visible = 1;
	svis->vs_widget.draw = svis_draw;

	add_widget(wlist, svis);
	return svis;
}
