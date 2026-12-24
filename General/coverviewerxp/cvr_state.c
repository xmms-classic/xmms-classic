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
#include "cvr_cache.h"
#include "cvr_draw.h"
#include "cvr_frame.h"
#include "cvr_scale.h"
#include "cvr_title.h"
#include "cvr_paths.h"
#include "cvr_resize.h"

#include <string.h>

#include "libxmms/xmmsctrl.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/main.h"

CvrState *cvr_state_new(void)
{
	CvrState *st = g_new0(CvrState, 1);

	st->session = -1;
	st->active_line = -1;
	st->redraw_full_pending = TRUE;
	cvr_config_load(&st->cfg);
	return st;
}

void cvr_state_free(CvrState *st)
{
	if (!st)
		return;
	g_clear_pointer(&st->paint_backing, cairo_surface_destroy);
	cvr_resize_cancel(st);
	cvr_resize_clear_cache(st);
	g_free(st->current_file);
	cvr_track_info_free(st->info);
	cvr_cover_list_free(st->covers);
	g_clear_object(&st->cover_pixbuf);
	g_clear_object(&st->scaled_cover);
	cvr_thumb_cache_invalidate(st);
	cvr_lyrics_icon_cache_clear(st);
	cvr_chrome_cache_clear(st);
	cvr_frame_tiles_clear(st);
	g_free(st->lyrics_path);
	cvr_lrc_free(st->lrc);
	cvr_config_clear(&st->cfg);
	g_free(st);
}

static gchar *format_title(const CvrState *st)
{
	const gchar *fmt = st->cfg.title_format && *st->cfg.title_format ?
		st->cfg.title_format : "%t (%s : %a)";
	const gchar *p;
	const gchar *title = st->info && st->info->title ? st->info->title : NULL;
	const gchar *artist = st->info && st->info->artist ? st->info->artist : "";
	const gchar *album = st->info && st->info->album ? st->info->album : "";
	const gchar *track = st->info && st->info->track ? st->info->track : "";
	const gchar *fallback = NULL;
	GString *out;

	if (!st->info && !st->current_file)
		return g_strdup(CVR_NAME);
	if (!title && st->current_file)
		fallback = st->current_file;
	title = title ? title : (fallback ? fallback : CVR_NAME);
	out = g_string_new(NULL);
	for (p = fmt; *p; p++)
	{
		if (*p != '%')
		{
			g_string_append_c(out, *p);
			continue;
		}
		p++;
		if (*p == 't')
			g_string_append(out, title);
		else if (*p == 's')
			g_string_append(out, artist);
		else if (*p == 'a')
			g_string_append(out, album);
		else if (*p == 'n')
			g_string_append(out, track);
		else if (*p == '%')
			g_string_append_c(out, '%');
		else if (*p)
		{
			g_string_append_c(out, '%');
			g_string_append_c(out, *p);
		}
	}
	return g_string_free(out, FALSE);
}

gchar *cvr_window_title_text(const CvrState *st)
{
	return format_title(st);
}

void cvr_window_redraw(CvrState *st)
{
	if (!st)
		return;
	st->redraw_full_pending = TRUE;
	st->redraw_area_pending = FALSE;
	if (st->area)
		gtk_widget_queue_draw(st->area);
}

void cvr_window_redraw_area(CvrState *st, gint x, gint y, gint w, gint h)
{
	GdkRectangle r = { x, y, w, h };

	if (!st || !st->area || w <= 0 || h <= 0)
		return;
	if (st->redraw_full_pending || !st->redraw_area_pending)
		st->redraw_area = r;
	else
		gdk_rectangle_union(&st->redraw_area, &r, &st->redraw_area);
	st->redraw_area_pending = TRUE;
	gtk_widget_queue_draw(st->area);
}

gint cvr_window_skin_scale(CvrState *st)
{
	if (!st || !st->cfg.skinned || !skin)
		return 1;
	return MAX(cfg.doublesize + 1, 1);
}

gdouble cvr_window_lscale(CvrState *st)
{
	if (!st || !st->cfg.skinned || !skin)
		return 1.0;
	return util_to_logical_scale(cvr_window_skin_scale(st));
}

