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
#include "util_menu.h"

/*
 * Manage… lists presets and auto presets side by side and offers
 * load, rename, delete, Winamp EQF import and export. Presets are
 * shown grouped under selectable header rows (eq_presets_group_list.c):
 * they move between groups by drag or the Move to… flyout, and a
 * selected header renames or dissolves the whole group. Preset file
 * dialogs live in eq_presets_files.c; deleting a preset that carries
 * the active preset mark clears the mark, as does renaming it.
 */

static GtkWidget *manage_window = NULL;
static GtkWidget *manage_presets_list = NULL;
static GtkWidget *manage_auto_list = NULL;

static GtkWidget *rename_window = NULL, *rename_entry;
static gchar *rename_old = NULL;
static gboolean rename_automatic = FALSE;
static gboolean rename_group = FALSE;

static GtkWidget *newgroup_window = NULL, *newgroup_entry;
static GtkWidget *move_popover = NULL;
static GSimpleActionGroup *manage_actions = NULL;
static gchar *move_preset = NULL;

static EqPresetDialog manage_ctx;

static void manage_refill(void);

static void clear_widget_ptr(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static gboolean manage_changed(gpointer data)
{
	(void) data;

	manage_refill();
	return FALSE;
}

static GtkWidget *manage_pane(GtkWidget * hbox, const gchar * title,
			      GtkWidget ** listbox_ptr)
{
	GtkWidget *vbox, *header, *scrolled_window, *listbox;

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_hexpand(vbox, TRUE);
	gtk_box_append(GTK_BOX(hbox), vbox);

	header = gtk_label_new(title);
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), header);

	scrolled_window = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_window),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	gtk_box_append(GTK_BOX(vbox), scrolled_window);
	gtk_widget_set_vexpand(scrolled_window, TRUE);

	listbox = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox),
					GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(listbox),
						  FALSE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_window),
				      listbox);
	*listbox_ptr = listbox;
	return listbox;
}

static GtkWidget *manage_selected_list(void)
{
	if (gtk_list_box_get_selected_row(GTK_LIST_BOX(manage_presets_list)))
		return manage_presets_list;
	if (gtk_list_box_get_selected_row(GTK_LIST_BOX(manage_auto_list)))
		return manage_auto_list;
	return NULL;
}

static gboolean row_is_group(const gchar * kind)
{
	return kind && g_str_equal(kind, "group");
}

static gboolean manage_selection(gchar ** name, gboolean * automatic,
				 const gchar ** kind)
{
	GtkWidget *list;
	GtkListBoxRow *row;
	const gchar *text;

	*name = NULL;

	list = manage_selected_list();
	if (!list)
		return FALSE;

	*automatic = (list == manage_auto_list);
	row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list));
	*kind = eqpresets_group_list_row_kind(row);
	text = eqpresets_list_row_name(row);
	if (!text || !text[0])
		return FALSE;
	*name = g_strdup(text);
	return TRUE;
}

static void manage_refill(void)
{
	eqpresets_list_clear(GTK_LIST_BOX(manage_presets_list));
	eqpresets_group_list_fill(GTK_LIST_BOX(manage_presets_list),
				  manage_ctx.store);
	eqpresets_list_clear(GTK_LIST_BOX(manage_auto_list));
	eqpresets_list_fill(GTK_LIST_BOX(manage_auto_list),
			    eqp_store_list(manage_ctx.store, TRUE));
}

static void manage_load(GtkWidget * widget, gpointer data)
{
	gchar *name = NULL;
	gboolean automatic;
	const gchar *kind;
	EqPreset *preset;

	(void) widget;
	(void) data;

	if (!manage_selection(&name, &automatic, &kind) || row_is_group(kind))
	{
		g_free(name);
		return;
	}
	preset = eqp_store_find(manage_ctx.store, automatic, name);
	g_free(name);
	if (!preset || !manage_ctx.apply)
		return;

	manage_ctx.apply(preset->preamp, preset->bands);
	eq_state_set_active_preset(automatic ? NULL : preset->name);
}

static void rename_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;
	const gchar *active;

	(void) widget;
	(void) data;

	text = gtk_editable_get_text(GTK_EDITABLE(rename_entry));
	if (text[0])
	{
		if (rename_group)
		{
			if (eqp_store_rename_group(manage_ctx.store,
						   rename_old, text))
			{
				gtk_window_destroy(GTK_WINDOW
						   (rename_window));
				manage_refill();
			}
			else
				eqpresets_show_alert(manage_ctx.parent,
						     _("A group with that "
						       "name already "
						       "exists."), text);
			return;
		}
		eqp_store_rename(manage_ctx.store, rename_automatic,
				 rename_old, text);
		active = eq_state_get_active_preset();
		if (!rename_automatic && active && !strcasecmp(active, rename_old))
			eq_state_set_active_preset(text);
	}
	gtk_window_destroy(GTK_WINDOW(rename_window));
}

