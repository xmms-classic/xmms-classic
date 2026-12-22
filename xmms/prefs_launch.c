#include "xmms.h"
#include "control_backend.h"
#include "prefs_launch.h"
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

static void spawn_client(const gchar *option)
{
	gchar *client;
	gchar *session;
	gchar *argv[5];
	GError *error = NULL;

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
	if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH,
			   NULL, NULL, NULL, &error))
	{
		g_warning("Unable to launch xmms-prefs: %s", error->message);
		g_error_free(error);
	}
	g_free(session);
	g_free(client);
}

void prefs_client_show(gboolean vis_page)
{
	if (prefs_client_registered())
		return;
	spawn_client(vis_page ? "--vis" : NULL);
}

void prefs_client_show_about(void)
{
	if (prefs_client_registered())
		return;
	spawn_client("--about");
}

void prefs_client_present_windows(void)
{
	ctrlsocket_client_signal(PREFS_CLIENT_IDENTITY, SIGUSR1);
}
