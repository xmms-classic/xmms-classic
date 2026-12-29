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
#include <string.h>
#include <strings.h>

#include "xmms.h"

#include "eq_presets_dialog.h"
#include "eq_presets_dialog_internal.h"

/*
 * Save as… writes the current equalizer curve under a name, into the
 * preset store, as an auto preset bound to the current track, or as a
 * track or directory preset file auto-load reads. The list helpers
 * here are shared with the Manage dialog and the presets popup.
 */

/* Curve captured once at OK, kept alive for the overwrite prompt. */
typedef struct
{
	gchar *path;
	gfloat preamp;
	gfloat bands[EQP_BANDS];
}
SaveasPending;

static GtkWidget *saveas_window = NULL, *saveas_name_label, *saveas_entry;
static GtkWidget *saveas_group_label, *saveas_group_entry;
static GtkWidget *saveas_library_radio = NULL, *saveas_auto_radio = NULL;
static GtkWidget *saveas_track_radio = NULL, *saveas_dir_radio = NULL;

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

		label = eqpresets_row_label(node->data);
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

static void name_changed(GtkEditable * entry, gpointer button)
{
	const gchar *text = gtk_editable_get_text(entry);

	gtk_widget_set_sensitive(button, text[strspn(text, " \t")] != '\0');
}

void eqpresets_entry_dialog_show(GtkWidget ** window, GtkWidget ** entry,
				 GtkWindow * parent, const gchar * title,
				 const gchar * action, const gchar * text, GCallback ok)
{
	GtkWidget *vbox, *bbox, *ok_btn, *cancel, *label;

	if (*window)
		gtk_window_destroy(GTK_WINDOW(*window));

	*window = gtk_window_new();
	g_signal_connect(*window, "destroy", G_CALLBACK(clear_widget_ptr),
			 window);
	gtk_window_set_transient_for(GTK_WINDOW(*window), parent);
	gtk_window_set_modal(GTK_WINDOW(*window), TRUE);
	gtk_window_set_destroy_with_parent(GTK_WINDOW(*window), TRUE);
	gtk_window_set_title(GTK_WINDOW(*window), title);
	gtk_window_set_titlebar(GTK_WINDOW(*window), gtk_header_bar_new());
	gtk_window_set_default_size(GTK_WINDOW(*window), 380, -1);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(vbox, 16);
	gtk_widget_set_margin_end(vbox, 16);
	gtk_widget_set_margin_top(vbox, 16);
	gtk_widget_set_margin_bottom(vbox, 16);
	gtk_window_set_child(GTK_WINDOW(*window), vbox);

	label = gtk_label_new_with_mnemonic(_("_Name"));
	gtk_widget_set_halign(label, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), label);
	*entry = gtk_entry_new();
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), *entry);
	gtk_editable_set_width_chars(GTK_EDITABLE(*entry), 30);
	gtk_editable_set_text(GTK_EDITABLE(*entry), text);
	gtk_entry_set_activates_default(GTK_ENTRY(*entry), TRUE);
	gtk_box_append(GTK_BOX(vbox), *entry);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_margin_top(bbox, 8);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), *window);
	gtk_box_append(GTK_BOX(bbox), cancel);

	ok_btn = gtk_button_new_with_label(action);
	gtk_widget_add_css_class(ok_btn, "suggested-action");
	g_signal_connect(ok_btn, "clicked", ok, NULL);
	gtk_box_append(GTK_BOX(bbox), ok_btn);
	g_signal_connect(*entry, "changed", G_CALLBACK(name_changed), ok_btn);
	name_changed(GTK_EDITABLE(*entry), ok_btn);
	gtk_window_set_default_widget(GTK_WINDOW(*window), ok_btn);
	gtk_window_set_focus(GTK_WINDOW(*window), *entry);
	gtk_editable_select_region(GTK_EDITABLE(*entry), 0, -1);
	gtk_window_present(GTK_WINDOW(*window));
}

static void saveas_capture(gfloat * preamp, gfloat bands[EQP_BANDS])
{
	if (dialog_ctx.capture)
		dialog_ctx.capture(preamp, bands);
}

static void saveas_pending_free(SaveasPending * pending)
{
	g_free(pending->path);
	g_free(pending);
}

