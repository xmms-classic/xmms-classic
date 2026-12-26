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
#include "jtf_view.h"
#include "libxmms/trace.h"
#include "libxmms/trace_input.h"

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

	pos = jtf_search_view_selected_position(dialog->search_view);
	if (pos < 0)
		return;
	if (get_input_playing())
		input_stop();
	playlist_set_position(pos);
	playlist_play();
	gtk_window_destroy(dialog->window);
}

void mainwin_jtf_set_qbtn_label(MainwinPlaylistDialog * dialog)
{
	const char *label = _("Queue");
	gint pos;

	if (!dialog || !dialog->queue_button)
		return;
	pos = dialog->search_view ?
		jtf_search_view_selected_position(dialog->search_view) : -1;
	if (pos >= 0 && playlist_is_position_queued(pos))
		label = _("Unqueue");
	gtk_button_set_label(GTK_BUTTON(dialog->queue_button), label);
}

static void mainwin_jump_to_file_view_selected(JtfSearchView * view,
					       gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	(void) view;
	mainwin_jtf_set_qbtn_label(dialog);
}

static void mainwin_jump_to_file_view_activated(JtfSearchView * view,
						gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	(void) view;
	mainwin_jump_to_file_real(dialog);
}

static void mainwin_jump_to_file_jump_cb(GtkButton * widget, gpointer userdata)
{
	mainwin_jump_to_file_real(userdata);
}

void mainwin_jump_to_file_refresh(MainwinPlaylistDialog * dialog,
				  gboolean keep_scroll)
{
	if (!dialog || !dialog->search_view)
		return;
	jtf_search_view_refresh(dialog->search_view, keep_scroll);
}

void mainwin_jump_to_file_edit_cb(GtkWidget * widget, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;
	XMMS_TRACE_CALLBACK("jtf.input");

	(void) widget;
	mainwin_jump_to_file_refresh(dialog, FALSE);
	jtf_search_view_scroll_into_view(dialog->search_view);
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

	(void) widget;
	pos = jtf_search_view_selected_position(dialog->search_view);
	if (pos >= 0)
		mainwin_jump_to_file_queue_toggle(pos, dialog);
	mainwin_jtf_set_qbtn_label(dialog);
}

void mainwin_jump_to_file(void)
{
	GtkWidget *vbox, *scrollwin, *clist, *sep, *bbox, *jump, *queue, *cancel, *edit, *search_label, *hbox;
	JtfSearchView *search_view;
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

	search_view = jtf_search_view_new(edit);
	clist = jtf_search_view_widget(search_view);

	dialog = mainwin_playlist_dialog_new(GTK_WINDOW(mainwin_jtf), edit,
					     search_view);
	dialog->queue_button = queue;
	dialog->search_activate = mainwin_jump_to_file_real;
	jtf_search_view_set_callbacks(search_view,
				      mainwin_jump_to_file_view_selected,
				      mainwin_jump_to_file_view_activated,
				      dialog);
	g_signal_connect(mainwin_jtf, "destroy",
			 G_CALLBACK(mainwin_jump_to_file_destroyed), dialog);
	g_signal_connect(edit, "changed",
			 G_CALLBACK(mainwin_jump_to_file_edit_cb), dialog);
	g_signal_connect(edit, "activate",
			 G_CALLBACK(mainwin_playlist_dialog_entry_activate), dialog);
	widget_connect_key(edit, mainwin_playlist_dialog_keypress, dialog);
	xmms_trace_watch(edit, "jump-entry");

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

	widget_connect_key(clist, mainwin_playlist_dialog_keypress, dialog);

	jtf_search_view_select_current(search_view);
	mainwin_jump_to_file_edit_cb(edit, dialog);

	gtk_window_set_modal(GTK_WINDOW(mainwin_jtf), TRUE);
	gtk_widget_show(mainwin_jtf);
	gtk_widget_grab_focus(edit);
}
