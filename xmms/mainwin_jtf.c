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

#include "main_internal.h"
#include "jtf_search.h"

static GtkWidget *mainwin_jtf = NULL;

static void mainwin_jump_to_file_destroyed(GtkWidget * window,
					   gpointer userdata)
{
	mainwin_jtf = NULL;
	mainwin_playlist_dialog_destroyed(window, userdata);
}

static void mainwin_jump_to_file_real(MainwinPlaylistDialog * dialog)
{
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->search_list));
	if (pos < 0)
		return;
	if (get_input_playing())
		input_stop();
	playlist_set_position(pos);
	playlist_play();
	gtk_window_destroy(dialog->window);
}

void mainwin_jtf_set_qbtn_label(GtkListBox * list, GtkWidget * button)
{
	const char *label = _("Queue");
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(list));
	if (pos >= 0 && playlist_is_position_queued(pos))
		label = _("Unqueue");
	gtk_button_set_label(GTK_BUTTON(button), label);
}

static void mainwin_jump_to_file_row_selected(GtkListBox * list,
					      GtkListBoxRow * row,
					      gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	mainwin_jtf_set_qbtn_label(list, dialog->queue_button);
}

static void mainwin_jump_to_file_row_activated(GtkListBox * list,
					       GtkListBoxRow * row,
					       gpointer userdata)
{
	mainwin_jump_to_file_real(userdata);
}

static void mainwin_jump_to_file_jump_cb(GtkButton * widget, gpointer userdata)
{
	mainwin_jump_to_file_real(userdata);
}

void mainwin_jump_to_file_refresh(MainwinPlaylistDialog * dialog,
				  gboolean keep_scroll)
{
	GPtrArray *rows, *entries;
	JtfSearchEntry *search;
	GArray *positions;
	gdouble value = 0;
	gint prev_focus;
	guint i;

	if (keep_scroll)
		value = mainwin_list_scroll_value(dialog->search_list);
	prev_focus = mainwin_list_row_pos(gtk_list_box_get_selected_row(
						  dialog->search_list));

	rows = playlist_snapshot_rows();
	search = g_new0(JtfSearchEntry, rows->len);
	for (i = 0; i < rows->len; i++)
	{
		PlaylistRow *row = g_ptr_array_index(rows, i);

		search[i].title = row->title;
		search[i].filename = row->filename;
	}
	positions = jtf_search_positions(search, rows->len,
					 gtk_editable_get_text(
						 GTK_EDITABLE(dialog->entry)));
	g_free(search);

	entries = mainwin_list_entries_from_snapshot(
		rows, positions, MAINWIN_LIST_PLAYLIST_POSITION);
	g_array_free(positions, TRUE);
	playlist_rows_free(rows);

	if (cfg.sort_jump_to_file)
		g_ptr_array_sort(entries, mainwin_list_entry_compare);

	mainwin_list_fill(dialog->search_list, entries, prev_focus);
	g_ptr_array_free(entries, TRUE);
	if (keep_scroll)
		mainwin_list_scroll_restore(dialog->search_list, value, FALSE);
}

void mainwin_jump_to_file_edit_cb(GtkWidget * widget, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	mainwin_jump_to_file_refresh(dialog, FALSE);
	mainwin_list_scroll_into_view(dialog->search_list);
}

void mainwin_jump_to_file_queue_toggle(gint pos,
				       MainwinPlaylistDialog * dialog)
{
	playlist_queue_position(pos);
	if (gtk_editable_get_text(GTK_EDITABLE(dialog->entry))[0] != '\0')
	{
		gtk_editable_delete_text(GTK_EDITABLE(dialog->entry), 0, -1);
	}
	else
	{
		mainwin_jump_to_file_refresh(dialog, TRUE);
		if (dialog->queue_list)
			mainwin_queue_manager_queue_refresh(dialog);
	}
}

void mainwin_jump_to_file_queue_cb(GtkButton * widget, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->search_list));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(pos, dialog);
	mainwin_jtf_set_qbtn_label(dialog->search_list,
				   GTK_WIDGET(widget));
}

void mainwin_jump_to_file(void)
{
	GtkWidget *vbox, *scrollwin, *clist, *sep, *bbox, *jump, *queue, *cancel, *edit, *search_label, *hbox;
	GtkListBox *list;
	MainwinPlaylistDialog *dialog;

	mainwin_jtf = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_jtf), _("Jump to file"));
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_jtf),
				     GTK_WINDOW(mainwin));
	gtk_widget_set_margin_start(mainwin_jtf, 10);
	gtk_widget_set_margin_end(mainwin_jtf, 10);
	gtk_widget_set_margin_top(mainwin_jtf, 10);
	gtk_widget_set_margin_bottom(mainwin_jtf, 10);
	gtk_window_set_default_size(GTK_WINDOW(mainwin_jtf), 300, 350);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_jtf), vbox);

	queue = gtk_button_new_with_label(_("Queue"));

	clist = gtk_list_box_new();
	list = GTK_LIST_BOX(clist);
	gtk_list_box_set_selection_mode(list, GTK_SELECTION_SINGLE);
	gtk_widget_set_focusable(clist, TRUE);

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	gtk_box_append(GTK_BOX(vbox), hbox);
	gtk_widget_set_margin_top(hbox, 3);
	gtk_widget_set_margin_bottom(hbox, 3);

	search_label = gtk_label_new(_("Search: "));
	gtk_box_append(GTK_BOX(hbox), search_label);

	edit = gtk_entry_new();
	gtk_editable_set_editable(GTK_EDITABLE(edit), TRUE);
	gtk_box_append(GTK_BOX(hbox), edit);
	gtk_widget_set_hexpand(edit, TRUE);
	gtk_widget_set_margin_start(edit, 3);
	gtk_widget_set_margin_end(edit, 3);

	dialog = mainwin_playlist_dialog_new(GTK_WINDOW(mainwin_jtf), edit, list);
	dialog->queue_button = queue;
	dialog->search_activate = mainwin_jump_to_file_real;
	g_signal_connect(mainwin_jtf, "destroy",
			 G_CALLBACK(mainwin_jump_to_file_destroyed), dialog);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_jump_to_file_edit_cb), dialog);
	widget_connect_key(edit, mainwin_playlist_dialog_keypress, dialog);

	scrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollwin), clist);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrollwin),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrollwin);
	gtk_widget_set_vexpand(scrollwin, TRUE);
	gtk_widget_set_size_request(scrollwin, 330, 200);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(vbox), sep);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	jump = gtk_button_new_with_label(_("Jump"));
	gtk_box_append(GTK_BOX(bbox), jump);
	g_signal_connect(jump, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_jump_cb), dialog);

	gtk_box_append(GTK_BOX(bbox), queue);
	g_signal_connect(queue, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_queue_cb), dialog);

	cancel = gtk_button_new_with_label(_("Close"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_jtf);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_jtf), jump);

	g_signal_connect(clist, "row-selected",
			 G_CALLBACK(mainwin_jump_to_file_row_selected), dialog);
	g_signal_connect(clist, "row-activated",
			 G_CALLBACK(mainwin_jump_to_file_row_activated), dialog);
	widget_connect_key(clist, mainwin_playlist_dialog_keypress, dialog);

	mainwin_jump_to_file_edit_cb(edit, dialog);

	gtk_list_box_select_row(list,
				gtk_list_box_get_row_at_index(list,
							      get_playlist_position()));

	gtk_window_set_modal(GTK_WINDOW(mainwin_jtf), TRUE);
	gtk_widget_show(mainwin_jtf);
	gtk_widget_grab_focus(edit);
}
