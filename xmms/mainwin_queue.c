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

static GtkWidget *mainwin_qm = NULL;

static void mainwin_queue_manager_destroyed(GtkWidget * window,
					    gpointer userdata)
{
	mainwin_qm = NULL;
	mainwin_playlist_dialog_destroyed(window, userdata);
}

static void mainwin_queue_manager_select_row_cb(GtkListBox * list,
						GtkListBoxRow * row,
						gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	mainwin_jtf_set_qbtn_label(dialog->search_list, dialog->queue_button);
}

static void mainwin_queue_manager_activate_search(MainwinPlaylistDialog * dialog)
{
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->search_list));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(pos, dialog);
	mainwin_jtf_set_qbtn_label(dialog->search_list, dialog->queue_button);
}

static void mainwin_queue_manager_remove_selected(MainwinPlaylistDialog * dialog)
{
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->queue_list));
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(
			playlist_get_playlist_position_from_playqueue_position(pos),
			dialog);
}

static void mainwin_queue_manager_activated_cb(GtkListBox * list,
					       GtkListBoxRow * row,
					       gpointer userdata)
{
	mainwin_queue_manager_activate_search(userdata);
}

void mainwin_queue_manager_queue_refresh(MainwinPlaylistDialog * dialog)
{
	GPtrArray *rows, *entries;
	gdouble value;
	gint prev_focus;

	value = mainwin_list_scroll_value(dialog->queue_list);
	prev_focus = mainwin_list_row_pos(gtk_list_box_get_selected_row(
						  dialog->queue_list));

	rows = playlist_snapshot_queue();
	entries = mainwin_list_entries_from_snapshot(
		rows, NULL, MAINWIN_LIST_QUEUE_POSITION);
	playlist_rows_free(rows);

	mainwin_list_fill(dialog->queue_list, entries, prev_focus);
	g_ptr_array_free(entries, TRUE);
	mainwin_list_scroll_restore(dialog->queue_list, value, TRUE);
}

static void mainwin_queue_manager_reorder_real(MainwinPlaylistDialog * dialog,
					       gint arg1, gint arg2)
{
	playlist_queue_move(arg1, arg2);
	gtk_list_box_select_row(dialog->queue_list,
				gtk_list_box_get_row_at_index(
					dialog->queue_list, arg2));
	mainwin_queue_manager_queue_refresh(dialog);
	mainwin_jump_to_file_refresh(dialog, TRUE);
}

static void mainwin_queue_manager_move_up_cb(GtkWidget * widget,
					     gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->queue_list));
	if (pos > 0)
		mainwin_queue_manager_reorder_real(dialog, pos, pos - 1);
}

static void mainwin_queue_manager_move_down_cb(GtkWidget * widget,
					       gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;
	gint pos;

	pos = mainwin_list_row_pos(gtk_list_box_get_selected_row(
					   dialog->queue_list));
	if (pos >= 0 && pos < get_playlist_queue_length() - 1)
		mainwin_queue_manager_reorder_real(dialog, pos, pos + 1);
}

static void mainwin_queue_manager_remove_cb(GtkWidget * widget,
					    gpointer userdata)
{
	mainwin_queue_manager_remove_selected(userdata);
}

static void mainwin_queue_manager_refresh_cb(GtkWidget * widget,
					     gpointer userdata)
{
	mainwin_queue_manager_queue_refresh(userdata);
}

