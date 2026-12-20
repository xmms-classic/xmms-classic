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
#include <strings.h>

#include "xmms.h"

#include "eq_state.h"
#include "eq_presets_dialog.h"
#include "eq_presets_dialog_internal.h"

/*
 * Save as… writes the current equalizer curve under a name, either
 * into the preset store or as an auto preset bound to the current
 * track. The list helpers here are shared with the Manage dialog.
 */

static GtkWidget *saveas_window = NULL, *saveas_entry;
static GtkWidget *saveas_library_radio = NULL, *saveas_auto_radio = NULL;

static EqPresetDialog dialog_ctx;

static void clear_widget_ptr(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

gint eqpresets_name_compare(gconstpointer a, gconstpointer b)
{
	return strcasecmp((const gchar *) a, (const gchar *) b);
}

const gchar *eqpresets_list_row_name(GtkListBoxRow * row)
{
	GtkWidget *child;

	if (!row)
		return NULL;
	child = gtk_list_box_row_get_child(row);
	if (!child || !GTK_IS_LABEL(child))
		return NULL;
	return gtk_label_get_text(GTK_LABEL(child));
}

void eqpresets_list_fill(GtkListBox * listbox, const GList * preset_list)
{
	GList *names = NULL, *node;
	const GList *preset_node;

	for (preset_node = preset_list; preset_node;
	     preset_node = g_list_next(preset_node))
		names = g_list_prepend(names,
				       ((const EqPreset *) preset_node->data)->name);
	names = g_list_sort(names, eqpresets_name_compare);

	for (node = names; node; node = g_list_next(node))
	{
		GtkWidget *row, *label;

		label = gtk_label_new(node->data);
		gtk_label_set_xalign(GTK_LABEL(label), 0.0);
		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		gtk_list_box_append(listbox, row);
	}
	g_list_free(names);
}

void eqpresets_list_clear(GtkListBox * listbox)
{
	for (;;)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(listbox, 0);

		if (!row)
			break;
		gtk_list_box_remove(listbox, GTK_WIDGET(row));
	}
}

gchar *eqpresets_file_path(GFile * file)
{
	gchar *path;

	if (!file)
		return NULL;
	path = g_file_get_path(file);
	g_object_unref(file);
	if (path && g_file_test(path, G_FILE_TEST_IS_DIR))
	{
		g_free(path);
		return NULL;
	}
	return path;
}

void eqpresets_show_alert(GtkWindow * parent, const gchar * message,
			  const gchar * detail)
{
	GtkAlertDialog *alert;

	alert = gtk_alert_dialog_new("%s", message);
	gtk_alert_dialog_set_detail(alert, detail);
	/* Fire-and-forget: GTK owns the dialog until it is dismissed. */
	gtk_alert_dialog_show(alert, parent);
}

void eqpresets_entry_dialog_show(GtkWidget ** window, GtkWidget ** entry,
				 GtkWindow * parent, const gchar * title,
				 const gchar * text, GCallback ok)
{
	GtkWidget *vbox, *bbox, *ok_btn, *cancel;

	if (*window)
		gtk_window_destroy(GTK_WINDOW(*window));

	*window = gtk_window_new();
	g_signal_connect(*window, "destroy", G_CALLBACK(clear_widget_ptr),
			 window);
	gtk_window_set_transient_for(GTK_WINDOW(*window), parent);
	gtk_window_set_title(GTK_WINDOW(*window), title);
	gtk_window_set_resizable(GTK_WINDOW(*window), FALSE);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(*window), vbox);

	*entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(*entry), text);
	g_signal_connect(*entry, "activate", ok, NULL);
	gtk_box_append(GTK_BOX(vbox), *entry);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok_btn = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok_btn, "clicked", ok, NULL);
	gtk_box_append(GTK_BOX(bbox), ok_btn);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), *window);
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_set_default_widget(GTK_WINDOW(*window), ok_btn);
	gtk_window_present(GTK_WINDOW(*window));
}

static void saveas_capture(gfloat * preamp, gfloat bands[EQP_BANDS])
{
	if (dialog_ctx.capture)
		dialog_ctx.capture(preamp, bands);
}

static void saveas_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;
	gboolean automatic;

	(void) widget;
	(void) data;

	text = gtk_editable_get_text(GTK_EDITABLE(saveas_entry));
	automatic = gtk_check_button_get_active(GTK_CHECK_BUTTON
						(saveas_auto_radio));
	if (text[0])
	{
		gfloat preamp, bands[EQP_BANDS];

		saveas_capture(&preamp, &bands[0]);
		eqp_store_save(dialog_ctx.store, automatic, text, preamp,
			       bands);
		eq_state_set_active_preset(automatic ? NULL : text);
	}
	gtk_window_destroy(GTK_WINDOW(saveas_window));
}

static void saveas_auto_toggled(GtkCheckButton * radio, gpointer data)
{
	(void) data;

	if (!gtk_check_button_get_active(radio))
		return;
	if (saveas_entry && !gtk_editable_get_text(GTK_EDITABLE(saveas_entry))[0])
	{
		gchar *filename = playlist_get_filename(get_playlist_position());

		if (filename)
		{
			gchar *base = g_path_get_basename(filename);

			gtk_editable_set_text(GTK_EDITABLE(saveas_entry), base);
			g_free(base);
			g_free(filename);
		}
	}
}

void eqpresets_dialog_save_as(const EqPresetDialog * dialog)
{
	GtkWidget *vbox, *label, *bbox, *ok, *cancel;

	dialog_ctx = *dialog;

	if (saveas_window)
	{
		gtk_window_present(GTK_WINDOW(saveas_window));
		return;
	}

	saveas_window = gtk_window_new();
	g_signal_connect(saveas_window, "destroy",
			 G_CALLBACK(clear_widget_ptr), &saveas_window);
	gtk_window_set_transient_for(GTK_WINDOW(saveas_window),
				     dialog_ctx.parent);
	gtk_window_set_title(GTK_WINDOW(saveas_window),
			     _("Save equalizer preset as"));
	gtk_window_set_resizable(GTK_WINDOW(saveas_window), FALSE);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(saveas_window), vbox);

	label = gtk_label_new(_("Name:"));
	gtk_widget_set_halign(label, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), label);

	saveas_entry = gtk_entry_new();
	g_signal_connect(saveas_entry, "activate", G_CALLBACK(saveas_ok),
			 NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_entry);

	saveas_library_radio = gtk_check_button_new_with_label(_("Preset"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(saveas_library_radio),
				    TRUE);
	gtk_box_append(GTK_BOX(vbox), saveas_library_radio);

	saveas_auto_radio =
		gtk_check_button_new_with_label(_("Auto preset (this track)"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(saveas_auto_radio),
				   GTK_CHECK_BUTTON(saveas_library_radio));
	g_signal_connect(saveas_auto_radio, "toggled",
			 G_CALLBACK(saveas_auto_toggled), NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_auto_radio);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(saveas_ok), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy),
				 saveas_window);
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_set_default_widget(GTK_WINDOW(saveas_window), ok);
	gtk_widget_grab_focus(saveas_entry);
	gtk_window_present(GTK_WINDOW(saveas_window));
}
