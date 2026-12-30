#ifndef WMXMMS_DOCK_H
#define WMXMMS_DOCK_H
#include "libxmms/trace_input.h"
typedef struct WmxAsyncClient WmxAsyncClient;
extern WmxAsyncClient *wmx_client;
typedef struct
{
	int x, y, width, height, pressed_x, pressed_y, normal_x, normal_y;
	gboolean focus, pressed;
	void (*callback) (void);
}
Button;

#define NUM_BUTTONS 6

extern GList *button_list;

#define VOLSLIDER_X		11
#define VOLSLIDER_Y		12
#define	VOLSLIDER_WIDTH		6
#define	VOLSLIDER_HEIGHT	40

#define SEEKSLIDER_X		21
#define SEEKSLIDER_Y		16
#define SEEKSLIDER_WIDTH	30
#define SEEKSLIDER_HEIGHT	7
#define SEEKSLIDER_KNOB_WIDTH	3
#define SEEKSLIDER_MAX		(SEEKSLIDER_WIDTH - SEEKSLIDER_KNOB_WIDTH)

extern Button buttons[];
extern gboolean volslider_dragging, seekslider_visible, seekslider_dragging;
extern int volslider_pos, seekslider_pos, xmms_session;
extern GtkWidget *window, *window_area, *icon_area;
extern GdkPixbuf *pixmap, *launch_pixmap;
extern gboolean xmms_running, single_click, song_title;
extern char *xmms_cmd;
void update_tooltip_snapshot(gint pos, const gchar *title);
void redraw_window(void);
void setup_window(GtkWidget *win);
gboolean drag_data_received(GtkDropTarget *, const GValue *, gdouble, gdouble, gpointer);
#endif
