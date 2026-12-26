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

#ifndef XMMS_JTF_VIEW_H
#define XMMS_JTF_VIEW_H

#include "xmms.h"

typedef struct _JtfSearchView JtfSearchView;
typedef void (*JtfSearchViewCallback)(JtfSearchView *view,
				      gpointer user_data);

JtfSearchView *jtf_search_view_new(GtkWidget *entry);
GtkWidget *jtf_search_view_widget(JtfSearchView *view);
void jtf_search_view_set_callbacks(JtfSearchView *view,
				   JtfSearchViewCallback selection_changed,
				   JtfSearchViewCallback activated,
				   gpointer user_data);
void jtf_search_view_free(JtfSearchView *view);
void jtf_search_view_refresh(JtfSearchView *view, gboolean keep_scroll);
void jtf_search_view_select_current(JtfSearchView *view);
gint jtf_search_view_selected_position(JtfSearchView *view);
guint64 jtf_search_view_selected_id(JtfSearchView *view);
gboolean jtf_search_view_has_selection(JtfSearchView *view);
void jtf_search_view_move_selection(JtfSearchView *view, gint step);
void jtf_search_view_scroll_into_view(JtfSearchView *view);

#endif
