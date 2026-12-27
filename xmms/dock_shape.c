/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#include "xmms.h"
#include <X11/extensions/shape.h>

static Display *shape_display(void)
{
	return GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
}

static Window shape_window_xid(GtkWidget *w)
{
	GdkSurface *surface;

	if (!GTK_IS_NATIVE(w))
		return None;
	surface = gtk_native_get_surface(GTK_NATIVE(w));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return None;
	return GDK_SURFACE_XID(surface);
}

#ifdef G_WORDS_BIGENDIAN
#define SHAPE_A1_SET(row, x)	(((row)[(x) >> 3] >> (7 - ((x) & 7))) & 1)
#else
#define SHAPE_A1_SET(row, x)	(((row)[(x) >> 3] >> ((x) & 7)) & 1)
#endif

void dock_apply_shape_mask(GtkWidget *w, cairo_surface_t *mask)
{
	Display *dpy = shape_display();
	Window xwin = shape_window_xid(w);
	GArray *rects;
	guchar *data;
	gint width, height, stride, x, y, i;

	if (w == NULL || xwin == None || !mask)
		return;

	cairo_surface_flush(mask);
	data = cairo_image_surface_get_data(mask);
	stride = cairo_image_surface_get_stride(mask);
	width = cairo_image_surface_get_width(mask);
	height = cairo_image_surface_get_height(mask);
	if (!data || width <= 0 || height <= 0)
		return;

	rects = g_array_new(FALSE, FALSE, sizeof(XRectangle));
	for (y = 0; y < height; y++)
	{
		const guchar *row = data + y * stride;

		x = 0;
		while (x < width)
		{
			gint start;

			while (x < width && !SHAPE_A1_SET(row, x))
				x++;
			start = x;
			while (x < width && SHAPE_A1_SET(row, x))
				x++;
			if (x > start)
			{
				XRectangle rect;

				rect.x = start;
				rect.y = y;
				rect.width = x - start;
				rect.height = 1;
				g_array_append_val(rects, rect);
			}
		}
	}

	for (i = 0; i < (gint) rects->len; i += 8192)
	{
		XShapeCombineRectangles(dpy, xwin, ShapeBounding, 0, 0,
					 (XRectangle *) rects->data + i,
					 MIN(8192, (gint) rects->len - i),
					 i ? ShapeUnion : ShapeSet,
					 Unsorted);
	}

	g_array_free(rects, TRUE);
}
