/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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
#include "xmms.h"
#include "textbox_scroll.h"

static gboolean textbox_scroll_enabled(TextBox * tb)
{
	return tb->tb_is_scrollable && tb->tb_scroll_allowed &&
		tb->tb_scroll_enabled && !tb->tb_is_dragging &&
		tb->tb_widget.visible && tb->tb_widget.owner_visible;
}

void textbox_scroll_stop(TextBox * tb)
{
	if (!tb->tb_timeout_tag)
		return;
	g_source_remove(tb->tb_timeout_tag);
	tb->tb_timeout_tag = 0;
}

static gint textbox_scroll_tick(gpointer data)
{
	TextBox *tb = (TextBox *) data;

	if (!textbox_scroll_enabled(tb))
	{
		tb->tb_timeout_tag = 0;
		return G_SOURCE_REMOVE;
	}
	if (cfg.smooth_title_scroll)
		tb->tb_offset += TEXTBOX_SCROLL_SMOOTH_STEP;
	else
		tb->tb_offset += 5;
	if (tb->tb_offset >= tb->tb_pixmap_width)
		tb->tb_offset -= tb->tb_pixmap_width;
	draw_widget(tb);
	return G_SOURCE_CONTINUE;
}

void textbox_scroll_sync(TextBox * tb)
{
	gint timeout;

	if (!textbox_scroll_enabled(tb))
	{
		textbox_scroll_stop(tb);
		return;
	}
	if (tb->tb_timeout_tag)
		return;
	timeout = cfg.smooth_title_scroll ? TEXTBOX_SCROLL_SMOOTH_TIMEOUT :
		TEXTBOX_SCROLL_TIMEOUT;
	tb->tb_timeout_tag = g_timeout_add(timeout, textbox_scroll_tick, tb);
}

void textbox_scroll_visibility_changed(void *widget)
{
	textbox_scroll_sync((TextBox *) widget);
}
