#ifndef XMMS_WORK_H
#define XMMS_WORK_H

#include <gio/gio.h>
#include <gtk/gtk.h>

#define XMMS_WORK_MAX_ACTIVE 2
#define XMMS_WORK_MAX_QUEUED 8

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
#endif