static void manage_rename(GtkWidget * widget, gpointer data)
{
	gchar *name;
	gboolean automatic;
	const gchar *kind;

	(void) widget;
	(void) data;

	if (manage_selection(&name, &automatic, &kind))
	{
		rename_automatic = automatic;
		rename_group = row_is_group(kind);
		g_free(rename_old);
		rename_old = name;
		eqpresets_entry_dialog_show(&rename_window, &rename_entry,
					    manage_ctx.parent,
					    rename_group ? _("Rename group") :
					    _("Rename preset"), rename_old,
					    G_CALLBACK(rename_ok));
	}
}

static void manage_move_action(GSimpleAction * action, GVariant * parameter,
			       gpointer data)
{
	(void) action;
	(void) data;

	if (move_preset)
	{
		eqp_store_set_group(manage_ctx.store, move_preset,
				    g_variant_get_string(parameter, NULL));
		manage_refill();
	}
}

static void manage_newgroup_ok(GtkWidget * widget, gpointer data)
{
	const gchar *text;

	(void) widget;
	(void) data;

	text = gtk_editable_get_text(GTK_EDITABLE(newgroup_entry));
	if (text[0] && move_preset)
	{
		eqp_store_set_group(manage_ctx.store, move_preset, text);
		manage_refill();
	}
	gtk_window_destroy(GTK_WINDOW(newgroup_window));
}

static void manage_move_new_action(GSimpleAction * action,
				   GVariant * parameter, gpointer data)
{
	(void) action;
	(void) parameter;
	(void) data;

	eqpresets_entry_dialog_show(&newgroup_window, &newgroup_entry,
				    manage_ctx.parent, _("New group"), "",
				    G_CALLBACK(manage_newgroup_ok));
}

static void manage_move_clicked(GtkWidget * widget, gpointer data)
{
	const gchar *kind;
	gchar *name;
	gboolean automatic;
	GMenu *menu;

	(void) data;

	if (!manage_selection(&name, &automatic, &kind) || automatic ||
	    row_is_group(kind))
	{
		g_free(name);
		return;
	}
	g_free(move_preset);
	move_preset = name;

	if (move_popover)
		gtk_widget_unparent(move_popover);
	menu = eqpresets_group_list_move_menu(manage_ctx.store);
	move_popover = util_menu_flyout_new(G_MENU_MODEL(menu),
					    G_ACTION_GROUP(manage_actions));
	g_object_unref(menu);
	gtk_widget_set_parent(move_popover, widget);
	gtk_popover_popup(GTK_POPOVER(move_popover));
}

static void manage_delete_response(GObject * source, GAsyncResult * result,
				   gpointer data)
{
	GtkAlertDialog *dialog = GTK_ALERT_DIALOG(source);
	gchar *name = data;
	GError *error = NULL;
	gint response;

	response = gtk_alert_dialog_choose_finish(dialog, result, &error);
	g_clear_error(&error);
	if (response == 1 && name)
	{
		if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(dialog),
						      "group")))
		{
			eqp_store_dissolve_group(manage_ctx.store, name);
			manage_refill();
		}
		else
		{
			gboolean automatic =
				GPOINTER_TO_INT(g_object_get_data
						(G_OBJECT(dialog),
						 "automatic"));
			const gchar *active = eq_state_get_active_preset();

			eqp_store_delete(manage_ctx.store, automatic, name);
			if (!automatic && active && !strcasecmp(active, name))
				eq_state_set_active_preset(NULL);
			manage_refill();
		}
	}
	g_free(name);
}

