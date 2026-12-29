/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_ui.h"
#include "xmms/main.h"
#include "window_positions.h"

void cvr_window_sync_main(CvrState *st, gint x, gint y)
{
	WindowPositionMeta *meta;

	if (!st || !cfg.save_window_position)
		return;
	meta = &cfg.position_meta[WINDOW_RECOVERY_ROLE_COVER];
	cfg.cover_display_x = x;
	cfg.cover_display_y = y;
	cfg.cover_display_valid = TRUE;
	if (cfg.enlarge_view_active)
		return;
	cfg.cover_x = st->cfg.window_x;
	cfg.cover_y = st->cfg.window_y;
	meta->recovery_present = st->cfg.has_recovery;
	meta->recovery_x = st->cfg.recovery_x;
	meta->recovery_y = st->cfg.recovery_y;
	g_free(st->cfg.monitor);
	st->cfg.monitor = g_strdup(meta->monitor);
	st->cfg.relative = meta->relative;
	st->cfg.rel_x = meta->rel_x;
	st->cfg.rel_y = meta->rel_y;
	st->cfg.hint_valid = meta->hint_valid;
	st->cfg.hint_x = meta->hint_x;
	st->cfg.hint_y = meta->hint_y;
	g_free(st->cfg.recovery_monitor);
	st->cfg.recovery_monitor = g_strdup(meta->recovery_monitor);
	st->cfg.recovery_relative = meta->recovery_relative;
	st->cfg.recovery_rel_x = meta->recovery_rel_x;
	st->cfg.recovery_rel_y = meta->recovery_rel_y;
	st->cfg.recovery_hint_valid = meta->recovery_hint_valid;
	st->cfg.recovery_hint_x = meta->recovery_hint_x;
	st->cfg.recovery_hint_y = meta->recovery_hint_y;
}

void cvr_window_commit_move(CvrState *st)
{
	gint x, y;

	if (!st || !st->window)
		return;
	cvr_window_capture_default_size(st);
	if (gtk_widget_get_mapped(st->window))
		widget_surface_root_origin(st->window, &x, &y);
	else
	{
		x = st->cfg.window_x;
		y = st->cfg.window_y;
	}
	if (st->cfg.has_recovery)
	{
		if (x == st->cfg.recovery_x && y == st->cfg.recovery_y)
			return;
	}
	else if (x == st->cfg.window_x && y == st->cfg.window_y)
		return;
	st->cfg.window_x = x;
	st->cfg.window_y = y;
	st->cfg.has_recovery = FALSE;
	g_clear_pointer(&st->cfg.recovery_monitor, g_free);
	st->cfg.recovery_relative = FALSE;
	if (cfg.save_window_position)
		cvr_window_sync_main(st, x, y);
	cvr_config_save(&st->cfg);
}

