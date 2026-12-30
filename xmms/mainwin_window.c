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
#include "config_save.h"
#include "config_save_ui.h"
#include "cvr_first_run_layout.h"
#include "cvr_layout_common.h"
#include "cvr_upgrade_layout.h"
#include "window_placement.h"
#include "libxmms/trace.h"
#include "libxmms/work_internal.h"
#include "vis_host_lifecycle.h"
#include "settings_sync.h"

void mainwin_set_always_on_top(gboolean always)
{
	mainwin_menu_sync_checked("opt-always-on-top", always);
}

void mainwin_raise_widget(GtkWidget * widget)
{
	GdkSurface *surface;

	surface = gtk_native_get_surface(GTK_NATIVE(widget));
	if (surface)
		XRaiseWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
			     GDK_SURFACE_XID(surface));
}

static void present_skinned_windows(void)
{
	mainwin_show(TRUE);
	playlistwin_show(TRUE);
	equalizerwin_show(TRUE);
	if (mainwin)
		gtk_window_present(GTK_WINDOW(mainwin));
	if (playlistwin)
		gtk_window_present(GTK_WINDOW(playlistwin));
	if (equalizerwin)
		gtk_window_present(GTK_WINDOW(equalizerwin));
}

void mainwin_show_skinned_windows(void)
{
	present_skinned_windows();
}

void mainwin_show_all_windows(void)
{
	GList *windows = gtk_window_list_toplevels();
	GList *node;

	present_skinned_windows();
	for (node = windows; node; node = node->next)
	{
		GtkWidget *window = node->data;

		if (window == mainwin || window == playlistwin ||
		    window == equalizerwin)
			continue;
		if (gtk_widget_get_visible(window))
			gtk_window_present(GTK_WINDOW(window));
	}
	g_list_free(windows);
	vis_host_lifecycle_present_windows();
	prefs_client_present_windows();
}

void mainwin_set_enlarged(gboolean enlarged)
{
	gint scale;

	if (cfg.skin_baseline_scale >= XMMS_SKIN_MAX_SCALE ||
	    cfg.skin_enlarge == enlarged)
		return;
	window_placement_cancel_pending();
	cfg.skin_enlarge = enlarged;
	config_save_note_local("xmms", "skin_enlarge");
	scale = cfg.skin_baseline_scale + (enlarged ? 1 : 0);
	if (!playlist_font_scale_from_config)
		cfg.playlist_font_scale =
			util_playlist_font_scale_for_skin_scale(scale);
	skinnedwin_set_scale_all(scale);
	save_config();
}

void mainwin_set_shade(gboolean shaded)
{
	mainwin_menu_sync_checked("opt-main-shade", shaded);
}

void player_apply_shade(SkinnedWindow * sw, gboolean shaded)
{
	(void) sw;

	if (shaded)
	{
		vis_clear_data(mainwin_vis);
		mainwin_view_apply_shade(TRUE);

		mainwin_shade->pb_ny = mainwin_shade->pb_py = 27;
	}
	else
	{
		svis_clear_data(mainwin_svis);
		mainwin_view_apply_shade(FALSE);

		mainwin_shade->pb_ny = mainwin_shade->pb_py = 18;
	}
}

void mainwin_vis_set_active_vis(gint new_vis)
{
	switch (new_vis)
	{
		case MAINWIN_VIS_ACTIVE_MAINWIN:
			playlistwin_vis_disable();
			active_vis = mainwin_vis;
			break;
		case MAINWIN_VIS_ACTIVE_PLAYLISTWIN:
			playlistwin_vis_enable();
			active_vis = playlistwin_vis;
			break;
	}
}

void mainwin_vis_set_refresh(RefreshRate rate)
{
	cfg.vis_refresh = rate;
}

void mainwin_vis_set_afalloff(FalloffSpeed speed)
{
	cfg.analyzer_falloff = speed;
}

void mainwin_vis_set_pfalloff(FalloffSpeed speed)
{
	cfg.peaks_falloff = speed;
}

void mainwin_vis_set_analyzer_mode(AnalyzerMode mode)
{
	cfg.analyzer_mode = mode;
}

void mainwin_vis_set_analyzer_type(AnalyzerType mode)
{
	cfg.analyzer_type = mode;
}

void mainwin_vis_set_type(VisType mode)
{
	mainwin_menu_sync_radio("vis-mode", mode);
}

void mainwin_vis_set_type_menu_cb(VisType mode)
{
	cfg.vis_type = mode;

	if (mode == VIS_OFF)
	{
		if (cfg.player_shaded && cfg.player_visible)
			svis_clear(mainwin_svis);
		else
			vis_clear(active_vis);
	}
	if (mode == VIS_ANALYZER)
	{
		vis_clear_data(active_vis);
		svis_clear_data(mainwin_svis);
	}
}

