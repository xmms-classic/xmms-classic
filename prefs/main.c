#include <gtk/gtk.h>
#include <glib-unix.h>
#include <locale.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>

#include "config.h"
#include "i18n.h"
#include "libxmms/prefs_identity.h"
#include "libxmms/xmms_paths.h"
#include "libxmms/xmmsctrl.h"
#include "prefs_about.h"
#include "prefs_client.h"
#include "prefs_plugin.h"
#include "prefs_window.h"

static gint session_id = 0;
static gboolean show_vis_page = FALSE;
static gboolean show_about = FALSE;
static guint core_watch = 0;
static GMainLoop *main_loop;
static GtkWidget *present_widget;

static gboolean present_requested(gpointer data)
{
	(void) data;
	if (present_widget)
	{
		gtk_window_unminimize(GTK_WINDOW(present_widget));
		gtk_window_present(GTK_WINDOW(present_widget));
	}
	return G_SOURCE_CONTINUE;
}

static gboolean core_gone(gint fd, GIOCondition condition, gpointer data)
{
	gchar byte;
	ssize_t got;

	(void) data;
	if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL))
	{
		core_watch = 0;
		g_main_loop_quit(main_loop);
		return G_SOURCE_REMOVE;
	}
	got = recv(fd, &byte, sizeof (byte), MSG_PEEK | MSG_DONTWAIT);
	if (got <= 0)
	{
		core_watch = 0;
		g_main_loop_quit(main_loop);
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void window_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	present_widget = NULL;
	g_main_loop_quit(main_loop);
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

	setlocale(LC_ALL, "");
	bindtextdomain(PACKAGE, XMMS_LOCALE_DIR);
	textdomain(PACKAGE);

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
	if (!gtk_init_check())
	{
		g_printerr(_("Unable to open a display.\n"));
		return 1;
	}

	if (!xmms_remote_is_running(session_id))
	{
		g_printerr(_("XMMS is not running in session %d.\n"),
			   session_id);
		return 1;
	}

	client = prefs_client_new(session_id);
	if (!prefs_client_register(client, show_about ? XMMS_ABOUT_IDENTITY :
				   XMMS_PREFS_IDENTITY))
	{
		if (show_about)
			g_printerr(_("About window is already open for session %d.\n"),
				   session_id);
		else
			g_printerr(_("Preferences are already open for session %d.\n"),
				   session_id);
		prefs_client_free(client);
		return 0;
	}

	main_loop = g_main_loop_new(NULL, FALSE);
	if (show_about)
	{
		window_widget = prefs_about_window_new();
	}
	else
	{
		if (!prefs_plugin_init(client))
		{
			g_printerr(_("Unable to load plugin lists from the player.\n"));
			g_main_loop_unref(main_loop);
			prefs_client_free(client);
			return 1;
		}
		window = prefs_window_new(client);
		if (!window)
		{
			g_printerr(_("Unable to read preferences from the player.\n"));
			g_main_loop_unref(main_loop);
			prefs_client_free(client);
			return 1;
		}
		if (show_vis_page)
			prefs_window_show_vis_page(window);
		window_widget = prefs_window_widget(window);
	}
	present_widget = window_widget;
	g_unix_signal_add(SIGUSR1, present_requested, NULL);
	g_signal_connect(window_widget, "destroy",
			 G_CALLBACK(window_destroyed), NULL);
	core_watch = g_unix_fd_add(prefs_client_hold_fd(client),
				   G_IO_IN | G_IO_HUP | G_IO_ERR,
				   core_gone, NULL);
	gtk_window_present(GTK_WINDOW(window_widget));
	g_main_loop_run(main_loop);

	if (core_watch)
	{
		g_source_remove(core_watch);
		core_watch = 0;
	}
	g_main_loop_unref(main_loop);
	prefs_client_free(client);
	return 0;
}
