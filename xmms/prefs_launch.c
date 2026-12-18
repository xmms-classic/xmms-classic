#include "xmms.h"
#include "control_backend.h"
#include "prefs_launch.h"

#include <glib/gstdio.h>
#include <signal.h>

static gchar *executable_dir(void)
{
	gchar *executable;
	gchar *directory;

	executable = g_file_read_link("/proc/self/exe", NULL);
	if (!executable)
		return NULL;
	directory = g_path_get_dirname(executable);
	g_free(executable);
	return directory;
}

static gboolean usable_program(const gchar *path)
{
	return path && g_file_test(path, G_FILE_TEST_IS_EXECUTABLE);
}

static gchar *resolve_client(void)
{
	gchar *directory;
	gchar *candidate;

	directory = executable_dir();
	if (directory)
	{
		candidate = g_build_filename(directory, "xmms-prefs", NULL);
		if (usable_program(candidate))
		{
			g_free(directory);
			return candidate;
		}
		g_free(candidate);
		g_free(directory);
	}

#ifdef XMMS_PREFS_BUILD_PATH
	candidate = g_strdup(XMMS_PREFS_BUILD_PATH);
	if (usable_program(candidate))
		return candidate;
	g_free(candidate);
#endif

	candidate = g_find_program_in_path("xmms-prefs");
	return usable_program(candidate) ? candidate : NULL;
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
	if (ctrlsocket_client_registered(ABOUT_CLIENT_IDENTITY))
		return;
	spawn_client("--about");
}

void prefs_client_present_windows(void)
{
	ctrlsocket_client_signal(PREFS_CLIENT_IDENTITY, SIGUSR1);
	ctrlsocket_client_signal(ABOUT_CLIENT_IDENTITY, SIGUSR1);
}
