#include <gtk/gtk.h>
#include <glib-unix.h>
#include <locale.h>
#include <signal.h>
#include <string.h>

#include "config.h"
#include "i18n.h"
#include "libxmms/visclient.h"
#include "libxmms/trace.h"
#include "gtktheme.h"
#include "libxmms/xmms_paths.h"
#include "libxmms/xmmsctrl.h"
#include "frame_poll.h"
#include "vis_host.h"
#include "vis_window.h"
#include "vis_window_icon.h"

#define POLL_GRACE_US (3 * G_TIME_SPAN_SECOND)

static gboolean first_frame_traced;


static void trace_first_frame(void)
{
	if (first_frame_traced)
		return;
	first_frame_traced = TRUE;
	xmms_trace_stage("vis.client.first-frame", NULL);
}

typedef struct
{
	VisHostPlugin *plugin;
	XmmsVisClientHost host;
	gchar *pending_title;
	VisWindow *window;
	GMainLoop *loop;
	guint tick_id;
	guint refresh_ms;
	GThread *poller;
	GMutex lock;
	XmmsCtrlVisFrame pending;
	gboolean has_pending;
	gint poller_stop;
	gint core_lost;
	gboolean initialized;
	XmmsCtrlVisFrame ready;
	gboolean has_ready;
	XmmsCtrlVisFrame last;
	gboolean has_last;
	gboolean gl_mode;
	gboolean gl_direct;
}
VisApp;

static gint session_id = 0;
static gint interval_ms = 0;
static gchar *plugin_path = NULL;
static gboolean action_configure = FALSE;
static gboolean action_about = FALSE;

static gboolean present_requested(gpointer data)
{
	VisApp *app = data;

	if (app && app->window)
		vis_window_present(app->window);
	return G_SOURCE_CONTINUE;
}

static void fill_client_frame(XmmsVisClientFrame *frame,
			      const XmmsCtrlVisFrame *wire)
{
	memset(frame, 0, sizeof (*frame));
	frame->wants = wire->wants;
	frame->pcm_channels = wire->pcm_channels;
	frame->freq_channels = wire->freq_channels;
	frame->flags = wire->flags;
	frame->pcm[0] = wire->pcm[0];
	frame->pcm[1] = wire->pcm[1];
	frame->freq[0] = wire->freq[0];
	frame->freq[1] = wire->freq[1];
	frame->pcm_samples = XMMS_VIS_CLIENT_PCM_SAMPLES;
	frame->freq_bins = XMMS_VIS_CLIENT_FREQ_BINS;
}

static void deliver_frame(VisApp *app, const XmmsCtrlVisFrame *wire)
{
	XmmsVisClientFrame frame;

	fill_client_frame(&frame, wire);
	if (!(frame.flags & XMMS_VIS_CLIENT_FRAME_VALID))
		vis_window_clear(app->window);
	vis_host_plugin_render(app->plugin, &frame);
	trace_first_frame();
}

