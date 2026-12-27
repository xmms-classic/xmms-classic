#ifndef XMMS_WORK_H
#define XMMS_WORK_H

#include <gio/gio.h>
#include <gtk/gtk.h>

#define XMMS_WORK_MAX_ACTIVE 2
#define XMMS_WORK_MAX_QUEUED 8
#define XMMS_WORK_BUDGET_US (8 * G_TIME_SPAN_MILLISECOND)
#define XMMS_WORK_SLOW_US (8 * G_TIME_SPAN_MILLISECOND)

typedef struct XmmsWork XmmsWork;
typedef struct XmmsWorkTask XmmsWorkTask;

typedef gpointer (*XmmsWorkFunc)(gpointer data, GCancellable *cancel);
typedef void (*XmmsWorkDone)(gpointer result, gpointer data);
typedef void (*XmmsWorkResultFree)(gpointer result);

XmmsWork *xmms_work_new(GMainContext *context);
void xmms_work_close(XmmsWork *work);
void xmms_work_free(XmmsWork *work);
gboolean xmms_work_is_closed(XmmsWork *work);
gboolean xmms_work_submit(XmmsWork *work, const gchar *name,
			  XmmsWorkFunc run,
			  gpointer run_data, GDestroyNotify run_data_free,
			  XmmsWorkResultFree result_free,
			  XmmsWorkDone done, gpointer done_data,
			  GDestroyNotify done_free,
			  GCancellable *cancel);
guint xmms_work_active(XmmsWork *work);
guint xmms_work_queued(XmmsWork *work);
void xmms_work_shutdown_all(void);

void xmms_work_track_window(GtkWidget *window);
void xmms_work_untrack_window(GtkWidget *window);

gint64 xmms_work_callback_begin(const gchar *name);
void xmms_work_callback_end(const gchar *name, gint64 started);
const gchar *xmms_work_slow_class(gint64 waited_us);

typedef struct
{
	const gchar *name;
	gint64 started;
} XmmsWorkSpan;

static inline void xmms_work_span_clear(XmmsWorkSpan *span)
{
	xmms_work_callback_end(span->name, span->started);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(XmmsWorkSpan, xmms_work_span_clear)
#define XMMS_WORK_TRACE_CALLBACK(name) \
	g_auto(XmmsWorkSpan) work_span = { name, xmms_work_callback_begin(name) }

#endif
