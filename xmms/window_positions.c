/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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
#include "dock.h"
#include "util_scale.h"
#include "window_positions.h"
#include <string.h>

static void role_intended(const struct Config *cfg, WindowRecoveryRole role,
			  gint *x, gint *y)
{
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		*x = cfg->equalizer_x;
		*y = cfg->equalizer_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		*x = cfg->playlist_x;
		*y = cfg->playlist_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		*x = cfg->cover_x;
		*y = cfg->cover_y;
	}
	else
	{
		*x = cfg->player_x;
		*y = cfg->player_y;
	}
}

static void set_role_intended(struct Config *cfg, WindowRecoveryRole role,
			      gint x, gint y)
{
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		cfg->equalizer_x = x;
		cfg->equalizer_y = y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		cfg->playlist_x = x;
		cfg->playlist_y = y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		cfg->cover_x = x;
		cfg->cover_y = y;
	}
	else
	{
		cfg->player_x = x;
		cfg->player_y = y;
	}
}

void window_positions_get_display(const struct Config *cfg,
				  WindowRecoveryRole role,
				  gint *x, gint *y)
{
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		*x = cfg->equalizer_display_x;
		*y = cfg->equalizer_display_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		*x = cfg->playlist_display_x;
		*y = cfg->playlist_display_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		*x = cfg->cover_display_x;
		*y = cfg->cover_display_y;
	}
	else
	{
		*x = cfg->player_display_x;
		*y = cfg->player_display_y;
	}
}

void window_positions_set_display(struct Config *cfg,
				  WindowRecoveryRole role, gint x, gint y)
{
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		cfg->equalizer_display_x = x;
		cfg->equalizer_display_y = y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		cfg->playlist_display_x = x;
		cfg->playlist_display_y = y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		cfg->cover_display_x = x;
		cfg->cover_display_y = y;
		cfg->cover_display_valid = TRUE;
	}
	else
	{
		cfg->player_display_x = x;
		cfg->player_display_y = y;
	}
}

static gboolean monitor_workarea(GdkMonitor *monitor, WindowRect *rect,
				 gchar **connector)
{
	GdkRectangle area;
	const gchar *name;

	if (!monitor)
		return FALSE;
	area = util_monitor_device_workarea(monitor, NULL);
	if (area.width <= 0 || area.height <= 0)
		return FALSE;
	*rect = (WindowRect) { area.x, area.y, area.width, area.height };
	name = gdk_monitor_get_connector(monitor);
	*connector = name && *name ? g_strdup(name) : NULL;
	return TRUE;
}

static gboolean find_monitor_for_point(gint px, gint py, gchar **connector,
				       gint *rel_x, gint *rel_y)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *monitors;
	guint n, i;
	gint best_dist = G_MAXINT;
	WindowRect best = { 0 };
	gchar *best_conn = NULL;
	gboolean found = FALSE;

	*connector = NULL;
	if (!display)
		return FALSE;
	monitors = gdk_display_get_monitors(display);
	n = monitors ? g_list_model_get_n_items(monitors) : 0;
	for (i = 0; i < n; i++)
	{
		GdkMonitor *monitor = g_list_model_get_item(monitors, i);
		WindowRect wa;
		gchar *conn = NULL;
		gint dx, dy, dist;

		if (!monitor_workarea(monitor, &wa, &conn))
		{
			g_clear_object(&monitor);
			continue;
		}
		g_clear_object(&monitor);
		dx = 0;
		dy = 0;
		if (px < wa.x)
			dx = wa.x - px;
		else if (px >= wa.x + wa.width)
			dx = px - (wa.x + wa.width - 1);
		if (py < wa.y)
			dy = wa.y - py;
		else if (py >= wa.y + wa.height)
			dy = py - (wa.y + wa.height - 1);
		dist = dx * dx + dy * dy;
		if (!found || dist < best_dist)
		{
			found = TRUE;
			best_dist = dist;
			best = wa;
			g_free(best_conn);
			best_conn = conn;
		}
		else
			g_free(conn);
	}
	if (!found || !best_conn)
	{
		g_free(best_conn);
		return FALSE;
	}
	*connector = best_conn;
	*rel_x = px - best.x;
	*rel_y = py - best.y;
	return TRUE;
}

