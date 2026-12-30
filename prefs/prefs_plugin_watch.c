/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "prefs_plugin_watch.h"

#include <string.h>

#define WATCH_POLL_MS 100
#define WATCH_DISPATCH_CAPACITY 16

typedef struct
{
	PrefsPluginWatchModeFunc mode_cb;
	PrefsPluginWatchStateFunc state_cb;
	gpointer data;
	gboolean has_state;
	gboolean subscribed;
	gboolean resync;
	XmmsCtrlPluginStateSnapshot state;
}
WatchDispatch;

struct PrefsPluginWatch
{
	gint session;
	GMainContext *context;
	PrefsPluginWatchStateFunc state_cb;
	PrefsPluginWatchModeFunc mode_cb;
	gpointer data;
	GThread *thread;
	gint stop;
	GMutex lock;
	WatchDispatch queue[WATCH_DISPATCH_CAPACITY];
	guint head;
	guint count;
	guint dispatch_source_id;
};

static void dispatch_clear(WatchDispatch *dispatch)
{
	if (dispatch->has_state)
		xmms_ctrl_plugin_state_clear(&dispatch->state);
	memset(dispatch, 0, sizeof (*dispatch));
}

static gboolean dispatch_ready(gpointer user_data)
{
	PrefsPluginWatch *watch = user_data;
	WatchDispatch dispatch;
	gboolean more;

	g_mutex_lock(&watch->lock);
	if (watch->count == 0)
	{
		watch->dispatch_source_id = 0;
		g_mutex_unlock(&watch->lock);
		return G_SOURCE_REMOVE;
	}
	dispatch = watch->queue[watch->head];
	watch->head = (watch->head + 1) % WATCH_DISPATCH_CAPACITY;
	watch->count--;
	more = watch->count > 0;
	if (!more)
		watch->dispatch_source_id = 0;
	g_mutex_unlock(&watch->lock);

	if (dispatch.has_state)
	{
		if (dispatch.state_cb)
			dispatch.state_cb(&dispatch.state, dispatch.resync,
					  dispatch.data);
		xmms_ctrl_plugin_state_clear(&dispatch.state);
	}
	else if (dispatch.mode_cb)
		dispatch.mode_cb(dispatch.subscribed, dispatch.data);
	return more ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

static void schedule_dispatch_locked(PrefsPluginWatch *watch)
{
	GSource *source;

	if (watch->dispatch_source_id)
		return;
	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT_IDLE);
	g_source_set_callback(source, dispatch_ready, watch, NULL);
	watch->dispatch_source_id = g_source_attach(source, watch->context);
	g_source_unref(source);
}

static void drop_dispatch_locked(PrefsPluginWatch *watch, guint index)
{
	guint i;

	dispatch_clear(&watch->queue[(watch->head + index) %
				     WATCH_DISPATCH_CAPACITY]);
	for (i = index; i + 1 < watch->count; i++)
		watch->queue[(watch->head + i) % WATCH_DISPATCH_CAPACITY] =
			watch->queue[(watch->head + i + 1) %
				     WATCH_DISPATCH_CAPACITY];
	watch->count--;
}

static WatchDispatch *reserve_dispatch_locked(PrefsPluginWatch *watch)
{
	if (watch->count == WATCH_DISPATCH_CAPACITY)
	{
		guint drop = 0;
		guint i;

		for (i = 0; i < watch->count; i++)
		{
			if (watch->queue[(watch->head + i) %
					 WATCH_DISPATCH_CAPACITY].has_state)
			{
				drop = i;
				break;
			}
		}
		drop_dispatch_locked(watch, drop);
	}
	return &watch->queue[(watch->head + watch->count++) %
			     WATCH_DISPATCH_CAPACITY];
}

