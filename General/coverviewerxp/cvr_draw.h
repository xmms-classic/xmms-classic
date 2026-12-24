#ifndef CVR_DRAW_H
#define CVR_DRAW_H

#include "cvr_ui.h"

/* Frame band geometry from the original coview_load_skin. */
#define CVR_FRAME_TOP 18
#define CVR_FRAME_LEFT 11
#define CVR_FRAME_RIGHT 19
#define CVR_FRAME_BOTTOM 37

#define CVR_TITLE_H 22

typedef enum
{
	CVR_HIT_NONE,
	CVR_HIT_PREV,
	CVR_HIT_PLAY,
	CVR_HIT_PAUSE,
	CVR_HIT_STOP,
	CVR_HIT_NEXT,
	CVR_HIT_LYRICS,
	CVR_HIT_INDEX,
	CVR_HIT_EJECT,
	CVR_HIT_SHUFFLE,
	CVR_HIT_REPEAT,
	CVR_HIT_MAXIMIZE,
	CVR_HIT_RESTORE,
	CVR_HIT_CLOSE,
	CVR_HIT_RESIZE
} CvrHitKind;

typedef struct
{
	CvrHitKind kind;
	guint index;
} CvrHit;

typedef struct
{
	gint frame_top;
	gint frame_left;
	gint frame_right;
	gint frame_bottom;
	gint title_h;
	gint body_y;
	gint body_h;
	gint buttons_y;
	gint buttons_h;
	gint index_y;
	gint index_h;
	gint lyrics_x;
	gint lyrics_w;
	gint cover_x;
	gint cover_y;
	gint cover_w;
	gint cover_h;
	GdkRectangle buttons[5];
	GdkRectangle lyrics_icon;
	gboolean controls;
	GdkRectangle transport;
	GdkRectangle eject;
	GdkRectangle shuffle;
	GdkRectangle repeat;
	guint index_start;
	guint index_count;
	GdkRectangle index_rects[16];
} CvrLayout;

void cvr_layout_compute(CvrState *st, gint width, gint height,
			CvrLayout *layout);
void cvr_draw_paint(CvrState *st, cairo_t *cr, gint width, gint height);
void cvr_draw_paint_chrome(CvrState *st, cairo_t *cr, gint width, gint height);
void cvr_draw_paint_interior(CvrState *st, cairo_t *cr, gint width,
			     gint height, gdouble phys_scale);
void cvr_cover_physical_size(CvrState *st, gint width, gint height,
			     gdouble phys_scale, gint *pw, gint *ph);
CvrHit cvr_draw_hit(CvrState *st, gdouble x, gdouble y, gint width,
		    gint height);
void cvr_draw_theme(CvrState *st, gboolean *skinned, GdkRGBA *bg,
		    GdkRGBA *panel, GdkRGBA *fg, GdkRGBA *hi);
#endif
