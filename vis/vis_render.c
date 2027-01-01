/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_app.h"

#include <string.h>

#include "libxmms/trace.h"
#include "frame_poll.h"
#include "vis_window.h"

#define POLL_GRACE_US (3 * G_TIME_SPAN_SECOND)

static gboolean first_frame_traced;

static void trace_first_frame(void)
{
	if (first_frame_traced)
		return;
	first_frame_traced = TRUE;
	xmms_trace_stage("vis.client.first-frame", NULL);
}

static void fill_client_frame(XmmsVisClientFrame *frame,
			      const XmmsCtrlVisFrame *wire, gboolean fresh)
{
	memset(frame, 0, sizeof (*frame));
	frame->wants = wire->wants;
	frame->pcm_channels = wire->pcm_channels;
	frame->freq_channels = wire->freq_channels;
	frame->flags = wire->flags;
	if (!fresh && (frame->flags & XMMS_VIS_CLIENT_FRAME_VALID))
		frame->flags |= XMMS_VIS_CLIENT_FRAME_STALE;
	frame->pcm[0] = wire->pcm[0];
	frame->pcm[1] = wire->pcm[1];
	frame->freq[0] = wire->freq[0];
	frame->freq[1] = wire->freq[1];
	frame->pcm_samples = XMMS_VIS_CLIENT_PCM_SAMPLES;
	frame->freq_bins = XMMS_VIS_CLIENT_FREQ_BINS;
}

static void deliver_frame(VisApp *app, const XmmsVisClientFrame *frame)
{
	if (!(frame->flags & XMMS_VIS_CLIENT_FRAME_VALID))
		vis_window_clear(app->window);
	vis_host_plugin_render(app->plugin, frame);
	trace_first_frame();
}

gboolean vis_render_gl(gpointer data)
{
	VisApp *app = data;
	XmmsCtrlVisFrame wire;
	XmmsVisClientFrame frame;
	static gboolean first_gl_traced;
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	gboolean fresh = FALSE;

	if (!g_atomic_int_get(&app->visible))
		return TRUE;
	if (app->has_ready)
	{
		wire = app->ready;
		app->has_ready = FALSE;
		app->last = wire;
		app->has_last = TRUE;
		fresh = TRUE;
	}
	else if (app->has_last)
		wire = app->last;
	else
		memset(&wire, 0, sizeof (wire));
	fill_client_frame(&frame, &wire, fresh);
	if (!app->gl_direct)
	{
		deliver_frame(app, &frame);
		return FALSE;
	}
	vis_host_plugin_render_gl(app->plugin, &frame);
	/* The first pass includes the plugin's shader load; the
	 * sustained per-pass cost is a separate stage. */
	if (first_gl_traced)
		xmms_trace_stage_waited("vis.gl.frame", started);
	else
	{
		first_gl_traced = TRUE;
		xmms_trace_stage_waited("vis.gl.first", started);
	}
	trace_first_frame();
	return TRUE;
}

static gboolean wait_while_hidden(VisApp *app)
{
	gboolean stop;

	g_mutex_lock(&app->present_lock);
	while (!g_atomic_int_get(&app->poller_stop) &&
	       !g_atomic_int_get(&app->visible))
		g_cond_wait(&app->present_cond, &app->present_lock);
	stop = g_atomic_int_get(&app->poller_stop);
	g_mutex_unlock(&app->present_lock);
	return stop;
}

gpointer vis_render_poller_thread(gpointer data)
{
	VisApp *app = data;
	const XmmsVisClient *info = vis_host_plugin_info(app->plugin);
	gint64 last_success = g_get_monotonic_time();
	XmmsCtrlVisRequest request = { info->wants, info->pcm_channels,
				       info->freq_channels, 0 };
	VisFrameStream *stream;
	gboolean legacy = FALSE;

	if (info->size >= G_STRUCT_OFFSET(XmmsVisClient, title_changed) +
			  sizeof (info->title_changed) && info->title_changed)
		request.title_revision = 1;
	stream = vis_frame_stream_new(app->session_id, &request,
				      app->refresh_ms);
	if (!stream)
		legacy = TRUE;

	while (!g_atomic_int_get(&app->poller_stop))
	{
		XmmsCtrlVisFrame wire;
		gchar *changed = NULL;
		gboolean ok;

		if (!g_atomic_int_get(&app->visible))
		{
			if (stream)
			{
				vis_frame_stream_free(stream);
				stream = NULL;
			}
			if (wait_while_hidden(app))
				break;
			last_success = g_get_monotonic_time();
			if (!legacy)
			{
				stream = vis_frame_stream_new(
					app->session_id, &request,
					app->refresh_ms);
				if (!stream)
					legacy = TRUE;
			}
			continue;
		}
		if (!legacy && stream)
		{
			VisFrameStreamEvent event;
			gboolean got = vis_frame_stream_next(stream, &event, 50);

			if (got && (event.kind == VIS_FRAME_STREAM_LEGACY ||
				    event.kind == VIS_FRAME_STREAM_UNSUPPORTED))
			{
				legacy = TRUE;
				vis_frame_stream_free(stream);
				stream = NULL;
				continue;
			}
			if (got && event.kind == VIS_FRAME_STREAM_FRAME)
			{
				gboolean replaced;

				last_success = g_get_monotonic_time();
				if (event.has_title)
					request.title_revision =
						event.title_revision;
				g_mutex_lock(&app->lock);
				replaced = app->has_pending;
				app->pending = event.frame;
				if (event.has_title)
				{
					g_free(app->pending_title);
					app->pending_title =
						g_strdup(event.title);
				}
				app->has_pending = TRUE;
				g_mutex_unlock(&app->lock);
				if (replaced)
					xmms_trace_stage("vis.replaced", NULL);
				continue;
			}
			if (!got)
			{
				if (!vis_frame_stream_is_connected(stream))
					g_usleep((gulong) MIN(app->refresh_ms, 50) *
						 1000);
				else
					last_success = g_get_monotonic_time();
				if (g_get_monotonic_time() - last_success >
				    POLL_GRACE_US)
				{
					g_atomic_int_set(&app->core_lost, TRUE);
					break;
				}
			}
			continue;
		}
		ok = vis_frame_poll_title(app->session_id, &request, &wire,
					  &changed);
		if (!ok)
			xmms_trace_stage("vis.poll-failed", NULL);
		if (ok)
		{
			last_success = g_get_monotonic_time();
			g_mutex_lock(&app->lock);
			gboolean replaced = app->has_pending;
			app->pending = wire;
			if (changed)
			{
				g_free(app->pending_title);
				app->pending_title = changed;
			}
			app->has_pending = TRUE;
			g_mutex_unlock(&app->lock);
			if (replaced)
				xmms_trace_stage("vis.replaced", NULL);
		}
		else if (g_get_monotonic_time() - last_success > POLL_GRACE_US)
		{
			g_atomic_int_set(&app->core_lost, TRUE);
			break;
		}
		g_usleep((gulong) app->refresh_ms * 1000);
	}
	if (stream)
		vis_frame_stream_free(stream);
	return NULL;
}