static void post_mode(PrefsPluginWatch *watch, gboolean subscribed)
{
	WatchDispatch *dispatch;

	g_mutex_lock(&watch->lock);
	dispatch = reserve_dispatch_locked(watch);
	memset(dispatch, 0, sizeof (*dispatch));
	dispatch->mode_cb = watch->mode_cb;
	dispatch->data = watch->data;
	dispatch->subscribed = subscribed;
	schedule_dispatch_locked(watch);
	g_mutex_unlock(&watch->lock);
}

static void post_state(PrefsPluginWatch *watch,
		       XmmsCtrlPluginStateSnapshot *state, gboolean resync)
{
	WatchDispatch *dispatch;

	g_mutex_lock(&watch->lock);
	dispatch = reserve_dispatch_locked(watch);
	memset(dispatch, 0, sizeof (*dispatch));
	dispatch->state_cb = watch->state_cb;
	dispatch->data = watch->data;
	dispatch->has_state = TRUE;
	dispatch->resync = resync;
	dispatch->state = *state;
	memset(state, 0, sizeof (*state));
	schedule_dispatch_locked(watch);
	g_mutex_unlock(&watch->lock);
}

static gpointer watch_thread_main(gpointer user_data)
{
	PrefsPluginWatch *watch = user_data;
	XmmsCtrlSubscription *subscription = xmms_ctrl_subscription_new(
		watch->session, XMMS_CTRL_SUBSCRIBE_PLUGINS);
	gboolean announced = FALSE;

	if (!subscription)
	{
		post_mode(watch, FALSE);
		return NULL;
	}
	while (!g_atomic_int_get(&watch->stop))
	{
		XmmsCtrlSubscriptionEvent event;

		if (!xmms_ctrl_subscription_next(subscription, &event,
						 WATCH_POLL_MS))
			continue;
		switch (event.kind)
		{
		case XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT:
			if (!announced)
			{
				post_mode(watch, TRUE);
				announced = TRUE;
			}
			post_state(watch, &event.plugin, event.resync);
			break;
		case XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_STATE:
			if (!announced)
			{
				post_mode(watch, TRUE);
				announced = TRUE;
			}
			post_state(watch, &event.plugin, FALSE);
			break;
		case XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY:
		case XMMS_CTRL_SUBSCRIPTION_EVENT_UNSUPPORTED:
			post_mode(watch, FALSE);
			goto done;
		case XMMS_CTRL_SUBSCRIPTION_EVENT_SHUTDOWN:
			goto done;
		default:
			break;
		}
		xmms_ctrl_subscription_event_clear(&event);
	}
done:
	xmms_ctrl_subscription_free(subscription);
	return NULL;
}

PrefsPluginWatch *prefs_plugin_watch_new(
	gint session, PrefsPluginWatchStateFunc state,
	PrefsPluginWatchModeFunc mode, gpointer data)
{
	PrefsPluginWatch *watch;

	if (session < 0 || !state)
		return NULL;
	watch = g_new0(PrefsPluginWatch, 1);
	watch->session = session;
	watch->context = g_main_context_ref_thread_default();
	watch->state_cb = state;
	watch->mode_cb = mode;
	watch->data = data;
	g_mutex_init(&watch->lock);
	watch->thread = g_thread_new("prefs-plugin-watch",
				     watch_thread_main, watch);
	return watch;
}

void prefs_plugin_watch_free(PrefsPluginWatch *watch)
{
	if (!watch)
		return;
	g_atomic_int_set(&watch->stop, 1);
	if (watch->thread)
		g_thread_join(watch->thread);
	if (watch->dispatch_source_id)
	{
		g_source_remove(watch->dispatch_source_id);
		watch->dispatch_source_id = 0;
	}
	for (guint i = 0; i < watch->count; i++)
		dispatch_clear(&watch->queue[(watch->head + i) %
					     WATCH_DISPATCH_CAPACITY]);
	g_mutex_clear(&watch->lock);
	g_main_context_unref(watch->context);
	g_free(watch);
}
