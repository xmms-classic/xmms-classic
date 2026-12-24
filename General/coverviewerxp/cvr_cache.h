#ifndef CVR_CACHE_H
#define CVR_CACHE_H

#include "cvr_ui.h"

#define CVR_THUMB_CACHE_MAX 128

GdkPixbuf *cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height);
void cvr_thumb_cache_invalidate(CvrState *st);
GdkPixbuf *cvr_cache_lyrics_icon(CvrState *st, gboolean lyrics_visible, gdouble phys_scale);
void cvr_lyrics_icon_cache_clear(CvrState *st);

#endif
