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

#include "xmms.h"

#include "eq_presets_dialog.h"
#include "eq_presets_dialog_internal.h"

/*
 * Preset file dialogs owned by the Manage dialog: Winamp EQF import
 * into the preset store, and export of the current curve as a plain
 * preset file or a Winamp EQF file. The Manage dialog registers a
 * refresh callback so the lists redraw after an import lands.
 */

static EqPresetDialog files_ctx;
static GSourceFunc files_changed;

static GtkFileDialog *import_filesel = NULL;
static GtkFileDialog *export_filesel = NULL;
static GtkWidget *export_window = NULL;
static GtkWidget *export_eqf_radio = NULL;

static void clear_widget_ptr(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void files_notify(void)
{
	if (files_changed)
		files_changed(NULL);
}

/* Tag the presets the import just appended with the group derived
 * from the EQF file name (decision 12: the file base name names the
 * group). */
static void eqpresets_import_tag_group(const gchar * filename, guint before)
{
	const GList *list = eqp_store_list(files_ctx.store, FALSE);
	GList *node;
	gchar *group = eqp_group_name_for_file(filename);

	for (node = g_list_nth((GList *) list, before); node;
	     node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		g_free(preset->group);
		preset->group = (group && group[0]) ? g_strdup(group) : NULL;
	}
	g_free(group);
	eqp_store_commit(files_ctx.store);
}

void eqpresets_files_set_changed(GSourceFunc changed)
{
	files_changed = changed;
}

static void import_filesel_response(GObject * source, GAsyncResult * result,
				    gpointer data)
{
	gchar *filename;
	FILE *file;
	guint before, after;

	(void) data;

	filename = eqpresets_file_path(gtk_file_dialog_open_finish
				       (GTK_FILE_DIALOG(source), result,
					NULL));
	import_filesel = NULL;
	if (filename)
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			before = g_list_length((GList *)
					       eqp_store_list(files_ctx.store,
							      FALSE));
			eqp_store_import_winamp(files_ctx.store, file);
			after = g_list_length((GList *)
					      eqp_store_list(files_ctx.store,
							     FALSE));
			fclose(file);

			if (after > before)
			{
				eqpresets_import_tag_group(filename, before);
				files_notify();
			}
			else
				eqpresets_show_alert(files_ctx.parent,
						     _("No presets found in "
						       "the file."), filename);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

void eqpresets_files_import(GtkWidget * widget, gpointer data)
{
	GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(widget));

	files_ctx = *(const EqPresetDialog *) data;

	if (import_filesel)
		return;
	import_filesel = gtk_file_dialog_new();
	gtk_file_dialog_set_title(import_filesel,
				  _("Import Winamp EQF presets"));
	gtk_file_dialog_open(import_filesel, parent, NULL,
			     import_filesel_response, NULL);
}

static gboolean has_eqf_suffix(const gchar * filename)
{
	gsize length;

	if (!filename)
		return FALSE;
	length = strlen(filename);
	return length >= 4 &&
		g_ascii_strcasecmp(filename + length - 4, ".eqf") == 0;
}

static void export_filesel_done(gboolean ok, const gchar * path,
				 gpointer data)
{
	(void) data;
	if (!ok)
		eqpresets_show_alert(files_ctx.parent,
				     _("Unable to write equalizer preset."),
				     path);
}

static void export_filesel_response(GObject * source, GAsyncResult * result,
				    gpointer data)
{
	gchar *filename;
	gfloat preamp, bands[EQP_BANDS];

	(void) data;

	filename = eqpresets_file_path(gtk_file_dialog_save_finish
				       (GTK_FILE_DIALOG(source), result,
					NULL));
	export_filesel = NULL;
	if (filename)
	{
		if (files_ctx.capture)
			files_ctx.capture(&preamp, &bands[0]);
		if (has_eqf_suffix(filename))
			eqp_write_winamp_eqf_async(filename, preamp, bands,
						   export_filesel_done,
						   NULL);
		else
			eqp_write_xmms_preset_async(filename, preamp, bands,
						    export_filesel_done,
						    NULL);
		g_free(filename);
	}
	g_object_unref(source);
}

static void manage_export_start(GtkWidget * widget, gpointer data)
{
	GtkWindow *parent = gtk_window_get_transient_for(GTK_WINDOW(export_window));
	GtkFileDialog *dialog;
	gchar *initial;

	(void) widget;
	(void) data;

	dialog = gtk_file_dialog_new();
	gtk_file_dialog_set_title(dialog, _("Export equalizer preset"));
	initial = g_strdup_printf("preset.%s",
				  gtk_check_button_get_active(GTK_CHECK_BUTTON(export_eqf_radio))
				  ? "eqf" : cfg.eqpreset_extension);
	gtk_window_destroy(GTK_WINDOW(export_window));
	gtk_file_dialog_set_initial_name(dialog, initial);
	g_free(initial);

	gtk_file_dialog_save(dialog, parent, NULL,
			     export_filesel_response, NULL);
}

void eqpresets_files_export(GtkWidget * widget, gpointer data)
{
	GtkWidget *vbox, *plain, *bbox, *start, *cancel;

	files_ctx = *(const EqPresetDialog *) data;

	if (export_window)
		gtk_window_destroy(GTK_WINDOW(export_window));

	export_window = gtk_window_new();
	g_signal_connect(export_window, "destroy",
			 G_CALLBACK(clear_widget_ptr), &export_window);
	gtk_window_set_transient_for(GTK_WINDOW(export_window),
				     GTK_WINDOW(gtk_widget_get_root(widget)));
	gtk_window_set_destroy_with_parent(GTK_WINDOW(export_window), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(export_window), gtk_header_bar_new());
	gtk_window_set_title(GTK_WINDOW(export_window), _("Export current settings"));
	gtk_window_set_modal(GTK_WINDOW(export_window), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(export_window), 380, -1);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(export_window), vbox);

	plain = gtk_check_button_new_with_label(_("Preset file"));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plain), TRUE);
	gtk_box_append(GTK_BOX(vbox), plain);

	export_eqf_radio =
		gtk_check_button_new_with_label(_("Winamp EQF file"));
	gtk_check_button_set_group(GTK_CHECK_BUTTON(export_eqf_radio),
				   GTK_CHECK_BUTTON(plain));
	gtk_box_append(GTK_BOX(vbox), export_eqf_radio);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy),
				 export_window);
	gtk_box_append(GTK_BOX(bbox), cancel);

	start = gtk_button_new_with_label(_("Choose file"));
	gtk_widget_add_css_class(start, "suggested-action");
	g_signal_connect(start, "clicked", G_CALLBACK(manage_export_start),
			 NULL);
	gtk_box_append(GTK_BOX(bbox), start);

	gtk_window_set_default_widget(GTK_WINDOW(export_window), start);
	gtk_window_present(GTK_WINDOW(export_window));
}
