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
#include "xmms.h"

#include "eq_configure.h"
#include "eq_presets_dialog.h"
#include "eq_presets_ui.h"
#include "util_menu.h"

static GMenu *presets_menu = NULL;
static GSimpleActionGroup *presets_actions = NULL;
static GtkWidget *presets_popover = NULL;

static GtkFileDialog *load_filesel = NULL;
static GtkFileDialog *load_winamp_filesel = NULL;
static GtkFileDialog *import_winamp_filesel = NULL;
static GtkFileDialog *save_filesel = NULL;
static GtkFileDialog *save_winamp_filesel = NULL;

static GtkWidget *configure_window = NULL;

static EqPresetUi ui_ctx;

enum
{
	EQUALIZER_PRESETS_LOAD_PRESET, EQUALIZER_PRESETS_LOAD_AUTOPRESET,
	EQUALIZER_PRESETS_LOAD_DEFAULT, EQUALIZER_PRESETS_LOAD_ZERO,
	EQUALIZER_PRESETS_LOAD_FROM_FILE, EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE,
	EQUALIZER_PRESETS_IMPORT_WINAMPFILE,
	EQUALIZER_PRESETS_SAVE_PRESET, EQUALIZER_PRESETS_SAVE_AUTOPRESET,
	EQUALIZER_PRESETS_SAVE_DEFAULT, EQUALIZER_PRESETS_SAVE_TO_FILE,
	EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE, EQUALIZER_PRESETS_DELETE_PRESET,
	EQUALIZER_PRESETS_DELETE_AUTOPRESET, EQUALIZER_PRESETS_CONFIGURE
};

static void presets_menu_append(GMenu * menu, const gchar * label,
				gint action)
{
	GMenuItem *item;

	item = g_menu_item_new(label, NULL);
	g_menu_item_set_action_and_target(item, "eq.activate", "i", action);
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

static void presets_menu_append_section(GMenu * parent, GMenu * section)
{
	g_menu_append_section(parent, NULL, G_MENU_MODEL(section));
	g_object_unref(section);
}

static void create_presets_menu(void)
{
	GMenu *branch, *section;

	presets_menu = g_menu_new();

	branch = g_menu_new();
	g_menu_append_submenu(presets_menu, _("Load"), G_MENU_MODEL(branch));
	section = g_menu_new();
	presets_menu_append(section, _("Preset"), EQUALIZER_PRESETS_LOAD_PRESET);
	presets_menu_append(section, _("Auto-load preset"),
			    EQUALIZER_PRESETS_LOAD_AUTOPRESET);
	presets_menu_append(section, _("Default"), EQUALIZER_PRESETS_LOAD_DEFAULT);
	presets_menu_append_section(branch, section);
	section = g_menu_new();
	presets_menu_append(section, _("Zero"), EQUALIZER_PRESETS_LOAD_ZERO);
	presets_menu_append_section(branch, section);
	section = g_menu_new();
	presets_menu_append(section, _("From file"),
			    EQUALIZER_PRESETS_LOAD_FROM_FILE);
	presets_menu_append(section, _("From WinAMP EQF file"),
			    EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE);
	presets_menu_append_section(branch, section);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(presets_menu, _("Import"), G_MENU_MODEL(branch));
	presets_menu_append(branch, _("WinAMP Presets"),
			    EQUALIZER_PRESETS_IMPORT_WINAMPFILE);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(presets_menu, _("Save"), G_MENU_MODEL(branch));
	section = g_menu_new();
	presets_menu_append(section, _("Preset"), EQUALIZER_PRESETS_SAVE_PRESET);
	presets_menu_append(section, _("Auto-load preset"),
			    EQUALIZER_PRESETS_SAVE_AUTOPRESET);
	presets_menu_append(section, _("Default"), EQUALIZER_PRESETS_SAVE_DEFAULT);
	presets_menu_append_section(branch, section);
	section = g_menu_new();
	presets_menu_append(section, _("To file"),
			    EQUALIZER_PRESETS_SAVE_TO_FILE);
	presets_menu_append(section, _("To WinAMP EQF file"),
			    EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE);
	presets_menu_append_section(branch, section);
	g_object_unref(branch);

	branch = g_menu_new();
	g_menu_append_submenu(presets_menu, _("Delete"), G_MENU_MODEL(branch));
	presets_menu_append(branch, _("Preset"),
			    EQUALIZER_PRESETS_DELETE_PRESET);
	presets_menu_append(branch, _("Auto-load preset"),
			    EQUALIZER_PRESETS_DELETE_AUTOPRESET);
	g_object_unref(branch);

	presets_menu_append(presets_menu, _("Configure Equalizer"),
			    EQUALIZER_PRESETS_CONFIGURE);
}

static gchar *file_path(GFile * file)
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

static void apply_values(gfloat preamp, const gfloat bands[EQP_BANDS])
{
	if (ui_ctx.apply)
		ui_ctx.apply(preamp, bands);
}

static void capture_values(gfloat * preamp, gfloat bands[EQP_BANDS])
{
	if (ui_ctx.capture)
		ui_ctx.capture(preamp, bands);
}

static EqPresetDialog make_dialog(void)
{
	EqPresetDialog dialog;

	dialog.store = ui_ctx.store;
	dialog.parent = ui_ctx.parent;
	dialog.apply = ui_ctx.apply;
	dialog.capture = ui_ctx.capture;

	return dialog;
}

static void clear_configure_window(GtkWidget * widget, gpointer data)
{
	(void) widget;
	(void) data;

	configure_window = NULL;
}

static void load_filesel_response(GObject * source, GAsyncResult * result,
				  gpointer data)
{
	gchar *filename;
	gfloat preamp, bands[EQP_BANDS];

	(void) data;

	filename = file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	load_filesel = NULL;
	if (filename)
	{
		capture_values(&preamp, bands);
		if (eqp_read_xmms_preset_file(filename, &preamp, bands))
			apply_values(preamp, bands);
		g_free(filename);
	}
	g_object_unref(source);
}

static void import_winamp_filesel_response(GObject * source,
					   GAsyncResult * result,
					   gpointer data)
{
	gchar *filename;
	FILE *file;

	(void) data;

	filename = file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	import_winamp_filesel = NULL;
	if (filename)
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			eqp_store_import_winamp(ui_ctx.store, file);
			fclose(file);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

static void load_winamp_filesel_response(GObject * source,
					 GAsyncResult * result,
					 gpointer data)
{
	gchar *filename;
	FILE *file;
	gfloat preamp, bands[EQP_BANDS];

	(void) data;

	filename = file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	load_winamp_filesel = NULL;
	if (filename)
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			if (eqp_read_winamp_eqf(file, &preamp, bands))
				apply_values(preamp, bands);
			fclose(file);
		}
		g_free(filename);
	}
	g_object_unref(source);
}