void cvr_window_apply_skin_size(CvrState *st, gint skin_w, gint skin_h)
{
	gint s = cvr_window_skin_scale(st);
	gboolean skinned = st->cfg.skinned && skin != NULL;

	cvr_frame_clamp_size(&skin_w, &skin_h);
	st->cfg.window_width = skin_w;
	st->cfg.window_height = skin_h;
	if (!st->window)
		return;
	if (skinned)
		util_set_default_window_size(GTK_WINDOW(st->window),
					     skin_w * s, skin_h * s);
	else
		gtk_window_set_default_size(GTK_WINDOW(st->window), skin_w,
					    skin_h);
	cvr_window_redraw(st);
}

void cvr_window_apply_min_size(CvrState *st)
{
	gint s;
	gboolean skinned;

	if (!st || !st->area)
		return;
	s = cvr_window_skin_scale(st);
	skinned = st->cfg.skinned && skin != NULL;
	if (skinned)
		gtk_widget_set_size_request(st->area,
					    util_to_logical(CVR_MIN_WIDTH * s),
					    util_to_logical(CVR_MIN_HEIGHT * s));
	else
		gtk_widget_set_size_request(st->area, CVR_MIN_WIDTH,
					    CVR_MIN_HEIGHT);
}

void cvr_window_apply_default_size(CvrState *st)
{
	st->last_skin_scale = cvr_window_skin_scale(st);
	cvr_window_apply_min_size(st);
	cvr_window_apply_skin_size(st, st->cfg.window_width,
				   st->cfg.window_height);
}

void cvr_window_capture_default_size(CvrState *st)
{
	gint width = 0, height = 0;
	gdouble lscale = cvr_window_lscale(st);

	gtk_window_get_default_size(GTK_WINDOW(st->window), &width, &height);
	if (width > 0)
		st->cfg.window_width = MAX(1, (gint) (width / lscale + 0.5));
	if (height > 0)
		st->cfg.window_height = MAX(1, (gint) (height / lscale + 0.5));
}

void cvr_window_save_config(CvrState *st)
{
	if (!st)
		return;
	if (st->window && gtk_widget_get_mapped(st->window))
	{
		gint x, y;

		cvr_window_capture_default_size(st);
		widget_surface_root_origin(st->window, &x, &y);
		st->cfg.window_x = x;
		st->cfg.window_y = y;
	}
	cvr_config_save(&st->cfg);
}

void cvr_window_reload_cover(CvrState *st)
{
	GdkPixbuf *pixbuf = NULL;
	guint count = st->covers ? st->covers->paths->len : 0;

	g_clear_object(&st->scaled_cover);
	g_clear_object(&st->cover_pixbuf);
	cvr_resize_clear_cache(st);
	st->scaled_w = 0;
	st->scaled_h = 0;
	if (count > 0)
	{
		if (st->cover_index >= count)
			st->cover_index = 0;
		pixbuf = cvr_pixbuf_from_file(
			g_ptr_array_index(st->covers->paths, st->cover_index));
	}
	if (!pixbuf && st->info && st->info->cover)
		pixbuf = cvr_pixbuf_from_bytes(st->info->cover);
	if (!pixbuf && st->cfg.empty_picture)
		pixbuf = cvr_pixbuf_from_file(st->cfg.empty_picture);
	st->cover_pixbuf = pixbuf;
	if (st->window)
	{
		if (st->cfg.auto_hide && count == 0 &&
		    !(st->info && st->info->cover))
			gtk_widget_set_visible(st->window, FALSE);
		else
			gtk_widget_set_visible(st->window, TRUE);
	}
	cvr_window_redraw(st);
}

void cvr_window_reload_lyrics(CvrState *st)
{
	cvr_lrc_free(st->lrc);
	st->lrc = NULL;
	g_free(st->lyrics_path);
	st->lyrics_path = NULL;
	st->active_line = -1;
	st->lyrics_scroll = 0;
	if (st->info)
	{
		st->lyrics_path = cvr_lyrics_file_path(st->info->artist,
						       st->info->title);
		if (g_file_test(st->lyrics_path, G_FILE_TEST_IS_REGULAR))
			st->lrc = cvr_lrc_parse_file(st->lyrics_path);
	}
	cvr_window_redraw(st);
}

