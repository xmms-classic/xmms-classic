#include <gtk/gtk.h>
#include <glib-unix.h>
#include <locale.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>

#include "config.h"
#include "i18n.h"
#include "libxmms/prefs_identity.h"
#include "libxmms/ctrlproto_client.h"
#include "libxmms/trace.h"
#include "libxmms/xmms_paths.h"
#include "libxmms/xmms_worktree_profile.h"
#include "libxmms/xmmsctrl.h"
#include "gtktheme.h"
#include "prefs_client_private.h"
#include "prefs_plugin.h"
#include "prefs_window.h"

static gint session_id = 0;
static gboolean show_vis_page = FALSE;
static gboolean show_about = FALSE;
static guint core_watch = 0;
static GMainLoop *main_loop;
static PrefsWindow *prefs_window;
static GtkWidget *present_widget;
static XmmsCtrlV2Reader hold_reader;
static gboolean orderly_shutdown;
static gboolean first_usable_recorded;
static gboolean presented_recorded;
static GMainLoop *startup_loop;
static GError *register_error;
static guint shutdown_watch;
static gint64 shutdown_deadline;

static gboolean requests_idle(const PrefsClient *client)
{
	return g_atomic_int_get(&client->pending_requests) == 0 &&
	       g_atomic_int_get(&client->queued_requests) == 0;
}

