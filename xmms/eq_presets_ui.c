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
#include "eq_presets_ui.h"
#include "util_menu.h"

/*
 * The presets popup is a session menu: everything in it acts on the
 * equalizer right now. Configuration lives in the preferences client,
 * preset management (rename, delete, import, export) lives in the
 * Manage dialog. The Load submenu is rebuilt from the preset store on
 * every popup: ungrouped presets first, then one submenu per preset
 * group. The check mark on "eq.load" is derived from the current
 * curve at each rebuild.
 */

static GMenu *presets_menu = NULL;
static GMenu *presets_load_menu = NULL;
static GSimpleActionGroup *presets_actions = NULL;
static GSimpleAction *presets_load_action = NULL;
static GtkWidget *presets_popover = NULL;

static GtkFileDialog *load_filesel = NULL;

static EqPresetUi ui_ctx;

enum
{
	EQUALIZER_PRESETS_SAVE_AS, EQUALIZER_PRESETS_FLAT,
	EQUALIZER_PRESETS_FROM_FILE, EQUALIZER_PRESETS_MANAGE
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

static void show_alert(const gchar * message, const gchar * detail)
{
	GtkAlertDialog *alert;

	alert = gtk_alert_dialog_new("%s", message);
	gtk_alert_dialog_set_detail(alert, detail);
	gtk_alert_dialog_show(alert, ui_ctx.parent);
	g_object_unref(alert);
}

static void apply_values(gfloat preamp, const gfloat bands[EQP_BANDS])
{
	if (ui_ctx.apply)
		ui_ctx.apply(preamp, bands);
}

static void load_filesel_response(GObject * source, GAsyncResult * result,
				  gpointer data)
{
	gchar *filename;
	gfloat preamp, bands[EQP_BANDS];
	gboolean loaded = FALSE;

	(void) data;

	filename = file_path(gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source),
							 result, NULL));
	load_filesel = NULL;
	if (filename)
	{
		FILE *file;

		if (ui_ctx.capture)
			ui_ctx.capture(&preamp, &bands[0]);

		/* Content sniffing: the EQF parser validates the
		 * "Winamp EQ library file" header, so it is safe to
		 * try it first regardless of the file name. */
		if ((file = fopen(filename, "rb")) != NULL)
		{
			loaded = eqp_read_winamp_eqf(file, &preamp, &bands[0]);
			fclose(file);
		}
		if (!loaded)
			loaded = eqp_read_xmms_preset_file(filename, &preamp,
							   &bands[0]);

		if (loaded)
			apply_values(preamp, bands);
		else
			show_alert(_("Unable to load equalizer preset."),
				   filename);
		g_free(filename);
	}
	g_object_unref(source);
}

static gint presets_name_cmp(gconstpointer a, gconstpointer b)
{
	return strcasecmp(((const EqPreset *) a)->name,
			  ((const EqPreset *) b)->name);
}

GList *eqpresets_menu_order(const EqPresetStore * store)
{
	GList *presets, *node, *order = NULL, *groups, *gnode;

	g_return_val_if_fail(store != NULL, NULL);

	presets = g_list_copy((GList *) eqp_store_list(store, FALSE));
	presets = g_list_sort(presets, presets_name_cmp);

	for (node = presets; node; node = g_list_next(node))
		if (!((EqPreset *) node->data)->group)
			order = g_list_append(order, node->data);

	groups = eqp_store_groups(store);
	for (gnode = groups; gnode; gnode = g_list_next(gnode))
		for (node = presets; node; node = g_list_next(node))
		{
			EqPreset *preset = node->data;

			if (preset->group &&
			    !strcasecmp(preset->group, gnode->data))
				order = g_list_append(order, preset);
		}
	g_list_free_full(groups, g_free);
	g_list_free(presets);
	return order;
}

gchar *eqpresets_matching_preset(const EqPresetStore * store,
				 void (*capture) (gfloat * preamp,
						  gfloat bands[EQP_BANDS]))
{
	gfloat preamp, bands[EQP_BANDS];
	gint preamp_pos, band_pos[EQP_BANDS];
	GList *order, *node;
	gchar *name = NULL;
	gint i;

	if (!capture)
		return g_strdup("");
	capture(&preamp, &bands[0]);
	preamp_pos = eq_value_to_position(preamp);
	for (i = 0; i < EQP_BANDS; i++)
		band_pos[i] = eq_value_to_position(bands[i]);

	order = eqpresets_menu_order(store);
	for (node = order; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (eq_value_to_position(preset->preamp) != preamp_pos)
			continue;
		for (i = 0; i < EQP_BANDS; i++)
			if (eq_value_to_position(preset->bands[i]) !=
			    band_pos[i])
				break;
		if (i == EQP_BANDS)
		{
			name = g_strdup(preset->name);
			break;
		}
	}
	g_list_free(order);
	return name ? name : g_strdup("");
}

static void presets_menu_item(GMenu * menu, const gchar * name)
{
	GMenuItem *item;

	item = g_menu_item_new(name, NULL);
	g_menu_item_set_action_and_target(item, "eq.load", "s", name);
	g_menu_append_item(menu, item);
	g_object_unref(item);
}

