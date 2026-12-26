#include "xmms.h"
#include "control_backend.h"
#include "prefs_launch.h"
#include "libxmms/trace.h"
#include "libxmms/xmms_paths.h"

#include <signal.h>

#ifndef XMMS_PREFS_BUILD_PATH
#define XMMS_PREFS_BUILD_PATH NULL
#endif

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

static void spawn_client(const gchar *option)
{
	gchar *client;
	gchar *session;
	gchar **environment;
	gchar *argv[5];
	gint64 started = g_get_monotonic_time();
	GError *error = NULL;
	gboolean spawned;

	client = resolve_client();
	if (!client)
	{
		g_warning("Unable to find the xmms-prefs client binary");
		return;
	}
	session = g_strdup_printf("%d", ctrlsocket_get_session_id());
	argv[0] = client;
	argv[1] = "--session";
	argv[2] = session;
	argv[3] = (gchar *) option;
	argv[4] = NULL;
	environment = spawn_environment();
	spawned = g_spawn_async(NULL, argv, environment, G_SPAWN_SEARCH_PATH,
				NULL, NULL, NULL, &error);
	if (!spawned)
	{
		g_warning("Unable to launch xmms-prefs: %s", error->message);
		g_error_free(error);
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

void prefs_client_show(const gchar *origin, gboolean vis_page)
{
	begin_interaction(origin);
	if (prefs_client_registered())
	{
		xmms_trace_stage("core.prefs-already-open", NULL);
		return;
	}
	xmms_trace_stage("core.prefs-show", vis_page ? "page=vis" : NULL);
	spawn_client(vis_page ? "--vis" : NULL);
}

void prefs_client_show_about(const gchar *origin)
{
	begin_interaction(origin);
	if (prefs_client_registered())
	{
		xmms_trace_stage("core.prefs-already-open", NULL);
		return;
	}
	xmms_trace_stage("core.prefs-show", "about=1");
	spawn_client("--about");
}

void prefs_client_present_windows(void)
{
	xmms_trace_stage("core.prefs-present-signal", NULL);
	ctrlsocket_client_signal(PREFS_CLIENT_IDENTITY, SIGUSR1);
}
