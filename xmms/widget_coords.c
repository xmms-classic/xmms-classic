/*  XMMS - Cross-platform multimedia player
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
#include <gdk/x11/gdkx.h>
#include <gtk/gtk.h>
#include <X11/Xlib.h>

#include "widget.h"

void widget_surface_root_origin(GtkWidget * widget, gint * x, gint * y)
{
	GtkNative *native = gtk_widget_get_native(widget);
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	gint ox = 0, oy = 0;

	if (surface && GDK_IS_X11_SURFACE(surface))
	{
		GdkDisplay *display = gdk_surface_get_display(surface);
		Window child;

		XTranslateCoordinates(GDK_DISPLAY_XDISPLAY(display),
				      GDK_SURFACE_XID(surface),
				      gdk_x11_display_get_xrootwindow(display),
				      0, 0, &ox, &oy, &child);
	}
	*x = ox; *y = oy;
}

gint widget_surface_scale_factor(GtkWidget * widget)
{
	GtkNative *native = gtk_widget_get_native(widget);
	GdkSurface *surface;

	if (!native)
		return 1;
	surface = gtk_native_get_surface(native);
	return surface ? MAX(gdk_surface_get_scale_factor(surface), 1) : 1;
}

void widget_root_to_local(GtkWidget * widget, gdouble x_root, gdouble y_root,
			  gdouble * x, gdouble * y)
{
	gint origin_x, origin_y;
	gint scale = widget_surface_scale_factor(widget);

	widget_surface_root_origin(widget, &origin_x, &origin_y);
	*x = (x_root - origin_x) / scale;
	*y = (y_root - origin_y) / scale;
}