static void manage_delete(GtkWidget * widget, gpointer data)
{
	GtkAlertDialog *alert;
	gchar *name;
	gboolean automatic;
	const gchar *kind;
	gboolean group;
	const gchar *buttons[] = { _("Cancel"), _("Delete"), NULL };

	(void) widget;
	(void) data;

	if (!manage_selection(&name, &automatic, &kind))
		return;
	group = row_is_group(kind);

	alert = gtk_alert_dialog_new("%s",
				     group ?
				     _("Delete group? Its presets become "
				       "ungrouped.") :
				     _("Delete preset?"));
	gtk_alert_dialog_set_detail(alert, name);
	gtk_alert_dialog_set_buttons(alert, buttons);
	gtk_alert_dialog_set_cancel_button(alert, 0);
	gtk_alert_dialog_set_default_button(alert, 0);
	g_object_set_data(G_OBJECT(alert), "automatic",
			  GINT_TO_POINTER(automatic));
	g_object_set_data(G_OBJECT(alert), "group",
			  GINT_TO_POINTER(group));
	gtk_alert_dialog_choose(alert, manage_ctx.parent, NULL,
				manage_delete_response, name);
	g_object_unref(alert);
}

void eqpresets_dialog_manage(const EqPresetDialog * dialog)
{
	GtkWidget *vbox, *lists, *left, *right, *bbox;

	manage_ctx = *dialog;

	eqpresets_files_set_changed(manage_changed);
	eqpresets_group_list_set_changed(manage_changed);

	if (manage_window)
	{
		manage_refill();
		gtk_window_present(GTK_WINDOW(manage_window));
		return;
	}

	if (!manage_actions)
	{
		static const GActionEntry entries[] =
		{
			{ "move", manage_move_action, "s", NULL, NULL },
			{ "move-new", manage_move_new_action, NULL, NULL,
			  NULL }
		};

		manage_actions = g_simple_action_group_new();
		g_action_map_add_action_entries(G_ACTION_MAP(manage_actions),
						entries, 2, NULL);
	}

	manage_window = gtk_window_new();
	g_signal_connect(manage_window, "destroy",
			 G_CALLBACK(clear_widget_ptr), &manage_window);
	gtk_widget_insert_action_group(manage_window, "mg",
				       G_ACTION_GROUP(manage_actions));
	gtk_window_set_transient_for(GTK_WINDOW(manage_window),
				     manage_ctx.parent);
	gtk_window_set_title(GTK_WINDOW(manage_window),
			     _("Manage Equalizer Presets"));
	gtk_window_set_default_size(GTK_WINDOW(manage_window), 520, 380);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(manage_window), vbox);

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(vbox), lists);

	manage_pane(lists, _("Presets"), &manage_presets_list);
	manage_pane(lists, _("Auto presets"), &manage_auto_list);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(vbox), bbox);

	left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_append(GTK_BOX(bbox), left);
	right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_halign(right, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(bbox), right);

	{
		GtkWidget *load, *move_btn, *rename_btn, *delete_btn,
			*import_btn, *export_btn, *close_btn;

		load = gtk_button_new_with_label(_("Load"));
		g_signal_connect(load, "clicked", G_CALLBACK(manage_load),
				 NULL);
		gtk_box_append(GTK_BOX(left), load);

		move_btn = gtk_button_new_with_label(_("Move to…"));
		g_signal_connect(move_btn, "clicked",
				 G_CALLBACK(manage_move_clicked), NULL);
		g_signal_connect(move_btn, "destroy",
				 G_CALLBACK(clear_widget_ptr), &move_popover);
		gtk_box_append(GTK_BOX(left), move_btn);

		rename_btn = gtk_button_new_with_label(_("Rename…"));
		g_signal_connect(rename_btn, "clicked",
				 G_CALLBACK(manage_rename), NULL);
		gtk_box_append(GTK_BOX(left), rename_btn);

		delete_btn = gtk_button_new_with_label(_("Delete"));
		g_signal_connect(delete_btn, "clicked",
				 G_CALLBACK(manage_delete), NULL);
		gtk_box_append(GTK_BOX(left), delete_btn);

		import_btn = gtk_button_new_with_label(_("Import EQF…"));
		g_signal_connect(import_btn, "clicked",
				 G_CALLBACK(eqpresets_files_import),
				 &manage_ctx);
		gtk_box_append(GTK_BOX(right), import_btn);

		export_btn = gtk_button_new_with_label(_("Export…"));
		g_signal_connect(export_btn, "clicked",
				 G_CALLBACK(eqpresets_files_export),
				 &manage_ctx);
		gtk_box_append(GTK_BOX(right), export_btn);

		close_btn = gtk_button_new_with_label(_("Close"));
		g_signal_connect_swapped(close_btn, "clicked",
					 G_CALLBACK(gtk_window_destroy),
					 manage_window);
		gtk_box_append(GTK_BOX(right), close_btn);
	}

	manage_refill();
	gtk_window_present(GTK_WINDOW(manage_window));
}
