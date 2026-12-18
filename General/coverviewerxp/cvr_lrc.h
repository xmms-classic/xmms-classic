#ifndef CVR_LRC_H
#define CVR_LRC_H

#include <glib.h>

typedef struct
{
	gint64 time_ms;
	guint order;
	gchar *text;
} CvrLrcLine;

typedef struct
{
	GPtrArray *lines;
	gboolean timed;
	gint offset_ms;
	GHashTable *tags;
} CvrLrc;

CvrLrc *cvr_lrc_parse(const gchar *text);
CvrLrc *cvr_lrc_parse_file(const gchar *path);
void cvr_lrc_free(CvrLrc *lrc);
gint cvr_lrc_active_line(const CvrLrc *lrc, gint64 position_ms);

#endif
