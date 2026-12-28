#ifndef XMMS_WORK_TEST_SUPPORT_H
#define XMMS_WORK_TEST_SUPPORT_H

#include <glib.h>

#include "libxmms/work.h"

typedef struct
{
	gint ran;
}
XmmsWorkTestMarker;

static inline gpointer xmms_work_test_marker_run(gpointer data,
						 GCancellable *cancel)
{
	XmmsWorkTestMarker *marker = data;

	(void) cancel;
	g_atomic_int_set(&marker->ran, TRUE);
	return NULL;
}

static inline gboolean xmms_work_test_marker_ran(gpointer data)
{
	return g_atomic_int_get(&((XmmsWorkTestMarker *) data)->ran) != 0;
}

static inline gboolean xmms_work_test_marker_wait(XmmsWorkTestMarker *marker,
						  gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		if (xmms_work_test_marker_ran(marker))
			return TRUE;
		g_usleep(2000);
	}
	return xmms_work_test_marker_ran(marker);
}

#endif
