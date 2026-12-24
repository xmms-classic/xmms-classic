#include <gtk/gtk.h>

#include "libxmms/xmmsctrl.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/main.h"

Config cfg;

gint util_to_logical(gint device_px)
{
	return device_px;
}

gdouble util_to_logical_scale(gdouble skin_scale)
{
	return skin_scale;
}

void util_set_default_window_size(GtkWindow *window, gint device_width, gint device_height)
{
	(void) window;
	(void) device_width;
	(void) device_height;
}

void widget_surface_root_origin(GtkWidget *widget, gint *x, gint *y)
{
	(void) widget;
	if (x)
		*x = 0;
	if (y)
		*y = 0;
}

void xmms_remote_play(gint session)
{
	(void) session;
}

void xmms_remote_pause(gint session)
{
	(void) session;
}

void xmms_remote_stop(gint session)
{
	(void) session;
}

void xmms_remote_main_win_toggle(gint session, gboolean show)
{
	(void) session;
	(void) show;
}

void xmms_remote_eject(gint session)
{
	(void) session;
}

void xmms_remote_playlist_prev(gint session)
{
	(void) session;
}

void xmms_remote_playlist_next(gint session)
{
	(void) session;
}

void xmms_remote_toggle_repeat(gint session)
{
	(void) session;
}

void xmms_remote_toggle_shuffle(gint session)
{
	(void) session;
}
