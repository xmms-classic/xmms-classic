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
gint64 xmms_trace_span_begin(const gchar *stage, const gchar *detail);
void xmms_trace_span_end(const gchar *stage, gint64 started);
void xmms_trace_span_end_waited(const gchar *stage, gint64 waited_us);
const gchar *xmms_trace_stall_class(gint64 waited_us);

typedef struct
{
	const gchar *stage;
	gint64 started;
} XmmsTraceSpan;

static inline void xmms_trace_finish(XmmsTraceSpan *span)
{
	if (span->started)
		xmms_trace_span_end(span->stage, span->started);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(XmmsTraceSpan, xmms_trace_finish)
#define XMMS_TRACE_CALLBACK(name) \
	g_auto(XmmsTraceSpan) trace_span = { name, xmms_trace_span_begin(name, NULL) }

#define XMMS_TRACE_WAIT(name, statement) \
	do { \
		gint64 wait_start = xmms_trace_enabled() ? g_get_monotonic_time() : 0; \
		statement; \
		if (wait_start) \
			xmms_trace_stage_waited(name, wait_start); \
	} while (0)

G_END_DECLS

#endif
