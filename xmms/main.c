/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "main_internal.h"
#include "config_save_ui.h"
#include "cvr_default.h"
#include "cvr_first_run_layout.h"
#include "cvr_upgrade_layout.h"
#include "window_positions.h"
#include "instance_identity.h"
#include "window_recovery_monitor.h"
#include "window_startup.h"
#include "settings_sync.h"
#include "prefs_config.h"
#include "vis_host_lifecycle.h"
#include "vis_host_plugins.h"
#include "libxmms/xmms_paths.h"
#include "libxmms/xmms_worktree_profile.h"
#include "libxmms/trace.h"
#include "libxmms/work.h"
#include "gtktheme.h"
#include <errno.h>

#define RANDTABLE_SIZE 128

GtkWidget *mainwin;
GMenu *mainwin_options_menu, *mainwin_vis_menu;
GMenu *mainwin_general_menu;
cairo_surface_t *mainwin_bg = NULL;
gboolean xmms_first_run = FALSE;
gboolean xmms_quitting = FALSE;
gboolean playlist_font_scale_from_config = FALSE;

gboolean mainwin_focus = FALSE;
gint mainwin_timeout_tag;

GList *mainwin_wlist = NULL;
GList *disabled_iplugins = NULL;

GList *dock_window_list = NULL;

Config cfg;

gboolean mainwin_force_redraw = FALSE;
gchar *mainwin_title_text = NULL;

static char **restart_argv;
static int restart_argc;

Vis *active_vis;
gboolean pposition_broken = FALSE;
pthread_mutex_t title_mutex = PTHREAD_MUTEX_INITIALIZER;

void segfault_handler(int sig)
{
	printf(_("\nSegmentation fault\n\n"
		 "You've probably found a bug in XMMS, please visit\n"
		 "http://bugs.xmms.org and fill out a bug report.\n\n"));
	exit(1);
}

void check_pposition(void)
{
	GtkWidget *window;
	GdkSurface *surface;
	GdkDisplay *display;
	Display *dpy;
	Window xwin, root, child;
	XClassHint class_hint;
	gint64 deadline;
	int root_x, root_y;

	window = gtk_window_new();
	gtk_widget_realize(window);

	surface = gtk_native_get_surface(GTK_NATIVE(window));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
	{
		gtk_window_destroy(GTK_WINDOW(window));
		return;
	}
	display = gdk_surface_get_display(surface);
	dpy = GDK_DISPLAY_XDISPLAY(display);
	xwin = GDK_SURFACE_XID(surface);
	root = gdk_x11_display_get_xrootwindow(display);

	XMoveWindow(dpy, xwin, 0, 0);
	gtk_window_set_default_size(GTK_WINDOW(window), 1, 1);
	gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
	class_hint.res_name = "XMMS_Player";
	class_hint.res_class = "xmms";
	XSetClassHint(dpy, xwin, &class_hint);

	XShapeCombineRectangles(dpy, xwin, ShapeBounding, 0, 0, NULL, 0,
				ShapeSet, Unsorted);

	gtk_widget_show(window);

	deadline = g_get_monotonic_time() + G_USEC_PER_SEC / 4;
	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_iteration(FALSE))
			;

		if (XTranslateCoordinates(dpy, xwin, root, 0, 0,
					  &root_x, &root_y, &child) &&
		    (root_x != 0 || root_y != 0))
		{
			pposition_broken = TRUE;
			break;
		}
		g_usleep(1000);
	}

	gtk_window_destroy(GTK_WINDOW(window));
}

static void enable_x11r5_session_management(int argc, char **argv)
{

	restart_argc = 1;
	restart_argv = g_malloc(sizeof (char *));
	restart_argv[0] = g_strdup(argv[0]);

	XSetCommand(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		    GDK_SURFACE_XID(gtk_native_get_surface(GTK_NATIVE(mainwin))),
		    restart_argv, restart_argc);
}

static void mainwin_screen_size(gint * width, gint * height)
{
	GdkDisplay *display;
	GdkMonitor *monitor;
	GdkRectangle geometry;

	display = gdk_display_get_default();
	monitor = display ?
		g_list_model_get_item(gdk_display_get_monitors(display), 0) :
		NULL;
	if (!monitor)
	{
		*width = XMMS_SKIN_BASE_WIDTH;
		*height = XMMS_SKIN_BASE_HEIGHT;
		return;
	}
	gdk_monitor_get_geometry(monitor, &geometry);
	*width = geometry.width;
	*height = geometry.height;
	g_object_unref(monitor);
}

static gint64 work_trace_begin(const gchar *stage, gpointer data)
{
	(void) data;
	return xmms_trace_span_begin(stage, NULL);
}

static void work_trace_end(const gchar *stage, gint64 started,
			   gpointer data)
{
	(void) data;
	xmms_trace_span_end(stage, started);
}

static gint startup_skin_scale(void)
{
	if (cfg.skin_scale >= 1.0)
		return util_skin_scale_for_coefficient(cfg.skin_scale);
	if (cfg.skin_autoscale)
	{
		gint width, height;

		mainwin_screen_size(&width, &height);
		return util_skin_scale_for_display(width, height,
						   util_get_xft_dpi());
	}
	return CLAMP(cfg.doublesize + 1, 1, XMMS_SKIN_MAX_SCALE);
}

