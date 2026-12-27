/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#ifndef PLAYLISTWIN_INTERNAL_H
#define PLAYLISTWIN_INTERNAL_H

#include "xmms.h"

enum
{
	ADD_URL, ADD_DIR, ADD_FILE,
	SUB_MISC, SUB_ALL, SUB_CROP, SUB_SELECTED,
	SEL_INV, SEL_ZERO, SEL_ALL,
	MISC_SORT, MISC_FILEINFO, MISC_MISCOPTS, MISC_QUEUE,
	PLIST_NEW, PLIST_SAVE, PLIST_LOAD,
	SEL_LOOKUP, MISC_QUEUE_MANAGER
};

enum
{
	PLAYLISTWIN_SORT_BYTITLE, PLAYLISTWIN_SORT_BYFILENAME,
	PLAYLISTWIN_SORT_BYPATH, PLAYLISTWIN_SORT_BYDATE,
	PLAYLISTWIN_SORT_SEL_BYTITLE, PLAYLISTWIN_SORT_SEL_BYFILENAME,
	PLAYLISTWIN_SORT_SEL_BYPATH, PLAYLISTWIN_SORT_SEL_BYDATE,
	PLAYLISTWIN_SORT_RANDOMIZE, PLAYLISTWIN_SORT_REVERSE,
	PLAYLISTWIN_SORT_SEL_RANDOMIZE,
};

enum
{
	PLAYLISTWIN_REMOVE_DEAD_FILES, PLAYLISTWIN_PHYSICALLY_DELETE
};

extern cairo_surface_t *playlistwin_bg;
extern GtkWidget *playlistwin_area;
extern GList *playlistwin_wlist;
extern PlayList_List *playlistwin_list;
extern PButton *playlistwin_shade, *playlistwin_close;
extern PlaylistSlider *playlistwin_slider;
extern TextBox *playlistwin_time_min, *playlistwin_time_sec;
extern TextBox *playlistwin_info, *playlistwin_sinfo;
extern SButton *playlistwin_srew, *playlistwin_splay;
extern SButton *playlistwin_spause, *playlistwin_sstop;
extern SButton *playlistwin_sfwd, *playlistwin_seject;
extern SButton *playlistwin_sscroll_up, *playlistwin_sscroll_down;
extern GSimpleActionGroup *playlistwin_menu_actions;
extern GMenu *playlistwin_sort_menu, *playlistwin_sub_menu;
extern GMenu *playlistwin_popup_menu;
extern GtkWidget *playlistwin_sort_popover, *playlistwin_sub_popover;
extern GtkWidget *playlistwin_popup_popover;
extern gint playlistwin_popup_pos;
extern gboolean playlistwin_focus;

void playlistwin_update_info(void);
void playlistwin_update_sinfo(void);
void playlistwin_draw_frame(void);
void playlistwin_resize(int width, int height);
void playlistwin_apply_size(int width, int height);
void playlistwin_resize_grip_begin(int width, int height);
void playlistwin_resize_grip(int width, int height);
void playlistwin_queue_resize(int width, int height);
void playlistwin_create_mask(void);
void playlistwin_create_widgets(void);
void playlistwin_check_pos_current(int pos);
gboolean inside_sensitive_widgets(int x, int y);
void playlistwin_set_shade(gboolean shaded);
void playlistwin_select_all(void);
void playlistwin_select_none(void);
void playlistwin_inverse_selection(void);

void playlistwin_release(GtkWidget * widget, WidgetEvent * event,
			 gpointer callback_data);
void playlistwin_motion(GtkWidget * widget, WidgetEvent * event,
			gpointer callback_data);
void playlistwin_press(GtkWidget * widget, WidgetEvent * event,
		       gpointer callback_data);
gboolean playlistwin_scroll_event(GtkWidget * widget, WidgetEvent * event,
				  gpointer callback_data);
gboolean playlistwin_keypress(GtkWidget * w, WidgetEvent * event,
			      gpointer data);
gboolean playlistwin_drop(GtkDropTarget * target, const GValue * value,
			  gdouble x, gdouble y, gpointer user_data);
void playlistwin_focus_in(GtkWidget * widget, WidgetEvent * event,
			  gpointer callback_data);
void playlistwin_focus_out(GtkWidget * widget, WidgetEvent * event,
			   gpointer callback_data);

void playlistwin_show_filebrowser(void);
void playlistwin_show_dirbrowser(void);
void playlistwin_show_add_url_window(void);
void playlistwin_fileinfo(void);
void playlistwin_show_load_filesel(void);
void playlistwin_show_save_filesel(void);

void playlistwin_popup_handler(int item);
void playlistwin_menu_set_sensitive(const gchar *name, gboolean sensitive);
void playlistwin_set_sensitive_popupmenu(void);
void playlistwin_set_sensitive_sortmenu(void);
void playlistwin_show_sub_misc_menu(void);
void playlistwin_pop_menu(GtkWidget ** slot, GMenu * model,
			  gint x_root, gint y_root);
void playlistwin_sort_menu_callback(gpointer cb_data, guint action,
				    GtkWidget * w);
void playlistwin_sub_menu_callback(gpointer cb_data, guint action,
				   GtkWidget * w);
void playlistwin_popup_menu_callback(gpointer cb_data, guint action,
				     GtkWidget * w);
void playlistwin_build_menus(void);

void playlistwin_physically_delete(void);

#endif