static gboolean gl_paint(gpointer data)
{
	VisApp *app = data;
	XmmsCtrlVisFrame wire;
	static gboolean first_gl_traced;
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	gboolean have_frame = FALSE;

	if (app->has_ready)
	{
		wire = app->ready;
		app->has_ready = FALSE;
		app->last = wire;
		app->has_last = TRUE;
		have_frame = TRUE;
	}
	if (app->gl_direct)
	{
		XmmsVisClientFrame frame;

		if (!have_frame)
		{
			if (app->has_last)
				wire = app->last;
			else
				memset(&wire, 0, sizeof (wire));
		}
		fill_client_frame(&frame, &wire);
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
	if (have_frame)
		deliver_frame(app, &wire);
	return FALSE;
}

static gpointer poller_thread(gpointer data)
{
	VisApp *app = data;
	const XmmsVisClient *info = vis_host_plugin_info(app->plugin);
	gint64 last_success = g_get_monotonic_time();
	XmmsCtrlVisRequest request = { info->wants, info->pcm_channels,
				       info->freq_channels, 0 };

	if (info->size >= G_STRUCT_OFFSET(XmmsVisClient, title_changed) +
			  sizeof (info->title_changed) && info->title_changed)
		request.title_revision = 1;

	while (!g_atomic_int_get(&app->poller_stop))
	{
		XmmsCtrlVisFrame wire;
		gchar *changed = NULL;

		gboolean ok = vis_frame_poll_title(session_id, &request, &wire, &changed);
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
	return NULL;
}

static gboolean render_frame(GtkWidget *widget, GdkFrameClock *clock,
			     gpointer data)
{
	VisApp *app = data;
	XmmsCtrlVisFrame wire;
	gboolean has_frame;
	g_autofree gchar *title = NULL;

	if (xmms_trace_enabled())
		vis_window_trace_size(app->window);
	(void) clock;
	if (g_atomic_int_get(&app->core_lost))
	{
		app->tick_id = 0;
		xmms_trace_stage("vis.client.exit", "reason=core-lost");
		g_main_loop_quit(app->loop);
		return G_SOURCE_REMOVE;
	}
	gint64 start = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	g_mutex_lock(&app->lock);
	gint64 acquired = start ? g_get_monotonic_time() : 0;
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

		g_snprintf(detail, sizeof (detail), "depth=%d waited_us=%" G_GINT64_FORMAT,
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
		if (app->gl_mode)
		{
			app->ready = wire;
			app->has_ready = TRUE;
			vis_window_request_render(app->window);
		}
		else
			deliver_frame(app, &wire);
	}
	return G_SOURCE_CONTINUE;
}

static void window_get_size(gpointer user_data, guint *width, guint *height)
{
	vis_window_get_size(user_data, width, height);
}

static gboolean window_make_gl_current(gpointer user_data)
{
	return vis_window_make_gl_current(user_data);
}

static void window_request_keep_awake(gpointer user_data, gboolean enabled)
{
	vis_window_request_keep_awake(user_data, enabled);
}

static gboolean start_plugin(VisApp *app)
{
	XmmsVisClientHost host;

	memset(&host, 0, sizeof (host));
	host.size = sizeof (host);
	host.abi_version = XMMS_VIS_CLIENT_ABI_VERSION;
	host.width = vis_window_width(app->window);
	host.height = vis_window_height(app->window);
	host.user_data = app->window;
	host.present_rgba = vis_window_present_rgba;
	host.get_size = window_get_size;
	host.gl_available = vis_window_has_gl(app->window);
	host.make_gl_current = window_make_gl_current;
	host.request_keep_awake = window_request_keep_awake;
	app->host = host;
	app->initialized = vis_host_plugin_init(app->plugin, &app->host);
	if (!app->initialized)
		return FALSE;
	app->gl_mode = host.gl_available;
	app->gl_direct = host.gl_available &&
			 vis_host_plugin_has_gl_render(app->plugin);
	if (app->gl_mode)
		vis_window_set_renderer(app->window, gl_paint, app);
	return TRUE;
}

static gboolean run_action_dialog(VisHostPlugin *plugin)
{
	const XmmsVisClient *info = vis_host_plugin_info(plugin);
	gboolean shown;

	if (action_configure)
		shown = xmms_vis_client_show_configure(info);
	else
		shown = xmms_vis_client_show_about(info);
	if (!shown)
	{
		g_printerr(_("The visualizer does not provide an %s dialog.\n"),
			   action_configure ? _("configure") : _("about"));
		return FALSE;
	}
	for (;;)
	{
		GList *windows = gtk_window_list_toplevels();

		if (!windows)
			break;
		g_list_free(windows);
		while (g_main_context_pending(NULL))
			g_main_context_iteration(NULL, FALSE);
		g_main_context_iteration(NULL, TRUE);
	}
	return TRUE;
}

static void cleanup(VisApp *app)
{
	if (app->tick_id)
	{
		vis_window_remove_tick(app->window, app->tick_id);
		app->tick_id = 0;
	}
	if (app->poller)
	{
		g_atomic_int_set(&app->poller_stop, TRUE);
		g_thread_join(app->poller);
		app->poller = NULL;
	}
	g_free(app->pending_title);
	if (app->initialized)
		vis_host_plugin_cleanup(app->plugin);
	if (app->window)
		vis_window_free(app->window);
	if (app->plugin)
		vis_host_plugin_close(app->plugin);
	g_mutex_clear(&app->lock);
}

int main(int argc, char **argv)
{
	VisApp app = { 0 };
	const XmmsVisClient *info;
	const gchar *app_id;
	const gchar *renderer;
	gint64 started;

	g_mutex_init(&app.lock);
	GOptionContext *context;
	GError *error = NULL;
	guint refresh_ms;
	GOptionEntry entries[] = {
		{ "session", 's', 0, G_OPTION_ARG_INT, &session_id,
		  "XMMS session id", "N" },
		{ "plugin", 'p', 0, G_OPTION_ARG_FILENAME, &plugin_path,
		  "Visualizer module to load", "PATH" },
		{ "interval", 'i', 0, G_OPTION_ARG_INT, &interval_ms,
		  "Poll interval in milliseconds", "MS" },
		{ "configure", 0, 0, G_OPTION_ARG_NONE, &action_configure,
		  "Show the configure dialog", NULL },
		{ "about", 0, 0, G_OPTION_ARG_NONE, &action_about,
		  "Show the about dialog", NULL },
		{ NULL, 0, 0, 0, NULL, NULL, NULL }
	};

	setlocale(LC_ALL, "");
	bindtextdomain(PACKAGE, XMMS_LOCALE_DIR);
	textdomain(PACKAGE);
	g_unix_signal_add(SIGUSR1, present_requested, &app);

	context = g_option_context_new(NULL);
	g_option_context_add_main_entries(context, entries, NULL);
	if (!g_option_context_parse(context, &argc, &argv, &error))
	{
		g_printerr("%s\n", error->message);
		g_error_free(error);
		g_option_context_free(context);
		return 1;
	}
	g_option_context_free(context);

	if (!plugin_path)
	{
		g_printerr(_("No visualizer module given; use --plugin.\n"));
		return 1;
	}
	if (action_configure && action_about)
	{
		g_printerr(_("Choose either --configure or --about.\n"));
		g_free(plugin_path);
		return 1;
	}

	if (!action_configure && !action_about &&
	    !xmms_remote_is_running(session_id))
	{
		g_printerr(_("XMMS is not running in session %d.\n"),
			   session_id);
		g_free(plugin_path);
		return 1;
	}

	app.plugin = vis_host_plugin_open(plugin_path, &error);
	if (!app.plugin)
	{
		g_printerr("%s\n", error->message);
		g_error_free(error);
		g_free(plugin_path);
		return 1;
	}
	info = vis_host_plugin_info(app.plugin);
	app_id = xmms_vis_client_app_id(info);
	if (!app_id || !*app_id)
		app_id = "xmms-vis";
	vis_window_icon_ensure_launcher(app_id, info->name, info->description,
					xmms_vis_client_icon_path(info));
	g_set_prgname(app_id);
	xmms_trace_stage("vis.client-start", NULL);

	/* The snap needs Cairo for menus, but it copies GL frames back to the CPU. */
	renderer = g_getenv("XMMS_VIS_GSK_RENDERER");
	if (!action_configure && !action_about && renderer && *renderer)
		g_setenv("GSK_RENDERER", renderer, TRUE);
	else if (!g_getenv("GSK_RENDERER"))
		g_setenv("GSK_RENDERER", "gl", TRUE);
	gdk_set_allowed_backends("wayland,x11");
	started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	if (!gtk_init_check())
	{
		g_printerr(_("Unable to open a display.\n"));
		vis_host_plugin_close(app.plugin);
		g_free(plugin_path);
		return 1;
	}
	xmms_trace_stage_waited("vis.client-gtk.end", started);

	gtktheme_install();

	if (action_configure || action_about)
	{
		gboolean ok;

		gtk_window_set_default_icon_name(app_id);
		ok = run_action_dialog(app.plugin);
		vis_host_plugin_close(app.plugin);
		g_free(plugin_path);
		return ok ? 0 : 1;
	}
	app.loop = g_main_loop_new(NULL, FALSE);
	started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	app.window = vis_window_new(app.loop, info->name, info->width,
				    info->height);
	vis_window_set_icon(app.window, app_id,
			    xmms_vis_client_icon_path(info));
	vis_window_show(app.window);
	xmms_trace_stage_waited("vis.client-window.end", started);
	started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	if (!start_plugin(&app))
	{
		g_printerr(_("The visualizer failed to start.\n"));
		cleanup(&app);
		g_main_loop_unref(app.loop);
		g_free(plugin_path);
		return 1;
	}
	xmms_trace_stage_waited("vis.client.plugin-init.end", started);

	refresh_ms = interval_ms ? (guint) interval_ms :
		     info->refresh_ms ? info->refresh_ms : 50;
	refresh_ms = CLAMP(refresh_ms, 10, 1000);
	app.refresh_ms = refresh_ms;
	if (xmms_trace_enabled())
	{
		gchar detail[64];
		const gchar *mode = app.gl_direct ? "direct-gl" :
				    app.gl_mode ? "texture-gl" : "fallback";

		g_snprintf(detail, sizeof (detail),
			   "mode=%s refresh_ms=%u", mode, refresh_ms);
		xmms_trace_stage("vis.client-renderer", detail);
	}
	app.poller = g_thread_new("xmms-vis-poll", poller_thread, &app);
	app.tick_id = vis_window_add_tick(app.window, render_frame, &app, NULL);
	g_main_loop_run(app.loop);
	if (!g_atomic_int_get(&app.core_lost))
		xmms_trace_stage("vis.client.exit", "reason=window-close");

	cleanup(&app);
	g_main_loop_unref(app.loop);
	g_free(plugin_path);
	return 0;
}
