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
#include "cvr_paths.h"

#include "xmms/general.h"
#include "xmms/plugin.h"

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
	state->session = cvr.xmms_session;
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
