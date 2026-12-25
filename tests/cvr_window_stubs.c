#include <gtk/gtk.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_work.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/dock.h"
#include "libxmms/xmmsctrl.h"

GList *dock_window_list;
GtkWidget *mainwin;
SkinnedWindow *main_sw;

void skinnedwin_raise(SkinnedWindow *window)
{
	(void) window;
}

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

void dock_set_uposition(GtkWidget *widget, gint x, gint y)
{
	(void) widget;
	(void) x;
	(void) y;
}

GList *dock_add_window(GList *window_list, GtkWidget *window)
{
	return window_list;
}

GList *dock_remove_window(GList *window_list, GtkWidget *window)
{
	return g_list_remove(window_list, window);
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
	(void) cb;
	(void) data;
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