static void update_hint(const WindowPositionMeta *meta, gboolean recovery,
			gint x, gint y)
{
	WindowPositionMeta *m = (WindowPositionMeta *) meta;
	gchar *conn = NULL;
	gint rel_x = 0, rel_y = 0;

	if (find_monitor_for_point(x, y, &conn, &rel_x, &rel_y))
	{
		if (recovery)
		{
			g_free(m->recovery_monitor);
			m->recovery_monitor = conn;
			m->recovery_relative = TRUE;
			m->recovery_rel_x = rel_x;
			m->recovery_rel_y = rel_y;
			m->recovery_hint_x = x;
			m->recovery_hint_y = y;
			m->recovery_hint_valid = TRUE;
		}
		else
		{
			g_free(m->monitor);
			m->monitor = conn;
			m->relative = TRUE;
			m->rel_x = rel_x;
			m->rel_y = rel_y;
			m->hint_x = x;
			m->hint_y = y;
			m->hint_valid = TRUE;
		}
		return;
	}
	if (recovery)
	{
		g_free(m->recovery_monitor);
		m->recovery_monitor = NULL;
		m->recovery_relative = FALSE;
		m->recovery_hint_valid = FALSE;
	}
	else
	{
		g_free(m->monitor);
		m->monitor = NULL;
		m->relative = FALSE;
		m->hint_valid = FALSE;
	}
}

static void clear_recovery_fields(WindowPositionMeta *meta)
{
	g_free(meta->recovery_monitor);
	meta->recovery_monitor = NULL;
	meta->recovery_relative = FALSE;
	meta->recovery_present = FALSE;
}

void window_positions_clear_recovery(struct Config *cfg,
				     WindowRecoveryRole role)
{
	clear_recovery_fields(&cfg->position_meta[role]);
}

void window_positions_record_configure(struct Config *cfg,
				       WindowRecoveryRole role,
				       gint x, gint y, gboolean moving)
{
	WindowPositionMeta *meta = &cfg->position_meta[role];

	if (!cfg->save_window_position)
		return;
	window_positions_set_display(cfg, role, x, y);
	if (cfg->enlarge_view_active)
		return;
	if (meta->recovery_present)
	{
		if (!moving)
		{
			meta->recovery_x = x;
			meta->recovery_y = y;
		}
		return;
	}
	if (moving)
		return;
	set_role_intended(cfg, role, x, y);
	update_hint(meta, FALSE, x, y);
}

void window_positions_record_move(struct Config *cfg,
				  WindowRecoveryRole role, gint x, gint y)
{
	WindowPositionMeta *meta = &cfg->position_meta[role];

	if (!cfg->save_window_position)
		return;
	window_positions_set_display(cfg, role, x, y);
	if (cfg->enlarge_view_active)
		return;
	set_role_intended(cfg, role, x, y);
	clear_recovery_fields(meta);
	update_hint(meta, FALSE, x, y);
}

void window_positions_record_recovery(struct Config *cfg,
				      WindowRecoveryRole role,
				      gint x, gint y)
{
	WindowPositionMeta *meta = &cfg->position_meta[role];

	if (!cfg->save_window_position)
		return;
	window_positions_set_display(cfg, role, x, y);
	meta->recovery_present = TRUE;
	meta->recovery_x = x;
	meta->recovery_y = y;
	update_hint(meta, TRUE, x, y);
}

static gboolean resolve_hint(gint abs_x, gint abs_y, const gchar *monitor,
			     gboolean relative, gint rel_x, gint rel_y,
			     gint *out_x, gint *out_y)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *monitors;
	guint n, i;

	if (!relative || !monitor || !*monitor || !display)
		return FALSE;
	monitors = gdk_display_get_monitors(display);
	n = monitors ? g_list_model_get_n_items(monitors) : 0;
	for (i = 0; i < n; i++)
	{
		GdkMonitor *m = g_list_model_get_item(monitors, i);
		const gchar *name = m ? gdk_monitor_get_connector(m) : NULL;

		if (name && g_strcmp0(name, monitor) == 0)
		{
			WindowRect wa;
			gchar *conn = NULL;

			if (monitor_workarea(m, &wa, &conn))
			{
				gint scale = gdk_monitor_get_scale_factor(m);

				g_free(conn);
				/* Older hints subtracted the logical work-area origin. */
				if (scale > 1 && abs_x - rel_x == wa.x / scale &&
				    abs_y - rel_y == wa.y / scale) {
					rel_x = abs_x - wa.x;
					rel_y = abs_y - wa.y;
				}
				*out_x = wa.x + rel_x;
				*out_y = wa.y + rel_y;
				g_clear_object(&m);
				return TRUE;
			}
		}
		g_clear_object(&m);
	}
	return FALSE;
}