gboolean vis_render_frame(GtkWidget *widget, GdkFrameClock *clock,
			  gpointer data)
{
	VisApp *app = data;
	XmmsCtrlVisFrame wire;
	XmmsVisClientFrame frame;
	gboolean has_frame;
	gint64 frame_time;
	gint64 start;
	gint64 acquired;
	g_autofree gchar *title = NULL;

	if (xmms_trace_enabled())
		vis_window_trace_size(app->window);
	(void) widget;
	if (g_atomic_int_get(&app->core_lost))
	{
		app->tick_id = 0;
		xmms_trace_stage("vis.client.exit", "reason=core-lost");
		g_main_loop_quit(app->loop);
		return G_SOURCE_REMOVE;
	}
	if (!g_atomic_int_get(&app->visible))
	{
		app->last_clock_time = 0;
		return G_SOURCE_CONTINUE;
	}
	frame_time = gdk_frame_clock_get_frame_time(clock);
	if (app->last_clock_time && frame_time > app->last_clock_time)
		app->presentation_time += frame_time - app->last_clock_time;
	app->last_clock_time = frame_time;
	start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	g_mutex_lock(&app->lock);
	acquired = start ? g_get_monotonic_time() : 0;
	has_frame = app->has_pending;
	if (has_frame)
	{
		wire = app->pending;
		title = g_steal_pointer(&app->pending_title);
		app->has_pending = FALSE;
	}
	g_mutex_unlock(&app->lock);
	if (start)
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "depth=%d waited_us=%" G_GINT64_FORMAT,
			   has_frame, acquired - start);
		xmms_trace_stage("vis.pending-lock", detail);
	}
	if (has_frame)
	{
		xmms_trace_stage("vis.client.dispatch", NULL);
		if (title)
		{
			vis_host_plugin_info(app->plugin)->title_changed(title);
			xmms_trace_stage("vis.title-changed", NULL);
		}
	}
	if (app->gl_mode)
	{
		if (has_frame)
		{
			app->ready = wire;
			app->has_ready = TRUE;
		}
		vis_window_request_render(app->window);
	}
	else
	{
		if (has_frame)
		{
			app->last = wire;
			app->has_last = TRUE;
			fill_client_frame(&frame, &wire, TRUE);
		}
		else if (app->has_last)
			fill_client_frame(&frame, &app->last, FALSE);
		else
		{
			memset(&wire, 0, sizeof (wire));
			fill_client_frame(&frame, &wire, TRUE);
		}
		deliver_frame(app, &frame);
	}
	return G_SOURCE_CONTINUE;
}

gint64 vis_render_frame_time(gpointer data)
{
	VisApp *app = data;

	return app ? app->presentation_time : 0;
}

void vis_render_visibility_changed(gpointer data, gboolean mapped)
{
	VisApp *app = data;

	g_mutex_lock(&app->present_lock);
	g_atomic_int_set(&app->visible, mapped);
	app->last_clock_time = 0;
	g_cond_broadcast(&app->present_cond);
	g_mutex_unlock(&app->present_lock);
}

void vis_render_stop_poller(VisApp *app)
{
	if (!app->poller)
		return;
	g_mutex_lock(&app->present_lock);
	g_atomic_int_set(&app->poller_stop, TRUE);
	g_cond_broadcast(&app->present_cond);
	g_mutex_unlock(&app->present_lock);
	g_thread_join(app->poller);
	app->poller = NULL;
}
