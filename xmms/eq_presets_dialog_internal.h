/*  XMMS - Cross-platform multimedia player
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
#ifndef EQ_PRESETS_DIALOG_INTERNAL_H
#define EQ_PRESETS_DIALOG_INTERNAL_H

#include <gtk/gtk.h>

#include "eq_presets.h"

/* Shared list helpers and file dialogs for the preset dialogs. */
gint eqpresets_name_compare(gconstpointer a, gconstpointer b);
GList *eqpresets_menu_order(const EqPresetStore * store);
gchar *eqpresets_matching_preset(const EqPresetStore * store,
				 void (*capture) (gfloat * preamp,
						  gfloat bands[EQP_BANDS]));
const gchar *eqpresets_list_row_name(GtkListBoxRow * row);
GtkWidget *eqpresets_row_label(const gchar * text);
void eqpresets_list_fill(GtkListBox * listbox, const GList * preset_list);
void eqpresets_list_clear(GtkListBox * listbox);
gchar *eqpresets_file_path(GFile * file);
void eqpresets_show_alert(GtkWindow * parent, const gchar * message,
			  const gchar * detail);
void eqpresets_entry_dialog_show(GtkWidget ** window, GtkWidget ** entry,
				 GtkWindow * parent, const gchar * title,
				 const gchar * action, const gchar * text, GCallback ok);

void eqpresets_group_list_set_changed(GSourceFunc changed);
void eqpresets_group_list_fill(GtkListBox * listbox, EqPresetStore * store);
const gchar *eqpresets_group_list_row_kind(GtkListBoxRow * row);
GMenu *eqpresets_group_list_move_menu(const EqPresetStore * store);

void eqpresets_files_set_changed(GSourceFunc changed);
void eqpresets_files_import(GtkWidget * widget, gpointer data);
void eqpresets_files_export(GtkWidget * widget, gpointer data);

#endif