static void saveas_write_done(gboolean ok, const gchar * path,
			      gpointer data)
{
	(void) data;
	if (!ok)
		eqpresets_show_alert(dialog_ctx.parent,
				     _("Unable to write equalizer preset."),
				     path);
}
static void saveas_write_file(const gchar * path, gfloat preamp,
			      const gfloat bands[EQP_BANDS])
{
	eqp_write_xmms_preset_async(path, preamp, bands, saveas_write_done,
				    NULL);
	if (saveas_window)
		gtk_window_destroy(GTK_WINDOW(saveas_window));
}

static void saveas_overwrite_response(GObject * source, GAsyncResult * result,
				      gpointer data)
{
	GtkAlertDialog *dialog = GTK_ALERT_DIALOG(source);
	SaveasPending *pending = data;
	GError *error = NULL;
	gint response;

	response = gtk_alert_dialog_choose_finish(dialog, result, &error);
	g_clear_error(&error);
	if (response == 1 && saveas_window)
		saveas_write_file(pending->path, pending->preamp,
				  pending->bands);
	saveas_pending_free(pending);
}

static void saveas_ok(GtkWidget * widget, gpointer data)
{
	gfloat preamp, bands[EQP_BANDS];
	const gchar *text, *group;
	gchar *track, *path;

	(void) widget;
	(void) data;

	saveas_capture(&preamp, &bands[0]);

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON
					(saveas_library_radio)))
	{
		text = gtk_editable_get_text(GTK_EDITABLE(saveas_entry));
		group =
			gtk_editable_get_text(GTK_EDITABLE(saveas_group_entry));
		if (text[0])
		{
			eqp_store_save(dialog_ctx.store, FALSE, text, preamp,
				       bands);
			eqp_store_set_group(dialog_ctx.store, text, group);
		}
		gtk_window_destroy(GTK_WINDOW(saveas_window));
		return;
	}

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(saveas_auto_radio)))
	{
		text = gtk_editable_get_text(GTK_EDITABLE(saveas_entry));
		if (text[0])
			eqp_store_save(dialog_ctx.store, TRUE, text, preamp,
				       bands);
		gtk_window_destroy(GTK_WINDOW(saveas_window));
		return;
	}

	track = playlist_get_filename(get_playlist_position());
	if (!track)
		return;

	if (gtk_check_button_get_active(GTK_CHECK_BUTTON(saveas_track_radio)))
		path = eqp_track_preset_path(track, cfg.eqpreset_extension);
	else
		path = eqp_directory_preset_path(track,
						 cfg.eqpreset_default_file);
	g_free(track);

	if (g_file_test(path, G_FILE_TEST_EXISTS))
	{
		GtkAlertDialog *alert;
		SaveasPending *pending;
		gchar *detail;
		const gchar *buttons[] = { _("Cancel"), _("Overwrite"), NULL };

		pending = g_new(SaveasPending, 1);
		pending->path = path;
		pending->preamp = preamp;
		memcpy(pending->bands, bands, sizeof (pending->bands));
		detail = g_strdup_printf(_("%s already exists."), path);
		alert = gtk_alert_dialog_new("%s", _("File exists!"));
		gtk_alert_dialog_set_detail(alert, detail);
		gtk_alert_dialog_set_buttons(alert, buttons);
		gtk_alert_dialog_set_cancel_button(alert, 0);
		gtk_alert_dialog_set_default_button(alert, 1);
		gtk_alert_dialog_choose(alert, dialog_ctx.parent, NULL,
					saveas_overwrite_response, pending);
		g_object_unref(alert);
		g_free(detail);
		return;
	}
	saveas_write_file(path, preamp, bands);
	g_free(path);
}