static void save_filesel_response(GObject * source, GAsyncResult * result,
				  gpointer data)
{
	gchar *filename;
	gfloat preamp, bands[EQP_BANDS];

	(void) data;

	filename = file_path(gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	save_filesel = NULL;
	if (filename)
	{
		capture_values(&preamp, bands);
		eqp_write_xmms_preset(filename, preamp, bands);
		g_free(filename);
	}
	g_object_unref(source);
}

static void save_winamp_filesel_response(GObject * source,
					 GAsyncResult * result,
					 gpointer data)
{
	gchar *filename;
	gfloat preamp, bands[EQP_BANDS];

	(void) data;

	filename = file_path(gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	save_winamp_filesel = NULL;
	if (filename)
	{
		capture_values(&preamp, bands);
		eqp_write_winamp_eqf(filename, preamp, bands);
		g_free(filename);
	}
	g_object_unref(source);
}

static void presets_menu_cb(guint action)
{
	switch (action)
	{
		case EQUALIZER_PRESETS_LOAD_PRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_load(&dialog, FALSE);
			break;
		}
		case EQUALIZER_PRESETS_LOAD_AUTOPRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_load(&dialog, TRUE);
			break;
		}
		case EQUALIZER_PRESETS_LOAD_DEFAULT:
		{
			EqPreset *preset =
				eqp_store_find(ui_ctx.store, FALSE, "Default");

			if (preset)
				apply_values(preset->preamp, preset->bands);
			break;
		}
		case EQUALIZER_PRESETS_LOAD_ZERO:
		{
			gfloat bands[EQP_BANDS] = { 0 };

			apply_values(0, bands);
			break;
		}
		case EQUALIZER_PRESETS_LOAD_FROM_FILE:
			if (load_filesel)
				break;
			load_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(load_filesel,
						  _("Load equalizer preset"));
			gtk_file_dialog_open(load_filesel, ui_ctx.parent, NULL,
					     load_filesel_response, NULL);
			break;
		case EQUALIZER_PRESETS_LOAD_FROM_WINAMPFILE:
			if (load_winamp_filesel)
				break;
			load_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(load_winamp_filesel,
						  _("Load equalizer preset"));
			gtk_file_dialog_open(load_winamp_filesel, ui_ctx.parent,
					     NULL, load_winamp_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_IMPORT_WINAMPFILE:
			if (import_winamp_filesel)
				break;
			import_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(import_winamp_filesel,
						  _("Import equalizer presets"));
			gtk_file_dialog_open(import_winamp_filesel, ui_ctx.parent,
					     NULL,
					     import_winamp_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_SAVE_PRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_save(&dialog, FALSE);
			break;
		}
		case EQUALIZER_PRESETS_SAVE_AUTOPRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_save(&dialog, TRUE);
			break;
		}
		case EQUALIZER_PRESETS_SAVE_DEFAULT:
		{
			gfloat preamp, bands[EQP_BANDS];

			capture_values(&preamp, bands);
			eqp_store_save(ui_ctx.store, FALSE, "Default", preamp,
				       bands);
			break;
		}
		case EQUALIZER_PRESETS_SAVE_TO_FILE:
		{
			GtkFileDialog *dialog;
			gchar *songname;

			if (save_filesel)
				break;

			dialog = gtk_file_dialog_new();
			save_filesel = dialog;
			gtk_file_dialog_set_title(dialog,
						  _("Save equalizer preset"));

			if ((songname = playlist_get_filename(get_playlist_position()))
			    != NULL)
			{
				gchar *eqname = g_strdup_printf("%s.%s", songname,
								cfg.eqpreset_extension);
				GFile *initial;

				g_free(songname);
				initial = g_file_new_for_path(eqname);
				gtk_file_dialog_set_initial_file(dialog, initial);
				g_object_unref(initial);
				g_free(eqname);
			}

			gtk_file_dialog_save(dialog, ui_ctx.parent, NULL,
					     save_filesel_response, NULL);
			break;
		}
		case EQUALIZER_PRESETS_SAVE_TO_WINAMPFILE:
			if (save_winamp_filesel)
				break;
			save_winamp_filesel = gtk_file_dialog_new();
			gtk_file_dialog_set_title(save_winamp_filesel,
						  _("Save equalizer preset"));
			gtk_file_dialog_save(save_winamp_filesel, ui_ctx.parent,
					     NULL, save_winamp_filesel_response,
					     NULL);
			break;
		case EQUALIZER_PRESETS_DELETE_PRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_delete(&dialog, FALSE);
			break;
		}
		case EQUALIZER_PRESETS_DELETE_AUTOPRESET:
		{
			EqPresetDialog dialog = make_dialog();

			eqpresets_dialog_delete(&dialog, TRUE);
			break;
		}
		case EQUALIZER_PRESETS_CONFIGURE:
			if (!configure_window)
			{
				configure_window = eq_configure_create();
				g_signal_connect(configure_window, "destroy",
						 G_CALLBACK(clear_configure_window),
						 NULL);
			}
			break;
	}
}