int main(int argc, char **argv)
{
	gint scale;
	gint saved_window_scale;
	char *filename;
	const char *sm_client_id;
	struct cmdlineopt options;

	if (geteuid() == 0 && setuid(getuid()) != 0)
	{
		g_printerr("Cannot drop privileges: %s\n", g_strerror(errno));
		return 1;
	}
	{
		GError *profile_error = NULL;

		if (!xmms_worktree_profile_apply(argc > 0 ? argv[0] : NULL,
						 &profile_error))
		{
			g_printerr("%s: %s\n",
				   argc > 0 ? argv[0] : "xmms-classic",
				   profile_error->message);
			g_clear_error(&profile_error);
			return 1;
		}
	}

#ifdef ENABLE_NLS
	bindtextdomain(PACKAGE, XMMS_LOCALE_DIR);
	textdomain(PACKAGE);
#endif

	signal(SIGPIPE, SIG_IGN);
	signal(SIGSEGV, segfault_handler);
	setlocale(LC_ALL, "");

	parse_cmd_line(argc, argv, &options);

	{
		int fd = open("/dev/urandom", O_RDONLY);
		if (fd != -1)
		{
			char randtable[RANDTABLE_SIZE];
			read(fd, randtable, RANDTABLE_SIZE);
			initstate(time(NULL), randtable, RANDTABLE_SIZE);
			close(fd);
		}
		else
			srandom(time(NULL));
	}

	read_config();
	prefs_config_save_baseline();
	saved_window_scale = cfg.window_scale;

#if defined(HAVE_SCHED_H) && defined(HAVE_SCHED_SETSCHEDULER) && \
    defined(HAVE_SCHED_GET_PRIORITY_MAX)
	if (cfg.use_realtime)
	{
		struct sched_param sparam = { 0 };

		sparam.sched_priority = sched_get_priority_max(SCHED_RR);
		if (sparam.sched_priority == -1 ||
		    sched_setscheduler(0, SCHED_RR, &sparam) == -1)
			g_printerr("Cannot enable realtime scheduling: %s\n",
				   g_strerror(errno));
	}
#endif

	/* Cairo avoids GL/Vulkan black bands on async X11 resize. */
	g_setenv("GSK_RENDERER", "cairo", FALSE);
	/* Inherited cairo would otherwise replace xmms-vis's GL default. */
	g_setenv("XMMS_VIS_GSK_RENDERER", "gl", FALSE);
	gdk_set_allowed_backends("x11");

	if (!gtk_init_check())
	{
		if (argc < 2)
			g_log(NULL, G_LOG_LEVEL_CRITICAL, "Unable to open display");
		handle_cmd_line_options(&options, TRUE);
		exit(0);
	}

	gtktheme_install();
	xmms_work_set_trace(work_trace_begin, work_trace_end, NULL);

	playlist_notify_init(pthread_self());

	make_xmms_dir();
	if (options.session != -1 || !setup_ctrlsocket())
	{
		handle_cmd_line_options(&options, TRUE);
		exit(0);
	}

	if (options.quit)
		return 0;

	instance_identity_set_session(ctrlsocket_get_session_id());
	read_instance_window_placement();

	gtk_mcp_init();
	check_wm_hints();
	check_pposition();

	sm_client_id = sm_init(argc, argv, options.previous_session_id);
	gdk_x11_set_sm_client_id(sm_client_id);
	scale = startup_skin_scale();
	cfg.skin_baseline_scale = CLAMP(scale, 1, XMMS_SKIN_MAX_SCALE);
	cfg.doublesize = cfg.skin_baseline_scale - 1;
	if (cfg.skin_enlarge && cfg.doublesize + 1 < XMMS_SKIN_MAX_SCALE)
		cfg.doublesize++;
	if (playlist_font_scale_from_config && saved_window_scale > 0 &&
	    cfg.playlist_font_scale ==
		util_playlist_font_scale_for_skin_scale(saved_window_scale))
		playlist_font_scale_from_config = FALSE;
	if (!playlist_font_scale_from_config)
		cfg.playlist_font_scale =
			util_playlist_font_scale_for_skin_scale(cfg.doublesize + 1);
	window_positions_register_hooks();
	if (xmms_first_run)
		cvr_first_run_layout_initial(cfg.doublesize + 1);
	else
		window_startup_prepare(cfg.doublesize + 1);
	mainwin_create();
	config_save_ui_init();

	init_plugins();
	vis_host_plugins_scan();
	vis_host_lifecycle_init(ctrlsocket_get_session_id());
	vis_host_lifecycle_restore(vis_host_plugins_list());

	playlistwin_create();
	equalizerwin_create();
	init_skins();
	load_skin(cfg.skin);
	create_popups();
	read_volume(VOLSET_STARTUP);

	filename = instance_identity_playlist_path();
	playlist_load(filename);
	g_free(filename);
	playlist_set_position(cfg.playlist_position);
	playlist_persist_start();
	if (cvr_default_take_save_pending())
		save_config();
	handle_cmd_line_options(&options, FALSE);
	start_ctrlsocket();
	settings_sync_start();
	mainwin_set_info_text();

	gtk_widget_show(mainwin);
	if (pposition_broken)
		dock_set_uposition(mainwin, cfg.player_display_x, cfg.player_display_y);

	if (!cfg.player_visible && (cfg.playlist_visible || cfg.equalizer_visible))
		skinnedwin_real_hide(main_sw);
	else
		mainwin_show(TRUE);
	if (cfg.playlist_visible)
		playlistwin_show(TRUE);
	if (cfg.equalizer_visible)
		equalizerwin_show(TRUE);

	skinnedwin_draw(main_sw, TRUE);
	cvr_upgrade_schedule_placement();
	cvr_first_run_layout_schedule_startup();
	window_recovery_monitor_init();

	mainwin_timeout_tag = g_timeout_add(MAINWIN_HEARTBEAT_INTERVAL_MS,
					    idle_func, NULL);
	playlist_start_get_info_thread();

	enable_x11r5_session_management(argc, argv);
	{
		GMainLoop *loop = g_main_loop_new(NULL, FALSE);

		g_main_loop_run(loop);
		g_main_loop_unref(loop);
	}

	return 0;
}