void cvr_window_update_track(CvrState *st, const gchar *file,
			     const gchar *title)
{
	g_free(st->current_file);
	st->current_file = file ? g_strdup(file) : NULL;
	cvr_track_info_free(st->info);
	st->info = NULL;
	if (file && *file)
		st->info = cvr_track_info_from_file(file);
	else if (title && *title)
		st->info = cvr_track_info_from_title(title);
	cvr_cover_list_free(st->covers);
	st->covers = cvr_covers_find(st->info, file, st->cfg.cover_directory,
				     st->cfg.cover_keywords);
	cvr_thumb_cache_invalidate(st);
	st->cover_index = 0;
	st->slide_elapsed_ms = 0;
	cvr_title_reset(st);
	cvr_window_reload_cover(st);
	cvr_window_reload_lyrics(st);
}

void cvr_window_refresh_covers(CvrState *st)
{
	cvr_cover_list_free(st->covers);
	st->covers = cvr_covers_find(st->info, st->current_file, st->cfg.cover_directory, st->cfg.cover_keywords);
	if (st->covers->paths->len == 0 || st->cover_index >= st->covers->paths->len)
		st->cover_index = 0;
	st->slide_elapsed_ms = 0;
	cvr_thumb_cache_invalidate(st);
	cvr_window_reload_cover(st);
}

void cvr_window_apply_config(CvrState *st)
{
	cvr_ensure_dir(st->cfg.cover_directory);
	{
		gchar *lyrics_dir = cvr_lyrics_directory();
		cvr_ensure_dir(lyrics_dir);
		g_free(lyrics_dir);
	}
	if (st->window)
	{
		cvr_window_apply_default_size(st);
		if (st->cfg.fullscreen)
			gtk_window_fullscreen(GTK_WINDOW(st->window));
		else
			gtk_window_unfullscreen(GTK_WINDOW(st->window));
	}
	cvr_window_refresh_covers(st);
	cvr_window_reload_lyrics(st);
	cvr_window_save_config(st);
}

void cvr_window_toggle_fullscreen(CvrState *st)
{
	st->cfg.fullscreen = !st->cfg.fullscreen;
	if (st->window)
	{
		if (st->cfg.fullscreen)
			gtk_window_fullscreen(GTK_WINDOW(st->window));
		else
			gtk_window_unfullscreen(GTK_WINDOW(st->window));
	}
	cvr_window_save_config(st);
	cvr_window_redraw(st);
	cvr_window_check_size(st);
}

void cvr_window_set_cover(CvrState *st, guint index)
{
	if (!st->covers || index >= st->covers->paths->len)
		return;
	st->cover_index = index;
	st->slide_elapsed_ms = 0;
	cvr_window_reload_cover(st);
}

void cvr_window_next_cover(CvrState *st, gint delta)
{
	guint count = st->covers ? st->covers->paths->len : 0;

	if (count == 0)
		return;
	if (delta < 0)
		st->cover_index = (st->cover_index + count - 1) % count;
	else
		st->cover_index = (st->cover_index + 1) % count;
	st->slide_elapsed_ms = 0;
	cvr_window_reload_cover(st);
}

void cvr_window_toggle_lyrics(CvrState *st)
{
	if (!st->cfg.lyrics_enabled)
		return;
	st->lyrics_visible = !st->lyrics_visible;
	cvr_window_redraw(st);
}

void cvr_window_scroll_lyrics(CvrState *st, gint delta)
{
	guint count = st->lrc && st->lrc->lines ? st->lrc->lines->len : 0;
	gint value;

	if (!st->lyrics_visible || count == 0)
		return;
	value = st->lyrics_scroll + delta;
	if (value < 0)
		value = 0;
	if (value >= (gint) count)
		value = (gint) count - 1;
	if (value != st->lyrics_scroll)
	{
		st->lyrics_scroll = value;
		cvr_window_redraw(st);
	}
}

void cvr_transport_prev(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_playlist_prev(st->session);
}

void cvr_transport_next(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_playlist_next(st->session);
}

void cvr_transport_play(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_play(st->session);
}

void cvr_transport_pause(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_pause(st->session);
}

void cvr_transport_stop(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_stop(st->session);
}

void cvr_transport_show_xmms(CvrState *st, gboolean show)
{
	if (st->session >= 0)
		xmms_remote_main_win_toggle(st->session, show);
}

void cvr_transport_eject(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_eject(st->session);
}

void cvr_transport_toggle_shuffle(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_toggle_shuffle(st->session);
}

void cvr_transport_toggle_repeat(CvrState *st)
{
	if (st->session >= 0)
		xmms_remote_toggle_repeat(st->session);
}