void mainwin_menubtn_cb(void)
{
	gint x, y;
	dock_get_widget_pos(mainwin, &x, &y);
	util_menu_popup(mainwin_general_menu,
			x + 6 * (1 + cfg.doublesize),
			y + 14 * (1 + cfg.doublesize));
}

void mainwin_minimize_cb(void)
{
	GdkSurface *surface;

	surface = gtk_native_get_surface(GTK_NATIVE(mainwin));
	if (!surface)
		return;
	XIconifyWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		       GDK_SURFACE_XID(surface),
		       DefaultScreen(GDK_DISPLAY_XDISPLAY(gdk_display_get_default())));
}

void mainwin_shade_toggle(void)
{
	mainwin_set_shade(!cfg.player_shaded);
}

enum
{
	SHUTDOWN_IDLE,
	SHUTDOWN_DRAINING,
	SHUTDOWN_WAITING,
	SHUTDOWN_FINISHING
};

static gint shutdown_state = SHUTDOWN_IDLE;
static guint shutdown_tick_id;
static gint64 shutdown_disk_started;

static gboolean shutdown_tick(gpointer data);

static gchar *shutdown_collect_errors(void)
{
	GString *errors = NULL;
	gchar *config_error = NULL;
	gchar *preset_error = NULL;
	gchar *playlist_error = NULL;

	if (!config_save_shutdown_ok())
	{
		config_error = config_save_shutdown_error();
		errors = g_string_new("Configuration:\n");
		g_string_append(errors, config_error ? config_error :
				"Failed to save configuration");
		g_string_append(errors, "\n\n");
		g_free(config_error);
	}
	preset_error = equalizerwin_shutdown_error();
	if (preset_error)
	{
		if (!errors)
			errors = g_string_new("");
		g_string_append_printf(errors, "Equalizer presets:\n%s\n\n",
				       preset_error);
		g_free(preset_error);
	}
	playlist_error = playlist_persist_shutdown_error();
	if (playlist_error)
	{
		if (!errors)
			errors = g_string_new("");
		g_string_append_printf(errors, "Playlist:\n%s\n\n",
				       playlist_error);
		g_free(playlist_error);
	}
	return errors ? g_string_free(errors, FALSE) : NULL;
}

static void shutdown_finish(void)
{
	gint64 started;

	if (shutdown_state == SHUTDOWN_FINISHING)
		return;
	shutdown_state = SHUTDOWN_FINISHING;
	if (shutdown_tick_id)
	{
		g_source_remove(shutdown_tick_id);
		shutdown_tick_id = 0;
	}
	xmms_trace_stage_waited("config.disk-write.end",
				shutdown_disk_started);
	playlist_persist_stop();
	started = g_get_monotonic_time();
	vis_host_lifecycle_shutdown();
	cleanup_ctrlsocket();
	playlist_stop_get_info_thread();
	playlist_clear();
	cleanup_plugins();
	config_save_shutdown_cleanup();
	sm_cleanup();
	xmms_trace_stage_waited("shutdown.teardown", started);
	exit(0);
}

static void shutdown_retry_clicked(gpointer data)
{
	(void) data;
	if (shutdown_state != SHUTDOWN_WAITING)
		return;
	shutdown_state = SHUTDOWN_DRAINING;
	config_save_shutdown_retry();
	equalizerwin_shutdown_retry();
	playlist_persist_shutdown_retry();
	shutdown_tick_id = g_timeout_add(10, shutdown_tick, NULL);
}

static void shutdown_exit_clicked(gpointer data)
{
	(void) data;
	shutdown_finish();
}

static gboolean shutdown_tick(gpointer data)
{
	gchar *errors;

	(void) data;
	shutdown_tick_id = 0;
	if (shutdown_state != SHUTDOWN_DRAINING)
		return G_SOURCE_REMOVE;
	if (config_save_shutdown_pending() ||
	    equalizerwin_shutdown_pending() ||
	    playlist_persist_shutdown_pending() ||
	    vis_host_lifecycle_shutdown_pending())
	{
		shutdown_tick_id = g_timeout_add(10, shutdown_tick, NULL);
		return G_SOURCE_REMOVE;
	}
	errors = shutdown_collect_errors();
	if (errors)
	{
		gchar *message;

		shutdown_state = SHUTDOWN_WAITING;
		message = g_strdup_printf(
			_("XMMS could not save some settings before exiting:\n\n"
			  "%s\nChoose Retry to try again, or Exit Anyway to "
			  "close. The last valid saved files remain on disk."),
			errors);
		g_free(errors);
		config_save_ui_show_shutdown_error(message,
						   shutdown_retry_clicked,
						   shutdown_exit_clicked,
						   NULL);
		g_free(message);
		return G_SOURCE_REMOVE;
	}
	shutdown_finish();
	return G_SOURCE_REMOVE;
}

