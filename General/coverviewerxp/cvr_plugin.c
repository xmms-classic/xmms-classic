/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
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
#include "cvr_draw.h"
#include "cvr_paths.h"
#include "cvr_scale.h"

#include "xmms/dock.h"
#include "xmms/general.h"
#include "xmms/plugin.h"
#include "xmms/skin.h"
#include "xmms/main.h"

extern void save_config(void);

static CvrState *state = NULL;
static guint disable_tag;

static void cvr_init(void);
static void cvr_about(void);
static void cvr_configure(void);
static void cvr_cleanup(void);

static GeneralPlugin cvr = {
	NULL,
	NULL,
	0,
	"CoverViewerXP",
	cvr_init,
	cvr_about,
	cvr_configure,
	cvr_cleanup
};

GeneralPlugin *get_gplugin_info(void)
{
	return &cvr;
}

static void cvr_init(void)
{
	gchar *lyrics;

	state = cvr_state_new();
	cvr_ensure_dir(state->cfg.cover_directory);
	lyrics = cvr_lyrics_directory();
	cvr_ensure_dir(lyrics);
	g_free(lyrics);
	cvr_window_create(state);
	cvr_window_reload_cover(state);
}

static gboolean disable_cb(gpointer data)
{
	gint index = g_list_index(get_general_list(), &cvr);

	(void) data;
	disable_tag = 0;
	if (index >= 0)
	{
		enable_general_plugin(index, FALSE);
		save_config();
	}
	return G_SOURCE_REMOVE;
}

GtkWidget *cvr_plugin_get_window(void)
{
	return state ? state->window : NULL;
}

gboolean cvr_plugin_get_window_geometry(gint *x, gint *y,
				       gint *skin_w, gint *skin_h)
{
	gint wx = 0, wy = 0;

	if (!state || !state->window)
		return FALSE;
	dock_get_widget_pos(state->window, &wx, &wy);
	if (x)
		*x = wx;
	if (y)
		*y = wy;
	if (skin_w)
		*skin_w = state->cfg.window_width;
	if (skin_h)
		*skin_h = state->cfg.window_height;
	return TRUE;
}

void cvr_plugin_apply_window_size(gint skin_w, gint skin_h)
{
	if (!state)
		return;
	cvr_window_apply_skin_size(state, skin_w, skin_h);
	state->last_skin_id = skin ? skin_get_id() : 0;
	state->last_skin_scale = cvr_window_skin_scale(state);
}

void cvr_plugin_apply_window_geometry(gint x, gint y, gint skin_w, gint skin_h)
{
	if (!state || !state->window)
		return;
	cvr_plugin_apply_window_size(skin_w, skin_h);
	dock_set_uposition(state->window, x, y);
	if (cfg.enlarge_view_active)
	{
		cvr_window_sync_main(state, x, y);
		cvr_config_save(&state->cfg);
		return;
	}
	if (cfg.cover_apply_recovery)
	{
		state->cfg.has_recovery = TRUE;
		state->cfg.recovery_x = x;
		state->cfg.recovery_y = y;
	}
	else
	{
		state->cfg.window_x = x;
		state->cfg.window_y = y;
		state->cfg.has_recovery = FALSE;
		g_clear_pointer(&state->cfg.recovery_monitor, g_free);
		state->cfg.recovery_relative = FALSE;
	}
	cvr_window_sync_main(state, x, y);
	cvr_config_save(&state->cfg);
}

gboolean cvr_plugin_get_drag_bar(gint *left, gint *top, gint *width,
				 gint *height, gint *scale)
{
	CvrLayout layout;
	gint widget_w, widget_h, skin_w, skin_h, skin_scale, excl;
	gdouble lscale;

	if (!state || !state->window || !left || !top || !width ||
	    !height || !scale)
		return FALSE;
	skin_scale = cvr_window_skin_scale(state);
	lscale = cvr_window_lscale(state);
	widget_w = gtk_widget_get_width(state->window);
	widget_h = gtk_widget_get_height(state->window);
	if (widget_w <= 0 || widget_h <= 0)
	{
		widget_w = state->cfg.window_width * skin_scale;
		widget_h = state->cfg.window_height * skin_scale;
	}
	cvr_skin_size_from_widget(widget_w, widget_h, lscale, &skin_w,
				  &skin_h);
	cvr_layout_compute(state, skin_w, skin_h, &layout);
	excl = layout.frame_right;
	if (layout.title_h && state->cfg.lyrics_enabled)
		excl += 20;
	*left = 0;
	*top = 0;
	*width = MAX(0, skin_w - excl) * skin_scale;
	*height = MAX(layout.frame_top + layout.title_h, 1) * skin_scale;
	*scale = skin_scale;
	return *width > 0 && *height > 0;
}

void cvr_request_disable(void)
{
	/* Cleanup frees the window and its event data. Let GTK finish dispatch. */
	if (state && !disable_tag)
		disable_tag = g_idle_add(disable_cb, NULL);
}

static void cvr_cleanup(void)
{
	g_clear_handle_id(&disable_tag, g_source_remove);
	if (!state)
		return;
	cvr_window_destroy(state);
	cvr_state_free(state);
	state = NULL;
}

static void cvr_about(void)
{
	CvrState *target = state;

	if (!target)
		target = cvr_state_new();
	cvr_dialogs_about(target);
}

static void cvr_configure(void)
{
	CvrState *target = state;

	if (!target)
		target = cvr_state_new();
	cvr_dialogs_settings(target);
}
