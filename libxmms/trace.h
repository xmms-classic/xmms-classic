#ifndef XMMS_TRACE_H
#define XMMS_TRACE_H

#include <glib.h>

G_BEGIN_DECLS

gboolean xmms_trace_enabled(void);
const gchar *xmms_trace_correlation(void);
void xmms_trace_set_correlation(gchar *correlation);
const gchar *xmms_trace_file(void);
gchar *xmms_trace_new_correlation(void);
void xmms_trace_stage(const gchar *stage, const gchar *detail);
void xmms_trace_stage_waited(const gchar *stage, gint64 started);

G_END_DECLS

#endif
