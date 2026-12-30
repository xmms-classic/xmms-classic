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
#include "libxmms/xmms_worktree_profile.h"
#include "libxmms/xmmsctrl.h"
#include "vis_app.h"
#include "vis_host.h"
#include "vis_window.h"
#include "vis_window_icon.h"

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

static gboolean app_present_rgba(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride)
{
	VisApp *app = user_data;

	return vis_window_present_rgba(app->window, pixels, width, height,
				       stride);
}

static void window_get_size(gpointer user_data, guint *width, guint *height)
{
	VisApp *app = user_data;

	vis_window_get_size(app->window, width, height);
}

static gboolean window_make_gl_current(gpointer user_data)
{
	VisApp *app = user_data;

	return vis_window_make_gl_current(app->window);
}

static void window_request_keep_awake(gpointer user_data, gboolean enabled)
{
	VisApp *app = user_data;

	vis_window_request_keep_awake(app->window, enabled);
}

static gboolean start_plugin(VisApp *app)
{
	XmmsVisClientHost host;

	memset(&host, 0, sizeof (host));
	host.size = sizeof (host);
	host.abi_version = XMMS_VIS_CLIENT_ABI_VERSION;
	host.width = vis_window_width(app->window);
	host.height = vis_window_height(app->window);
	host.user_data = app;
	host.present_rgba = app_present_rgba;
	host.get_size = window_get_size;
	host.gl_available = vis_window_has_gl(app->window);
	host.make_gl_current = window_make_gl_current;
	host.request_keep_awake = window_request_keep_awake;
	host.get_frame_time = vis_render_frame_time;
	app->host = host;
	app->initialized = vis_host_plugin_init(app->plugin, &app->host);
	if (!app->initialized)
		return FALSE;
	app->gl_mode = host.gl_available;
	app->gl_direct = host.gl_available &&
			 vis_host_plugin_has_gl_render(app->plugin);
	if (app->gl_mode)
		vis_window_set_renderer(app->window, vis_render_gl, app);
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
	vis_render_stop_poller(app);
	g_free(app->pending_title);
	if (app->initialized)
		vis_host_plugin_cleanup(app->plugin);
	if (app->window)
	{
		vis_window_set_visible_callback(app->window, NULL, NULL);
		vis_window_free(app->window);
	}
	if (app->plugin)
		vis_host_plugin_close(app->plugin);
	g_mutex_clear(&app->lock);
	g_mutex_clear(&app->present_lock);
	g_cond_clear(&app->present_cond);
}

int main(int argc, char **argv)
{
	VisApp app = { 0 };
	const XmmsVisClient *info;
	const gchar *app_id;
	const gchar *renderer;
	gint64 started;

	g_mutex_init(&app.lock);
	g_mutex_init(&app.present_lock);
	g_cond_init(&app.present_cond);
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

	{
		GError *profile_error = NULL;

		if (!xmms_worktree_profile_apply(argc > 0 ? argv[0] : NULL,
						 &profile_error))
		{
			g_printerr("%s: %s\n",
				   argc > 0 ? argv[0] : "xmms-vis",
				   profile_error->message);
			g_clear_error(&profile_error);
			return 1;
		}
	}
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
	vis_window_set_visible_callback(app.window,
					vis_render_visibility_changed, &app);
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
	app.session_id = session_id;
	app.poller = g_thread_new("xmms-vis-poll",
				  vis_render_poller_thread, &app);
	app.tick_id = vis_window_add_tick(app.window, vis_render_frame, &app, NULL);
	g_main_loop_run(app.loop);
	if (!g_atomic_int_get(&app.core_lost))
		xmms_trace_stage("vis.client.exit", "reason=window-close");

	cleanup(&app);
	g_main_loop_unref(app.loop);
	g_free(plugin_path);
	return 0;
}