static void presets_load_refresh(void)
{
	const GList *preset_list;
	GList *order, *groups, *node, *gnode;
	GMenu *section;
	gchar *active;

	g_menu_remove_all(G_MENU(presets_load_menu));

	preset_list = eqp_store_list(ui_ctx.store, FALSE);
	if (!preset_list)
	{
		g_menu_append(G_MENU(presets_load_menu), _("(no presets)"),
			      NULL);
		g_simple_action_set_state(presets_load_action,
					  g_variant_new_string(""));
		return;
	}

	order = eqpresets_menu_order(ui_ctx.store);

	section = g_menu_new();
	for (node = order; node; node = g_list_next(node))
		if (!((EqPreset *) node->data)->group)
			presets_menu_item(section,
					  ((EqPreset *) node->data)->name);
	if (g_menu_model_get_n_items(G_MENU_MODEL(section)))
		g_menu_append_section(G_MENU(presets_load_menu), NULL,
				      G_MENU_MODEL(section));
	g_object_unref(section);

	section = g_menu_new();
	groups = eqp_store_groups(ui_ctx.store);
	for (gnode = groups; gnode; gnode = g_list_next(gnode))
	{
		GMenu *submenu = g_menu_new();

		for (node = order; node; node = g_list_next(node))
		{
			EqPreset *preset = node->data;

			if (preset->group &&
			    !strcasecmp(preset->group, gnode->data))
				presets_menu_item(submenu, preset->name);
		}
		g_menu_append_submenu(section, (const gchar *) gnode->data,
				      G_MENU_MODEL(submenu));
		g_object_unref(submenu);
	}
	g_list_free_full(groups, g_free);
	if (g_menu_model_get_n_items(G_MENU_MODEL(section)))
		g_menu_append_section(G_MENU(presets_load_menu), NULL,
				      G_MENU_MODEL(section));
	g_object_unref(section);

	active = eqpresets_matching_preset(ui_ctx.store, ui_ctx.capture);
	g_simple_action_set_state(presets_load_action,
				  g_variant_new_string(active));
	g_free(active);
	g_list_free(order);
}

static void create_presets_menu(void)
{
	GMenu *section;

	presets_menu = g_menu_new();

	presets_load_menu = g_menu_new();
	g_menu_append_submenu(presets_menu, _("Load"),
			      G_MENU_MODEL(presets_load_menu));

	section = g_menu_new();
	presets_menu_append(section, _("Save as…"),
			    EQUALIZER_PRESETS_SAVE_AS);
	presets_menu_append(section, _("Flat response"),
			    EQUALIZER_PRESETS_FLAT);
	presets_menu_append(section, _("From file…"),
			    EQUALIZER_PRESETS_FROM_FILE);
	g_menu_append_section(presets_menu, NULL, G_MENU_MODEL(section));
	g_object_unref(section);

	section = g_menu_new();
	presets_menu_append(section, _("Manage…"),
			    EQUALIZER_PRESETS_MANAGE);
	g_menu_append_section(presets_menu, NULL, G_MENU_MODEL(section));
	g_object_unref(section);
}

static void load_preset_activate(GSimpleAction * action,
				 GVariant * parameter, gpointer data)
{
	const gchar *name;
	EqPreset *preset;

	(void) action;
	(void) data;

	name = g_variant_get_string(parameter, NULL);
	preset = eqp_store_find(ui_ctx.store, FALSE, name);
	if (preset)
		apply_values(preset->preamp, preset->bands);
}

static void presets_action(GSimpleAction * action, GVariant * parameter,
			   gpointer data)
{
	guint action_id;
	EqPresetDialog dialog;

	(void) action;
	(void) data;

	action_id = (guint) g_variant_get_int32(parameter);

	dialog.store = ui_ctx.store;
	dialog.parent = ui_ctx.parent;
	dialog.apply = ui_ctx.apply;
	dialog.capture = ui_ctx.capture;

	switch (action_id)
	{
		case EQUALIZER_PRESETS_SAVE_AS:
			eqpresets_dialog_save_as(&dialog);
			break;
		case EQUALIZER_PRESETS_FLAT:
		{
			gfloat bands[EQP_BANDS] = { 0 };

			apply_values(0, bands);
			break;
		}
		case EQUALIZER_PRESETS_FROM_FILE:
			if (!load_filesel)
			{
				load_filesel = gtk_file_dialog_new();
				gtk_file_dialog_set_title(load_filesel,
							  _("Load equalizer preset"));
				gtk_file_dialog_open(load_filesel,
						     ui_ctx.parent, NULL,
						     load_filesel_response,
						     NULL);
			}
			break;
		case EQUALIZER_PRESETS_MANAGE:
			eqpresets_dialog_manage(&dialog);
			break;
	}
}

void eqpresets_ui_attach(const EqPresetUi * ui)
{
	static const GActionEntry entries[] =
	{
		{ "activate", presets_action, "i", NULL, NULL },
		{ "load", load_preset_activate, "s", "''", NULL }
	};

	ui_ctx = *ui;
	presets_popover = NULL;

	if (!presets_menu)
		create_presets_menu();
	if (!presets_actions)
	{
		presets_actions = g_simple_action_group_new();
		g_action_map_add_action_entries(G_ACTION_MAP(presets_actions),
						entries, 2, NULL);
		presets_load_action =
			G_SIMPLE_ACTION(g_action_map_lookup_action
					(G_ACTION_MAP(presets_actions),
					 "load"));
	}
	gtk_widget_insert_action_group(ui->anchor, "eq",
				       G_ACTION_GROUP(presets_actions));

	presets_load_refresh();

	presets_popover = util_menu_flyout_new(G_MENU_MODEL(presets_menu),
					       G_ACTION_GROUP(presets_actions));
	gtk_widget_set_parent(presets_popover, ui->anchor);
}

void eqpresets_ui_popup(const GdkRectangle * pointing)
{
	if (!presets_popover)
		return;

	presets_load_refresh();
	gtk_popover_set_pointing_to(GTK_POPOVER(presets_popover), pointing);
	gtk_popover_popup(GTK_POPOVER(presets_popover));
}
