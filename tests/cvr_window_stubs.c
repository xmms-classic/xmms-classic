#include <gtk/gtk.h>
#include <string.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_work.h"
#include "xmms/widget.h"
#include "xmms/dock.h"
#include "xmms/dock_snap.h"
#include "xmms/main.h"
#include "libxmms/xmmsctrl.h"

GList *dock_window_list;

static WidgetEventReturnCb key_cb_saved;
static gpointer key_cb_data;

static gchar *remote_file;
static gint remote_len, remote_pos, remote_pos_ms;
static gboolean remote_playing, remote_shuffle, remote_repeat;

void cvr_test_remote_set_track(const gchar *file, gint length, gint pos)
{
	g_free(remote_file);
	remote_file = g_strdup(file);
	remote_len = length;
	remote_pos = pos;
}

void cvr_test_remote_set_time(gint position_ms, gboolean playing)
{
	remote_pos_ms = position_ms;
	remote_playing = playing;
}

void cvr_test_remote_set_shuffle_repeat(gboolean shuffle, gboolean repeat)
{
	remote_shuffle = shuffle;
	remote_repeat = repeat;
}

void cvr_menu_popup(CvrState *st, gdouble x, gdouble y)
{
	(void) st;
	(void) x;
	(void) y;
}

void cvr_request_disable(void)
{
}

void window_placement_cancel_pending(void)
{
}

void dock_resize_widget(GtkWidget *widget, gint width, gint height)
{
	(void) widget;
	(void) width;
	(void) height;
}

void dock_set_uposition(GtkWidget *widget, gint x, gint y)
{
	(void) widget;
	(void) x;
	(void) y;
}

void mainwin_register_panel(GtkWidget *window)
{
	dock_window_list = g_list_append(dock_window_list, window);
}

void mainwin_unregister_panel(GtkWidget *window)
{
	dock_window_list = g_list_remove(dock_window_list, window);
}

void dock_move_press(GList *window_list, GtkWidget *w, WidgetEvent *event, gboolean move_list)
{
	(void) window_list;
	(void) w;
	(void) event;
	(void) move_list;
}

void dock_move_motion(GtkWidget *w, WidgetEvent *event)
{
	(void) w;
	(void) event;
}

void dock_move_release(GtkWidget *w)
{
	(void) w;
}

gboolean dock_is_moving(GtkWidget *w)
{
	(void) w;
	return FALSE;
}

void dock_snap_shift_neighbors(GtkWidget *widget, gint old_w, gint old_h,
			       gint new_w, gint new_h)
{
	(void) widget;
	(void) old_w;
	(void) old_h;
	(void) new_w;
	(void) new_h;
}

void dock_snap_resize(GtkWidget *widget, gint scale,
		      gint start_w, gint start_h,
		      gdouble raw_w, gdouble raw_h,
		      const ResizeSnapAxis *xspec,
		      const ResizeSnapAxis *yspec,
		      gboolean stepped,
		      gint *out_w, gint *out_h)
{
	gint snap_distance = (gint) cfg.snap_distance;

	(void) widget;
	if (out_w)
	{
		*out_w = resize_snap_resolve_axis(
			NULL, 0, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_WIDTH, scale, 0, raw_w, start_w,
			xspec, stepped);
	}
	if (out_h)
	{
		*out_h = resize_snap_resolve_axis(
			NULL, 0, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_HEIGHT, scale, 0, raw_h, start_h,
			yspec, stepped);
	}
}

void widget_connect_click_full(GtkWidget *widget, WidgetEventCb press,
			       WidgetEventCb release, WidgetCancelCb cancel, gpointer data)
{
	(void) cancel;
	(void) widget;
	(void) press;
	(void) release;
	(void) data;
}

void widget_connect_motion(GtkWidget *widget, WidgetEventCb cb, gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

void widget_connect_scroll(GtkWidget *widget, WidgetEventReturnCb cb, gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb cb, gpointer data)
{
	(void) widget;
	key_cb_saved = cb;
	key_cb_data = data;
}

gboolean cvr_test_send_key(guint keyval)
{
	WidgetEvent event;

	if (!key_cb_saved)
		return FALSE;
	memset(&event, 0, sizeof(event));
	event.type = WIDGET_EVENT_KEY;
	event.keyval = keyval;
	return key_cb_saved(NULL, &event, key_cb_data);
}

void cvr_test_key_reset(void)
{
	key_cb_saved = NULL;
	key_cb_data = NULL;
}

gboolean xmms_remote_is_playing(gint session)
{
	(void) session;
	return remote_playing;
}

gint xmms_remote_get_playlist_pos(gint session)
{
	(void) session;
	return remote_pos;
}

gint xmms_remote_get_playlist_length(gint session)
{
	(void) session;
	return remote_len;
}

gint xmms_remote_get_output_time(gint session)
{
	(void) session;
	return remote_pos_ms;
}

gchar *xmms_remote_get_playlist_file(gint session, gint pos)
{
	(void) session;
	(void) pos;
	return g_strdup(remote_file);
}

gchar *xmms_remote_get_playlist_title(gint session, gint pos)
{
	(void) session;
	(void) pos;
	return g_strdup("remote title");
}

gboolean xmms_remote_is_repeat(gint session)
{
	(void) session;
	return remote_repeat;
}

gboolean xmms_remote_is_shuffle(gint session)
{
	(void) session;
	return remote_shuffle;
}

void xmms_remote_play_pause(gint session)
{
	(void) session;
}

extern void __real_cvr_window_apply_default_size(CvrState *st);

void __wrap_cvr_window_apply_default_size(CvrState *st)
{
	GtkWidget *saved = st->window;

	st->window = NULL;
	__real_cvr_window_apply_default_size(st);
	st->window = saved;
	cvr_window_redraw(st);
}