static void saveas_target_toggled(GtkCheckButton * radio, gpointer data)
{
	gboolean library, automatic;

	(void) radio;
	(void) data;

	library = gtk_check_button_get_active(GTK_CHECK_BUTTON
					      (saveas_library_radio));
	automatic = gtk_check_button_get_active(GTK_CHECK_BUTTON
						(saveas_auto_radio));

	gtk_widget_set_visible(saveas_name_label, library || automatic);
	gtk_widget_set_visible(saveas_entry, library || automatic);
	gtk_widget_set_visible(saveas_group_label, library);
	gtk_widget_set_visible(saveas_group_entry, library);

	if (automatic && !gtk_editable_get_text(GTK_EDITABLE(saveas_entry))[0])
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

static void saveas_group_default(void)
{
	EqPreset *preset;
	gchar *name;

	name = eqpresets_matching_preset(dialog_ctx.store, dialog_ctx.capture);
	if (name[0] && (preset = eqp_store_find(dialog_ctx.store, FALSE, name))
	    && preset->group)
		gtk_editable_set_text(GTK_EDITABLE(saveas_group_entry),
				      preset->group);
	g_free(name);
}

static void saveas_group_completion(void)
{
	GtkEntryCompletion *completion;
	GtkListStore *model;
	GtkTreeIter iter;
	const GList *groups, *node;

	/* GtkEntryCompletion is deprecated without a GTK4 replacement;
	 * it is still the only inline-completion widget for the entry. */
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	completion = gtk_entry_completion_new();
	model = gtk_list_store_new(1, G_TYPE_STRING);
	groups = eqp_store_groups(dialog_ctx.store);
	for (node = groups; node; node = g_list_next(node))
	{
		gtk_list_store_append(model, &iter);
		gtk_list_store_set(model, &iter, 0,
				   (const gchar *) node->data, -1);
	}
	g_list_free_full((GList *) groups, g_free);

	gtk_entry_completion_set_model(completion, GTK_TREE_MODEL(model));
	gtk_entry_completion_set_text_column(completion, 0);
	gtk_entry_set_completion(GTK_ENTRY(saveas_group_entry), completion);
	G_GNUC_END_IGNORE_DEPRECATIONS
	g_object_unref(completion);
	g_object_unref(model);
}

void eqpresets_dialog_save_as(const EqPresetDialog * dialog)
{
	GtkWidget *vbox, *bbox, *ok, *cancel;
	gchar *track;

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

	saveas_name_label = gtk_label_new(_("Name:"));
	gtk_widget_set_halign(saveas_name_label, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), saveas_name_label);

	saveas_entry = gtk_entry_new();
	g_signal_connect(saveas_entry, "activate", G_CALLBACK(saveas_ok),
			 NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_entry);

	saveas_group_label = gtk_label_new(_("Group:"));
	gtk_widget_set_halign(saveas_group_label, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), saveas_group_label);

	saveas_group_entry = gtk_entry_new();
	g_signal_connect(saveas_group_entry, "activate", G_CALLBACK(saveas_ok),
			 NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_group_entry);
	saveas_group_default();
	saveas_group_completion();

	saveas_library_radio = gtk_check_button_new_with_label(_("Preset"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(saveas_library_radio),
				    TRUE);
	g_signal_connect(saveas_library_radio, "toggled",
			 G_CALLBACK(saveas_target_toggled), NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_library_radio);

	saveas_auto_radio =
		gtk_check_button_new_with_label(_("Auto preset (this track)"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(saveas_auto_radio),
				   GTK_CHECK_BUTTON(saveas_library_radio));
	g_signal_connect(saveas_auto_radio, "toggled",
			 G_CALLBACK(saveas_target_toggled), NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_auto_radio);

	saveas_track_radio =
		gtk_check_button_new_with_label(_("Track preset file"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(saveas_track_radio),
				   GTK_CHECK_BUTTON(saveas_library_radio));
	g_signal_connect(saveas_track_radio, "toggled",
			 G_CALLBACK(saveas_target_toggled), NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_track_radio);

	saveas_dir_radio =
		gtk_check_button_new_with_label(_("Directory preset file"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(saveas_dir_radio),
				   GTK_CHECK_BUTTON(saveas_library_radio));
	g_signal_connect(saveas_dir_radio, "toggled",
			 G_CALLBACK(saveas_target_toggled), NULL);
	gtk_box_append(GTK_BOX(vbox), saveas_dir_radio);

	track = playlist_get_filename(get_playlist_position());
	if (!eqp_track_is_local(track))
	{
		gtk_widget_set_sensitive(saveas_track_radio, FALSE);
		gtk_widget_set_sensitive(saveas_dir_radio, FALSE);
	}
	g_free(track);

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
	saveas_target_toggled(NULL, NULL);
	gtk_window_present(GTK_WINDOW(saveas_window));
}