void mainwin_quit_cb(void)
{
	if (shutdown_state != SHUTDOWN_IDLE)
		return;
	shutdown_state = SHUTDOWN_DRAINING;
	{
		CvrLayoutPlugin cvr;
		gint x = 0, y = 0, skin_w = 0, skin_h = 0;

		if (cvr_layout_resolve_plugin(&cvr) &&
		    cvr.get_geometry &&
		    cvr.get_geometry(&x, &y, &skin_w, &skin_h))
		{
			WindowPositionMeta *meta =
				&cfg.position_meta[
					WINDOW_RECOVERY_ROLE_COVER];
			gboolean enlarged = cfg.enlarge_view_active;
			gboolean recovered = meta->recovery_present;

			if (enlarged)
			{
				x = recovered ? meta->recovery_x :
					cfg.cover_x;
				y = recovered ? meta->recovery_y :
					cfg.cover_y;
			}
			cfg.enlarge_view_active = FALSE;
			cfg.cover_apply_recovery = recovered;
			cvr.apply_geometry(x, y, skin_w, skin_h);
			cfg.cover_apply_recovery = FALSE;
			cfg.enlarge_view_active = enlarged;
		}
	}
	xmms_quitting = TRUE;
	xmms_trace_stage("shutdown.begin", NULL);
	settings_sync_stop();
	ctrlsocket_begin_shutdown();
	window_placement_cancel_pending();
	input_stop();
	xmms_work_shutdown_windows();
	if (equalizerwin)
		gtk_widget_hide(equalizerwin);
	if (playlistwin)
		gtk_widget_hide(playlistwin);
	if (mainwin)
		gtk_widget_hide(mainwin);
	if (mainwin_timeout_tag)
	{
		g_source_remove(mainwin_timeout_tag);
		mainwin_timeout_tag = 0;
	}
	util_set_cursor(NULL);
	shutdown_disk_started = g_get_monotonic_time();
	xmms_trace_stage("config.disk-write.begin", NULL);
	save_config();
	config_save_begin_shutdown();
	equalizerwin_shutdown_begin();
	playlist_persist_begin_shutdown();
	vis_host_lifecycle_shutdown_begin();
	shutdown_tick_id = g_timeout_add(10, shutdown_tick, NULL);
}

void mainwin_destroy(GtkWidget * widget, gpointer data)
{
	mainwin_quit_cb();
}

static void mainwin_paint_titlebar(cairo_t *cr, int focus)
{
	if (focus || !cfg.dim_titlebar)
		skin_draw_pixmap(cr, SKIN_TITLEBAR,
				 27, 29 * cfg.player_shaded, 0, 0, 275, 14);
	else
		skin_draw_pixmap(cr, SKIN_TITLEBAR,
				 27, (27 * cfg.player_shaded) + 15, 0, 0, 275, 14);
}

void draw_mainwin_titlebar(int focus)
{
	cairo_t *cr = cairo_create(mainwin_bg);

	mainwin_paint_titlebar(cr, focus);
	cairo_destroy(cr);
}

void player_paint_bg(SkinnedWindow * sw, cairo_t * cr)
{
	(void) sw;

	skin_draw_pixmap(cr, SKIN_MAIN, 0, 0, 0, 0, 275,
			 cfg.player_shaded ? 14 : 116);
	mainwin_paint_titlebar(cr, mainwin_focus);
}

void mainwin_restore_background(gint x, gint y, gint width, gint height)
{
	cairo_t *cr;

	if (!mainwin_bg)
		return;
	cr = cairo_create(mainwin_bg);
	cairo_rectangle(cr, x, y, width, height);
	cairo_clip(cr);
	skin_draw_pixmap(cr, SKIN_MAIN, x, y, x, y, width, height);
	if (y < 14)
		mainwin_paint_titlebar(cr, mainwin_focus);
	cairo_destroy(cr);
	widget_queue_draw_area(mainwin_area_widget(), x, y, width, height,
			       cfg.doublesize + 1);
}

gboolean mainwin_drop(GtkDropTarget * target, const GValue * value,
			     gdouble x, gdouble y, gpointer user_data)
{
	gchar *text = xmms_drop_text(value);

	if (!text)
		return FALSE;

	playlist_clear();
	playlist_add_url_string(text);
	playlist_play();
	g_free(text);
	return TRUE;
}
