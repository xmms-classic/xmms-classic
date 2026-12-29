#include "xmms.h"
#include "control_backend.h"
#include "prefs_launch.h"
#include "libxmms/trace.h"
#include "libxmms/xmms_paths.h"

#include <signal.h>

#ifndef XMMS_PREFS_BUILD_PATH
#define XMMS_PREFS_BUILD_PATH NULL
#endif

#define PREFS_LAUNCH_POLL_MS 20
#define PREFS_LAUNCH_TIMEOUT_US (10 * G_TIME_SPAN_SECOND)

static gboolean launch_pending;
static gchar *launch_page;
static GPid launch_pid;
static guint launch_poll_id;
static guint launch_child_watch;
static gint64 launch_started;

static gchar *resolve_client(void)
{
	return xmms_resolve_helper("xmms-prefs", XMMS_PREFS_BUILD_PATH);
}

gboolean prefs_client_registered(void)
{
	return ctrlsocket_client_registered(PREFS_CLIENT_IDENTITY);
}

/* When tracing is on the spawned client joins the same trace file and
 * correlation so one interaction is attributable across both
 * processes. With tracing off the child inherits the environment
 * unchanged. */
static gchar **spawn_environment(void)
{
	const gchar *trace_file;
	gchar **environment;

	if (!xmms_trace_enabled())
		return NULL;
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "XMMS_TRACE", "1", TRUE);
	trace_file = xmms_trace_file();
	if (trace_file)
		environment = g_environ_setenv(environment,
					       "XMMS_TRACE_FILE",
					       trace_file, TRUE);
	environment = g_environ_setenv(environment,
				       "XMMS_TRACE_CORRELATION",
				       xmms_trace_correlation(), TRUE);
	return environment;
}

static const gchar *page_option(const gchar *page)
{
	if (g_strcmp0(page, XMMS_PREFS_PAGE_ABOUT) == 0)
		return "--about";
	if (g_strcmp0(page, XMMS_PREFS_PAGE_VIS) == 0)
		return "--vis";
	return NULL;
}

static void clear_pending(void)
{
	launch_pending = FALSE;
	g_clear_pointer(&launch_page, g_free);
}

static gboolean present_registered(const gchar *page)
{
	const gchar *target = page ? page : "";
	gchar detail[80];

	if (ctrlsocket_client_present(PREFS_CLIENT_IDENTITY, target))
	{
		if (xmms_trace_enabled())
		{
			g_snprintf(detail, sizeof (detail), "page=%s inband=1",
				   *target ? target : "current");
			xmms_trace_stage("core.prefs-present", detail);
		}
		return TRUE;
	}
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail), "page=%s inband=0",
			   *target ? target : "current");
		xmms_trace_stage("core.prefs-present", detail);
	}
	return ctrlsocket_client_signal(PREFS_CLIENT_IDENTITY, SIGUSR1);
}

static void launch_child_exited(GPid pid, gint status, gpointer data)
{
	(void) status;
	(void) data;
	g_spawn_close_pid(pid);
	if (pid == launch_pid)
		launch_pid = 0;
	launch_child_watch = 0;
	if (!launch_pending)
		return;
	if (launch_poll_id)
	{
		g_source_remove(launch_poll_id);
		launch_poll_id = 0;
	}
	xmms_trace_stage("core.prefs-launch-exited", NULL);
	clear_pending();
}

static gboolean launch_poll(gpointer data)
{
	(void) data;
	if (prefs_client_registered())
	{
		launch_poll_id = 0;
		launch_pending = FALSE;
		present_registered(launch_page);
		g_clear_pointer(&launch_page, g_free);
		return G_SOURCE_REMOVE;
	}
	if (g_get_monotonic_time() - launch_started >=
	    PREFS_LAUNCH_TIMEOUT_US)
	{
		launch_poll_id = 0;
		xmms_trace_stage("core.prefs-launch-timeout", NULL);
		clear_pending();
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void spawn_client(const gchar *page)
{
	gchar *client;
	gchar *session;
	gchar **environment;
	gchar *argv[5];
	const gchar *option = page_option(page);
	gint64 started = g_get_monotonic_time();
	GError *error = NULL;
	gboolean spawned;

	client = resolve_client();
	if (!client)
	{
		g_warning("Unable to find the xmms-prefs client binary");
		clear_pending();
		return;
	}
	session = g_strdup_printf("%d", ctrlsocket_get_session_id());
	argv[0] = client;
	argv[1] = "--session";
	argv[2] = session;
	if (option)
	{
		argv[3] = (gchar *) option;
		argv[4] = NULL;
	}
	else
		argv[3] = NULL;
	environment = spawn_environment();
	if (launch_child_watch)
	{
		g_source_remove(launch_child_watch);
		launch_child_watch = 0;
		if (launch_pid > 0)
		{
			g_spawn_close_pid(launch_pid);
			launch_pid = 0;
		}
	}
	launch_pid = 0;
	launch_pending = TRUE;
	launch_started = g_get_monotonic_time();
	spawned = g_spawn_async(NULL, argv, environment,
				G_SPAWN_SEARCH_PATH |
				G_SPAWN_DO_NOT_REAP_CHILD,
				NULL, NULL, &launch_pid, &error);
	if (!spawned)
	{
		g_warning("Unable to launch xmms-prefs: %s", error->message);
		g_error_free(error);
		clear_pending();
	}
	else
	{
		if (launch_pid > 0)
			launch_child_watch = g_child_watch_add(
				launch_pid, launch_child_exited, NULL);
		launch_poll_id = g_timeout_add(PREFS_LAUNCH_POLL_MS,
					       launch_poll, NULL);
	}
	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "spawned=%d waited_us=%" G_GINT64_FORMAT,
			   spawned, g_get_monotonic_time() - started);
		xmms_trace_stage("core.spawn", detail);
	}
	g_strfreev(environment);
	g_free(session);
	g_free(client);
}

static void begin_interaction(const gchar *origin)
{
	gchar detail[48];

	if (!xmms_trace_enabled())
		return;
	xmms_trace_set_correlation(xmms_trace_new_correlation());
	g_snprintf(detail, sizeof (detail), "origin=%s", origin);
	xmms_trace_stage("interaction.begin", detail);
}

static void request_show(const gchar *origin, const gchar *page)
{
	gchar detail[96];

	begin_interaction(origin);
	if (launch_pending)
	{
		g_free(launch_page);
		launch_page = g_strdup(page);
		if (xmms_trace_enabled())
		{
			g_snprintf(detail, sizeof (detail), "page=%s",
				   page);
			xmms_trace_stage("core.prefs-pending", detail);
		}
		return;
	}
	if (prefs_client_registered())
	{
		xmms_trace_stage("core.prefs-already-open", NULL);
		present_registered(page);
		return;
	}
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail), "page=%s", page);
		xmms_trace_stage("core.prefs-show", detail);
	}
	g_free(launch_page);
	launch_page = g_strdup(page);
	spawn_client(page);
}

void prefs_client_show(const gchar *origin, gboolean vis_page)
{
	request_show(origin, vis_page ? XMMS_PREFS_PAGE_VIS :
				      XMMS_PREFS_PAGE_DEFAULT);
}

void prefs_client_show_about(const gchar *origin)
{
	request_show(origin, XMMS_PREFS_PAGE_ABOUT);
}

void prefs_client_present_windows(void)
{
	xmms_trace_stage("core.prefs-present-signal", NULL);
	present_registered("");
}
