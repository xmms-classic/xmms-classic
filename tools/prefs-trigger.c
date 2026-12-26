/*  Preferences harness tool: one control command, then exit. */
#include <glib.h>

#include "libxmms/xmmsctrl.h"

int main(int argc, char **argv)
{
	int session = 0;
	gboolean about = FALSE;
	gboolean present = FALSE;
	GOptionEntry entries[] = {
		{ "session", 's', 0, G_OPTION_ARG_INT, &session,
		  "XMMS session id", "N" },
		{ "about", 0, 0, G_OPTION_ARG_NONE, &about,
		  "Show the about window", NULL },
		{ "present", 0, 0, G_OPTION_ARG_NONE, &present,
		  "Present the open prefs windows", NULL },
		{ NULL, 0, 0, 0, NULL, NULL, NULL }
	};
	GOptionContext *context;
	GError *error = NULL;

	context = g_option_context_new(NULL);
	g_option_context_add_main_entries(context, entries, NULL);
	if (!g_option_context_parse(context, &argc, &argv, &error))
	{
		g_printerr("%s\n", error->message);
		g_error_free(error);
		g_option_context_free(context);
		return 2;
	}
	g_option_context_free(context);

	if (!xmms_remote_is_running(session))
	{
		g_printerr("XMMS is not running in session %d\n", session);
		return 1;
	}
	if (present)
		xmms_remote_show_all_windows(session);
	else if (about)
		xmms_remote_show_about_box(session);
	else
		xmms_remote_show_prefs_box(session);
	return 0;
}
