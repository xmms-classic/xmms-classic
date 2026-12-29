#ifndef CVR_CACHE_H
#define CVR_CACHE_H

#include "cvr_draw.h"
#include "cvr_ui.h"

#include <gio/gio.h>

#define CVR_THUMB_CACHE_MAX 128
#define CVR_THUMB_SOURCE_MAX 64
#define CVR_THUMB_SOURCE_EDGE 64
#define CVR_MANAGER_THUMB 48

GdkPixbuf *cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height);
void cvr_thumb_cache_invalidate(CvrState *st);
GdkPixbuf *cvr_cache_lyrics_icon(CvrState *st, gboolean lyrics_visible, gdouble phys_scale);
void cvr_lyrics_icon_cache_clear(CvrState *st);
void cvr_chrome_cache_clear(CvrState *st);
void cvr_cache_chrome_paint(CvrState *st, cairo_t *cr, gint width, gint height,
			    const CvrLayout *l, const GdkRGBA *bg);

typedef void (*CvrLoadTestHook)(guint64 generation, gpointer data);
void cvr_load_submit_track(CvrState *st);
void cvr_load_submit_covers(CvrState *st, gboolean reload_lyrics);
void cvr_load_submit_cover(CvrState *st);
void cvr_load_submit_lyrics(CvrState *st);
void cvr_load_free(CvrState *st);
void cvr_load_wait(CvrState *st);
void cvr_load_set_test_hook(CvrLoadTestHook hook, gpointer data);

#endif