static void presets_action(GSimpleAction * action, GVariant * parameter,
			   gpointer data)
{
	(void) action;
	(void) data;

	presets_menu_cb((guint) g_variant_get_int32(parameter));
}

void eqpresets_ui_attach(const EqPresetUi * ui)
{
	static const GActionEntry entries[] =
	{
		{ "activate", presets_action, "i", NULL, NULL }
	};

	ui_ctx = *ui;
	presets_popover = NULL;

	if (!presets_menu)
		create_presets_menu();
	if (!presets_actions)
	{
		presets_actions = g_simple_action_group_new();
		g_action_map_add_action_entries(G_ACTION_MAP(presets_actions),
						entries, 1, NULL);
	}
	gtk_widget_insert_action_group(ui->anchor, "eq",
				       G_ACTION_GROUP(presets_actions));

	presets_popover = gtk_popover_menu_new_from_model_full(
		G_MENU_MODEL(presets_menu), GTK_POPOVER_MENU_NESTED);
	util_menu_install_dismissal(presets_popover, presets_popover);
	gtk_widget_set_parent(presets_popover, ui->anchor);
	gtk_popover_set_has_arrow(GTK_POPOVER(presets_popover), FALSE);
}

void eqpresets_ui_popup(const GdkRectangle * pointing)
{
	if (!presets_popover)
		return;

	gtk_popover_set_pointing_to(GTK_POPOVER(presets_popover), pointing);
	gtk_popover_popup(GTK_POPOVER(presets_popover));
}
