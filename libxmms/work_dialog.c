#include "work.h"
#include "work_internal.h"

typedef struct
{
	GtkWidget *window;
} TrackedWindow;

static GMutex window_lock;
static GList *tracked_windows;

static void tracked_window_destroyed(GtkWidget *widget, gpointer data)
{
	TrackedWindow *tracked = data;
	GList *node;

	(void) widget;
	g_mutex_lock(&window_lock);
	for (node = tracked_windows; node; node = node->next)
	{
		if (node->data == tracked)
		{
			tracked_windows = g_list_delete_link(tracked_windows,
							     node);
			break;
		}
	}
	g_mutex_unlock(&window_lock);
	g_free(tracked);
}

void xmms_work_track_window(GtkWidget *window)
{
	TrackedWindow *tracked;
	GList *node;

	if (!window)
		return;
	g_mutex_lock(&window_lock);
	for (node = tracked_windows; node; node = node->next)
	{
		if (((TrackedWindow *) node->data)->window == window)
		{
			g_mutex_unlock(&window_lock);
			return;
		}
	}
	g_mutex_unlock(&window_lock);
	tracked = g_new0(TrackedWindow, 1);
	tracked->window = window;
	g_signal_connect(window, "destroy",
			 G_CALLBACK(tracked_window_destroyed), tracked);
	g_mutex_lock(&window_lock);
	tracked_windows = g_list_prepend(tracked_windows, tracked);
	g_mutex_unlock(&window_lock);
}

void xmms_work_untrack_window(GtkWidget *window)
{
	GList *node;
	TrackedWindow *found = NULL;

	g_mutex_lock(&window_lock);
	for (node = tracked_windows; node; node = node->next)
	{
		TrackedWindow *tracked = node->data;

		if (tracked->window == window)
		{
			tracked_windows = g_list_delete_link(tracked_windows,
							     node);
			found = tracked;
			break;
		}
	}
	g_mutex_unlock(&window_lock);
	if (found)
	{
		g_signal_handlers_disconnect_by_func(window,
			G_CALLBACK(tracked_window_destroyed), found);
		g_free(found);
	}
}

void xmms_work_shutdown_windows(void)
{
	GList *windows;
	GList *node;

	g_mutex_lock(&window_lock);
	windows = tracked_windows;
	tracked_windows = NULL;
	g_mutex_unlock(&window_lock);
	for (node = windows; node; node = node->next)
	{
		TrackedWindow *tracked = node->data;

		g_signal_handlers_disconnect_by_func(tracked->window,
			G_CALLBACK(tracked_window_destroyed), tracked);
		if (GTK_IS_WINDOW(tracked->window))
			gtk_window_destroy(GTK_WINDOW(tracked->window));
		g_free(tracked);
	}
	g_list_free(windows);
}
