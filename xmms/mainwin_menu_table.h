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

#ifndef XMMS_MAINWIN_MENU_TABLE_H
#define XMMS_MAINWIN_MENU_TABLE_H

#include <glib.h>

typedef enum
{
	MAINWIN_MENU_OPTIONS, MAINWIN_MENU_SONGNAME, MAINWIN_MENU_VIS,
	MAINWIN_MENU_GENERAL, MAINWIN_MENU_COUNT
} MainwinMenu;

typedef enum
{
	MAINWIN_MENU_ROW_ROOT, MAINWIN_MENU_ROW_SECTION,
	MAINWIN_MENU_ROW_SUBMENU, MAINWIN_MENU_ROW_SUBMENU_REF,
	MAINWIN_MENU_ROW_END, MAINWIN_MENU_ROW_ITEM
} MainwinMenuRow;

typedef enum
{
	MAINWIN_MENU_KIND_PLAIN, MAINWIN_MENU_KIND_TOGGLE,
	MAINWIN_MENU_KIND_RADIO
} MainwinMenuKind;

typedef struct
{
	MainwinMenuRow row;
	MainwinMenuKind kind;
	MainwinMenu menu;
	MainwinMenu submenu;
	const gchar *id;
	const gchar *label;
	const gchar *accel;
	const gint *value;
	gint item;
	gint base;
} MainwinMenuEntry;

#define MAINWIN_MENU_MAX_DEPTH 8

const MainwinMenuEntry *mainwin_menu_table(gsize *count);
const MainwinMenuEntry *mainwin_menu_find(const gchar *id);
const gchar *mainwin_menu_entry_label(const MainwinMenuEntry *entry);
gboolean mainwin_menu_entry_enabled(const MainwinMenuEntry *entry);
gint mainwin_menu_entry_state(const MainwinMenuEntry *entry);

#endif /* XMMS_MAINWIN_MENU_TABLE_H */