static gboolean shutdown_poll(gpointer data)
{
	PrefsClient *client = data;

	if (requests_idle(client) ||
	    g_get_monotonic_time() >= shutdown_deadline)
	{
		shutdown_watch = 0;
		g_main_loop_quit(main_loop);
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void prefs_register_ready(PrefsClient *client, const GError *error,
				 gpointer data)
{
	(void) client;
	(void) data;
	register_error = error ? g_error_copy(error) : NULL;
	g_main_loop_quit(startup_loop);
}

/* The tick callback runs before the frame paints: widgets are mapped
 * and sensitive here, so this is the first-usable marker. */
static gboolean first_usable_tick(GtkWidget *widget, GdkFrameClock *clock,
				  gpointer data)
{
	(void) widget;
	(void) data;
	first_usable_recorded = TRUE;
	xmms_trace_stage("prefs.first-usable", NULL);
	return G_SOURCE_REMOVE;
}

/* After-paint fires when a completed frame reached the window, the
 * presented marker (xmms/trace_input.c uses the same signal). */
static void presented_after_paint(GdkFrameClock *clock, gpointer data)
{
	g_signal_handlers_disconnect_by_func(clock, presented_after_paint,
					     data);
	if (presented_recorded)
		return;
	presented_recorded = TRUE;
	xmms_trace_stage("prefs.presented", NULL);
}

static void prefs_window_mapped(GtkWidget *widget, gpointer data)
{
	GdkFrameClock *clock;

	(void) data;
	if (!xmms_trace_enabled())
		return;
	xmms_trace_stage("prefs.mapped", NULL);
	clock = gtk_widget_get_frame_clock(widget);
	if (clock && !presented_recorded)
		g_signal_connect(clock, "after-paint",
				 G_CALLBACK(presented_after_paint), NULL);
	if (!first_usable_recorded)
		gtk_widget_add_tick_callback(widget, first_usable_tick,
					     NULL, NULL);
}

static void present_main_window(void)
{
	if (!present_widget)
		return;
	gtk_window_unminimize(GTK_WINDOW(present_widget));
	gtk_window_present(GTK_WINDOW(present_widget));
}

static gboolean present_requested(gpointer data)
{
	(void) data;
	present_main_window();
	return G_SOURCE_CONTINUE;
}

static void handle_client_event(const XmmsCtrlV2FrameHeader *header,
				gpointer data)
{
	if (header->type != XMMS_CTRL_V2_FRAME_EVENT ||
	    header->request_id != 0)
		return;
	if (header->command == CMD_CLIENT_PRESENT)
	{
		const gchar *page = "";
		gchar detail[80];

		if (data && header->length > 0 &&
		    ((const gchar *) data)[header->length - 1] == '\0')
			page = data;
		if (prefs_window && *page)
			prefs_window_show_page(prefs_window, page);
		if (xmms_trace_enabled())
		{
			g_snprintf(detail, sizeof (detail), "page=%s",
				   *page ? page : "current");
			xmms_trace_stage("prefs.present-request", detail);
		}
		present_main_window();
	}
	else if (header->command == CMD_SHUTDOWN_EVENT)
	{
		XmmsCtrlShutdownEvent event;

		if (!xmms_ctrl_v2_shutdown_event_decode(
			    data, header->length, &event) ||
		    event.reason != XMMS_CTRL_SHUTDOWN_INTENTIONAL)
			return;
		xmms_trace_stage("prefs.shutdown-request", NULL);
		orderly_shutdown = TRUE;
		if (present_widget)
			gtk_window_destroy(GTK_WINDOW(present_widget));
		else if (main_loop)
			g_main_loop_quit(main_loop);
	}
}

static void core_disconnected(void)
{
	if (orderly_shutdown)
		return;
	if (main_loop)
		g_main_loop_quit(main_loop);
}

static gboolean hold_fd_ready(gint fd, GIOCondition condition,
			      gpointer data)
{
	(void) condition;
	(void) data;
	for (;;)
	{
		XmmsCtrlV2FrameHeader header;
		gpointer payload = NULL;
		XmmsCtrlReadResult result;

		result = xmms_ctrl_v2_reader_read_any(&hold_reader, fd,
						      &header, &payload);
		if (result == XMMS_CTRL_READ_COMPLETE)
		{
			handle_client_event(&header, payload);
			g_free(payload);
			continue;
		}
		if (result == XMMS_CTRL_READ_INCOMPLETE)
			return G_SOURCE_CONTINUE;
		core_watch = 0;
		core_disconnected();
		return G_SOURCE_REMOVE;
	}
}

static void request_existing_window(PrefsClient *client)
{
	const gchar *page = show_about ? XMMS_PREFS_PAGE_ABOUT :
		show_vis_page ? XMMS_PREFS_PAGE_VIS :
		XMMS_PREFS_PAGE_DEFAULT;
	GByteArray *payload = g_byte_array_new();

	prefs_client_append_string(payload, XMMS_PREFS_IDENTITY);
	prefs_client_append_string(payload, page);
	prefs_client_send_status(client, CMD_CLIENT_SHOW, payload->data,
				 payload->len);
	g_byte_array_free(payload, TRUE);
}

static void window_destroyed(GtkWidget *widget, gpointer data)
{
	PrefsClient *client = data;
	gint64 grace;

	(void) widget;
	present_widget = NULL;
	if (requests_idle(client))
	{
		g_main_loop_quit(main_loop);
		return;
	}
	if (shutdown_watch)
		return;
	grace = (gint64) prefs_client_get_timeout_ms(client) * 2 *
		G_TIME_SPAN_MILLISECOND +
		500 * G_TIME_SPAN_MILLISECOND;
	shutdown_deadline = g_get_monotonic_time() + grace;
	shutdown_watch = g_timeout_add(10, shutdown_poll, client);
}

int main(int argc, char **argv)
{
	PrefsClient *client;
	PrefsWindow *window = NULL;
	GtkWidget *window_widget;
	GOptionContext *context;
	GError *error = NULL;
	GOptionEntry entries[] = {
		{ "session", 's', 0, G_OPTION_ARG_INT, &session_id,
		  "XMMS session id", "N" },
		{ "vis", 0, 0, G_OPTION_ARG_NONE, &show_vis_page,
		  "Open the visualization plugins page", NULL },
		{ "about", 0, 0, G_OPTION_ARG_NONE, &show_about,
		  "Show the about window", NULL },
		{ NULL, 0, 0, 0, NULL, NULL, NULL }
	};

	{
		GError *profile_error = NULL;

		if (!xmms_worktree_profile_apply(argc > 0 ? argv[0] : NULL,
						 &profile_error))
		{
			g_printerr("%s: %s\n",
				   argc > 0 ? argv[0] : "xmms-prefs",
				   profile_error->message);
			g_clear_error(&profile_error);
			return 1;
		}
	}
	setlocale(LC_ALL, "");
	bindtextdomain(PACKAGE, XMMS_LOCALE_DIR);
	textdomain(PACKAGE);
	xmms_trace_stage("prefs.start", NULL);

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

	if (show_about && show_vis_page)
	{
		g_printerr(_("Choose either --about or --vis.\n"));
		return 1;
	}

	gdk_set_allowed_backends("wayland,x11");
	/*
	 * KDE Wayland picks the title bar icon from the desktop entry
	 * matching the Wayland app id, and GTK derives the app id from
	 * the program name. Present as xmms-classic so the prefs windows
	 * reuse the main app's entry and icon.
	 */
	g_set_prgname("xmms-classic");
	{
		gint64 started = g_get_monotonic_time();
		gboolean ready = gtk_init_check();

		if (!ready)
		{
			g_printerr(_("Unable to open a display.\n"));
			return 1;
		}
		xmms_trace_stage_waited("prefs.gtk-init.end", started);
	}

	{
		gint64 started = g_get_monotonic_time();

		gtktheme_install();
		xmms_trace_stage_waited("prefs.theme.end", started);
	}

	client = prefs_client_new(session_id);
	{
		gint64 started = g_get_monotonic_time();

		prefs_client_register_capabilities_async(
			client, XMMS_PREFS_IDENTITY,
			XMMS_CTRL_CLIENT_CAP_INBAND_TOKEN, NULL,
			prefs_register_ready, NULL);
		startup_loop = g_main_loop_new(NULL, FALSE);
		g_main_loop_run(startup_loop);
		g_main_loop_unref(startup_loop);
		startup_loop = NULL;
		xmms_trace_stage_waited("prefs.core-ping.end", started);
	}
	if (register_error)
	{
		if (register_error->code == PREFS_CLIENT_ERROR_DUPLICATE)
		{
			g_printerr(
			       _("Preferences are already open for session %d.\n"),
			       session_id);
			g_clear_error(&register_error);
			request_existing_window(client);
			prefs_client_free(client);
			xmms_trace_stage("prefs.exit", "reason=already-open");
			return 0;
		}
		if (register_error->code == PREFS_CLIENT_ERROR_DISCONNECTED)
			g_printerr(_("XMMS is not running in session %d.\n"),
				   session_id);
		else
			g_printerr(_("Unable to register Preferences: %s\n"),
				   register_error->message);
		g_clear_error(&register_error);
		prefs_client_free(client);
		xmms_trace_stage("prefs.exit", "reason=register-failed");
		return 1;
	}

	main_loop = g_main_loop_new(NULL, FALSE);
	{
		gint64 started = g_get_monotonic_time();

		window = prefs_window_new(client);
		xmms_trace_stage_waited("prefs.window-build.end", started);
	}
	if (show_about)
		prefs_window_show_about_page(window);
	else if (show_vis_page)
		prefs_window_show_vis_page(window);
	prefs_window = window;
	window_widget = prefs_window_widget(window);
	present_widget = window_widget;
	xmms_ctrl_v2_reader_init(&hold_reader);
	g_signal_connect(window_widget, "map",
			 G_CALLBACK(prefs_window_mapped), NULL);
	g_unix_signal_add(SIGUSR1, present_requested, NULL);
	g_signal_connect(window_widget, "destroy",
			 G_CALLBACK(window_destroyed), client);
	core_watch = g_unix_fd_add(prefs_client_hold_fd(client),
				   G_IO_IN | G_IO_HUP | G_IO_ERR,
				   hold_fd_ready, NULL);
	prefs_window_load_async(window, NULL, NULL);
	gtk_window_present(GTK_WINDOW(window_widget));
	xmms_trace_stage("prefs.present-requested", NULL);
	g_main_loop_run(main_loop);
	xmms_trace_stage("prefs.exit", NULL);

	if (core_watch)
	{
		g_source_remove(core_watch);
		core_watch = 0;
	}
	if (shutdown_watch)
	{
		g_source_remove(shutdown_watch);
		shutdown_watch = 0;
	}
	xmms_ctrl_v2_reader_clear(&hold_reader);
	prefs_window = NULL;
	g_main_loop_unref(main_loop);
	prefs_client_free(client);
	return 0;
}