void mainwin_queue_manager(void)
{
	GtkWidget *bigbox, *lbox, *vbox, *qscrollwin, *scrollwin, *qlist, *clist, *qsep, *sep, *bbox, *qbox, *queue, *cancel, *edit, *queue_label, *search_label, *hbox, *move_up, *move_down, *remove;
	MainwinPlaylistDialog *dialog;

	mainwin_qm = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(mainwin_qm), _("Jump to file"));
	gtk_window_set_transient_for(GTK_WINDOW(mainwin_qm),
				     GTK_WINDOW(mainwin));
	gtk_widget_set_margin_start(mainwin_qm, 10);
	gtk_widget_set_margin_end(mainwin_qm, 10);
	gtk_widget_set_margin_top(mainwin_qm, 10);
	gtk_widget_set_margin_bottom(mainwin_qm, 10);
	gtk_window_set_default_size(GTK_WINDOW(mainwin_qm), 600, 350);

	bigbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_window_set_child(GTK_WINDOW(mainwin_qm), bigbox);

	lbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_box_append(GTK_BOX(bigbox), lbox);
	gtk_widget_set_hexpand(lbox, TRUE);

	qsep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_box_append(GTK_BOX(bigbox), qsep);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_box_append(GTK_BOX(bigbox), vbox);
	gtk_widget_set_hexpand(vbox, TRUE);

	queue = gtk_button_new_with_label(_("Queue"));

	qlist = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(qlist),
					GTK_SELECTION_SINGLE);
	gtk_widget_set_focusable(qlist, TRUE);
	qscrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(qscrollwin), qlist);
	queue_label = gtk_label_new(_("Queued files: "));
	gtk_box_append(GTK_BOX(lbox), queue_label);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(qscrollwin),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(lbox), qscrollwin);
	gtk_widget_set_vexpand(qscrollwin, TRUE);
	gtk_widget_set_size_request(qscrollwin, 330, 200);

	sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_box_append(GTK_BOX(lbox), sep);

	qbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(lbox), qbox);

	move_up = gtk_button_new_with_label(_("Move up"));
	gtk_box_append(GTK_BOX(qbox), move_up);
	move_down = gtk_button_new_with_label(_("Move down"));
	gtk_box_append(GTK_BOX(qbox), move_down);
	remove = gtk_button_new_with_label(_("Remove"));
	gtk_box_append(GTK_BOX(qbox), remove);

	clist = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(clist),
					GTK_SELECTION_SINGLE);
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

	dialog = mainwin_playlist_dialog_new(GTK_WINDOW(mainwin_qm), edit,
				    GTK_LIST_BOX(clist));
	dialog->queue_list = GTK_LIST_BOX(qlist);
	dialog->queue_button = queue;
	dialog->search_activate = mainwin_queue_manager_activate_search;
	dialog->queue_remove = mainwin_queue_manager_remove_selected;
	g_signal_connect(mainwin_qm, "destroy",
			 G_CALLBACK(mainwin_queue_manager_destroyed), dialog);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_jump_to_file_edit_cb), dialog);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_queue_manager_refresh_cb), dialog);
	widget_connect_key(edit, mainwin_playlist_dialog_keypress, dialog);

	g_signal_connect(clist, "row-selected",
			 G_CALLBACK(mainwin_queue_manager_select_row_cb), dialog);
	g_signal_connect(clist, "row-activated",
			 G_CALLBACK(mainwin_queue_manager_activated_cb), dialog);
	widget_connect_key(clist, mainwin_playlist_dialog_keypress, dialog);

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

	gtk_box_append(GTK_BOX(bbox), queue);
	g_signal_connect(queue, "clicked",
			 G_CALLBACK(mainwin_jump_to_file_queue_cb), dialog);

	cancel = gtk_button_new_with_label(_("Close"));
	gtk_box_append(GTK_BOX(bbox), cancel);
	g_signal_connect(cancel, "clicked",
			 G_CALLBACK(mainwin_dialog_cancel_clicked),
			 mainwin_qm);
	gtk_window_set_default_widget(GTK_WINDOW(mainwin_qm), queue);

	g_signal_connect(move_up, "clicked",
			 G_CALLBACK(mainwin_queue_manager_move_up_cb), dialog);
	g_signal_connect(move_down, "clicked",
			 G_CALLBACK(mainwin_queue_manager_move_down_cb), dialog);
	g_signal_connect(remove, "clicked",
			 G_CALLBACK(mainwin_queue_manager_remove_cb), dialog);
	widget_connect_key(qlist, mainwin_playlist_dialog_keypress, dialog);

	mainwin_jump_to_file_edit_cb(edit, dialog);
	mainwin_queue_manager_queue_refresh(dialog);

	gtk_list_box_select_row(GTK_LIST_BOX(clist),
				gtk_list_box_get_row_at_index(
					GTK_LIST_BOX(clist),
					get_playlist_position()));

	gtk_window_set_modal(GTK_WINDOW(mainwin_qm), TRUE);
	gtk_widget_show(mainwin_qm);
	gtk_widget_grab_focus(edit);
}