void window_positions_resolve_intended(struct Config *cfg)
{
	gint i;

	for (i = 0; i < WINDOW_POSITION_ROLE_COUNT; i++)
	{
		WindowPositionMeta *m = &cfg->position_meta[i];
		gint x, y, nx, ny;

		role_intended(cfg, (WindowRecoveryRole) i, &x, &y);
		if (m->relative && m->hint_valid &&
		    (x != m->hint_x || y != m->hint_y))
		{
			g_clear_pointer(&m->monitor, g_free);
			m->relative = FALSE;
			m->hint_valid = FALSE;
			update_hint(m, FALSE, x, y);
			continue;
		}
		if (resolve_hint(x, y, m->monitor, m->relative,
				 m->rel_x, m->rel_y, &nx, &ny))
		{
			set_role_intended(cfg, (WindowRecoveryRole) i, nx, ny);
			m->hint_x = nx;
			m->hint_y = ny;
			m->hint_valid = TRUE;
		}
	}
}

void window_positions_remember_intended(struct Config *cfg,
					WindowRecoveryRole role)
{
	WindowPositionMeta *m = &cfg->position_meta[role];
	gint x, y;

	role_intended(cfg, role, &x, &y);
	update_hint(m, FALSE, x, y);
}

void window_positions_resolve_recoveries(struct Config *cfg)
{
	gint i;

	for (i = 0; i < WINDOW_POSITION_ROLE_COUNT; i++)
	{
		WindowPositionMeta *m = &cfg->position_meta[i];

		gint nx, ny;

		if (!m->recovery_present)
			continue;
		if (m->recovery_relative && m->recovery_hint_valid &&
		    (m->recovery_x != m->recovery_hint_x ||
		     m->recovery_y != m->recovery_hint_y))
		{
			g_clear_pointer(&m->recovery_monitor, g_free);
			m->recovery_relative = FALSE;
			m->recovery_hint_valid = FALSE;
			update_hint(m, TRUE, m->recovery_x, m->recovery_y);
			continue;
		}
		if (resolve_hint(m->recovery_x, m->recovery_y,
				 m->recovery_monitor, m->recovery_relative,
				 m->recovery_rel_x, m->recovery_rel_y,
				 &nx, &ny))
		{
			m->recovery_x = nx;
			m->recovery_y = ny;
			m->recovery_hint_x = nx;
			m->recovery_hint_y = ny;
			m->recovery_hint_valid = TRUE;
		}
	}
}

static void drag_end_cb(GtkWidget *widget, gboolean cancelled)
{
	gint i;

	(void) widget;
	if (cancelled || xmms_quitting || !cfg.save_window_position)
		return;
	for (i = 0; i < 3; i++)
	{
		WindowRecoveryRole role = (WindowRecoveryRole) i;
		WindowPositionMeta *meta = &cfg.position_meta[role];
		GtkWidget *w = role == WINDOW_RECOVERY_ROLE_PLAYER ? mainwin :
			role == WINDOW_RECOVERY_ROLE_EQUALIZER ?
			equalizerwin : playlistwin;
		gint x, y, ix, iy;

		if (!w || !gtk_widget_get_mapped(w))
			continue;
		dock_get_widget_pos(w, &x, &y);
		if (!meta->recovery_present)
			role_intended(&cfg, role, &ix, &iy);
		else
		{
			ix = meta->recovery_x;
			iy = meta->recovery_y;
		}
		if (x != ix || y != iy)
			window_positions_record_move(&cfg, role, x, y);
	}
}

void window_positions_register_hooks(void)
{
	dock_set_move_end_callback(drag_end_cb);
}

gboolean window_positions_record_skinned(struct Config *cfg,
					 gint skinned_role,
					 GtkWidget *window,
					 gint x, gint y)
{
	WindowRecoveryRole role;

	if (skinned_role == SKINNED_ROLE_PLAYER)
		role = WINDOW_RECOVERY_ROLE_PLAYER;
	else if (skinned_role == SKINNED_ROLE_EQUALIZER)
		role = WINDOW_RECOVERY_ROLE_EQUALIZER;
	else if (skinned_role == SKINNED_ROLE_PLAYLIST)
		role = WINDOW_RECOVERY_ROLE_PLAYLIST;
	else
		return FALSE;
	window_positions_record_configure(cfg, role, x, y,
					  dock_is_moving(window));
	return TRUE;
}
