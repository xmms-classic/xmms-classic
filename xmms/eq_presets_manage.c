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

#include "eq_presets_dialog.h"
#include "eq_presets_dialog_internal.h"
#include "util_menu.h"

static GtkWidget *manage_window = NULL;
static GtkWidget *manage_presets_list = NULL;
static GtkWidget *manage_auto_list = NULL;
static GtkWidget *load_btn, *move_btn, *rename_btn, *delete_btn;

static GtkWidget *rename_window = NULL, *rename_entry;
static gchar *rename_old = NULL;
static gboolean rename_automatic = FALSE;
static gboolean rename_group = FALSE;

static GtkWidget *newgroup_window = NULL, *newgroup_entry;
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
			      const gchar * empty)
{
	GtkWidget *vbox, *header, *scrolled_window, *listbox, *placeholder;

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_hexpand(vbox, TRUE);
	gtk_box_append(GTK_BOX(hbox), vbox);

	header = gtk_label_new_with_mnemonic(title);
	gtk_widget_add_css_class(header, "heading");
	gtk_widget_set_halign(header, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(vbox), header);

	scrolled_window = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_window),
				       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scrolled_window), TRUE);
	gtk_box_append(GTK_BOX(vbox), scrolled_window);
	gtk_widget_set_vexpand(scrolled_window, TRUE);

	listbox = gtk_list_box_new();
	gtk_label_set_mnemonic_widget(GTK_LABEL(header), listbox);
	placeholder = gtk_label_new(empty);
	gtk_label_set_wrap(GTK_LABEL(placeholder), TRUE);
	gtk_widget_add_css_class(placeholder, "dim-label");
	gtk_list_box_set_placeholder(GTK_LIST_BOX(listbox), placeholder);
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox),
					GTK_SELECTION_SINGLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(listbox),
						  FALSE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_window),
				      listbox);
	return listbox;
}

static gboolean row_is_group(const gchar * kind)
{
	return kind && g_str_equal(kind, "group");
}

static const gchar *manage_row_name(GtkListBoxRow * row)
{
	if (row_is_group(eqpresets_group_list_row_kind(row)))
		return g_object_get_data(G_OBJECT(row), "row-group");
	return eqpresets_list_row_name(row);
}

static void manage_row_selected(GtkListBox * list, GtkListBoxRow * row,
				gpointer other)
{
	gboolean group = row_is_group(eqpresets_group_list_row_kind(row));
	gboolean preset = row && !group;
	gboolean editable = manage_row_name(row) != NULL;

	if (row)
		gtk_list_box_unselect_all(GTK_LIST_BOX(other));
	gtk_widget_set_sensitive(load_btn, preset);
	gtk_widget_set_sensitive(move_btn, preset &&
				 GTK_WIDGET(list) == manage_presets_list);
	gtk_widget_set_sensitive(rename_btn, editable);
	gtk_widget_set_sensitive(delete_btn, editable);
	gtk_button_set_label(GTK_BUTTON(rename_btn), group ?
			     _("Rename group") : _("Rename preset"));
	gtk_button_set_label(GTK_BUTTON(delete_btn), group ?
			     _("Delete group") : _("Delete preset"));
}

static gboolean manage_selection(gchar ** name, gboolean * automatic,
				 const gchar ** kind)
{
	GtkListBoxRow *row;
	const gchar *text;

	*name = NULL;

	row = gtk_list_box_get_selected_row(GTK_LIST_BOX(manage_presets_list));
	*automatic = !row;
	if (!row)
		row = gtk_list_box_get_selected_row(GTK_LIST_BOX(manage_auto_list));
	*kind = eqpresets_group_list_row_kind(row);
	text = manage_row_name(row);
	if (!text || !text[0])
		return FALSE;
	*name = g_strdup(text);
	return TRUE;
}

static void manage_refill(void)
{
	if (!manage_window)
		return;
	eqpresets_list_clear(GTK_LIST_BOX(manage_presets_list));
	eqpresets_group_list_fill(GTK_LIST_BOX(manage_presets_list),
				  manage_ctx.store);
	eqpresets_list_clear(GTK_LIST_BOX(manage_auto_list));
	eqpresets_list_fill(GTK_LIST_BOX(manage_auto_list),
			    eqp_store_list(manage_ctx.store, TRUE));
}

static void manage_reselect(const gchar * name, gboolean automatic, gboolean group)
{
	GtkListBox *list = GTK_LIST_BOX(automatic ? manage_auto_list : manage_presets_list);
	GtkListBoxRow *row;
	gint i = 0;

	while ((row = gtk_list_box_get_row_at_index(list, i++)))
	{
		if (group == row_is_group(eqpresets_group_list_row_kind(row)) &&
		    !g_strcmp0(name, manage_row_name(row)))
		{
			gtk_list_box_select_row(list, row);
			gtk_widget_grab_focus(GTK_WIDGET(row));
			break;
		}
	}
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
}

static void rename_ok(GtkWidget * widget, gpointer data)
{
	g_autofree gchar *text = gtk_editable_get_chars(GTK_EDITABLE(rename_entry), 0, -1);

	(void) widget;
	(void) data;

	g_strstrip(text);
	if (!text[0])
		return;
	if (rename_group)
	{
		if (!eqp_store_rename_group(manage_ctx.store, rename_old, text))
		{
			eqpresets_show_alert(GTK_WINDOW(rename_window),
					     _("A group with that name already exists."), text);
			return;
		}
	}
	else
	{
		if (strcmp(text, rename_old) &&
		    eqp_store_find(manage_ctx.store, rename_automatic, text))
		{
			eqpresets_show_alert(GTK_WINDOW(rename_window),
					     _("A preset with that name already exists."), text);
			return;
		}
		eqp_store_rename(manage_ctx.store, rename_automatic,
				 rename_old, text);
	}
	gtk_window_destroy(GTK_WINDOW(rename_window));
	manage_refill();
	manage_reselect(text, rename_automatic, rename_group);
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
					    GTK_WINDOW(manage_window),
					    rename_group ? _("Rename group") :
					    _("Rename preset"), _("Rename"), rename_old,
					    G_CALLBACK(rename_ok));
	}
}

static void manage_move_popup(GtkMenuButton * button, gpointer data)
{
	GMenu *menu = eqpresets_group_list_move_menu(manage_ctx.store);
	GtkWidget *popover = util_menu_flyout_new(G_MENU_MODEL(menu),
						  G_ACTION_GROUP(manage_actions));

	gtk_menu_button_set_popover(button, popover);
	g_object_unref(menu);
}

static void manage_newgroup_ok(GtkWidget * widget, gpointer data)
{
	g_autofree gchar *text = gtk_editable_get_chars(GTK_EDITABLE(newgroup_entry), 0, -1);

	(void) widget;
	(void) data;

	g_strstrip(text);
	if (!text[0] || !move_preset)
		return;
	eqp_store_set_group(manage_ctx.store, move_preset, text);
	gtk_window_destroy(GTK_WINDOW(newgroup_window));
	manage_refill();
	manage_reselect(move_preset, FALSE, FALSE);
}

static void manage_move_action(GSimpleAction * action, GVariant * parameter,
			       gpointer data)
{
	GtkListBox *list = GTK_LIST_BOX(manage_presets_list);
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);

	if (!row || row_is_group(eqpresets_group_list_row_kind(row)))
		return;
	g_free(move_preset);
	move_preset = g_strdup(eqpresets_list_row_name(row));
	if (parameter)
	{
		eqp_store_set_group(manage_ctx.store, move_preset,
				    g_variant_get_string(parameter, NULL));
		manage_refill();
		manage_reselect(move_preset, FALSE, FALSE);
		return;
	}
	eqpresets_entry_dialog_show(&newgroup_window, &newgroup_entry,
				    GTK_WINDOW(manage_window), _("New group"),
				    _("Create group"), "",
				    G_CALLBACK(manage_newgroup_ok));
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

			eqp_store_delete(manage_ctx.store, automatic, name);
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
	gtk_alert_dialog_choose(alert, GTK_WINDOW(manage_window), NULL,
				manage_delete_response, name);
	g_object_unref(alert);
}

static GtkWidget *manage_button(GtkWidget * box, const gchar * label,
				GCallback clicked)
{
	GtkWidget *button = gtk_button_new_with_label(label);

	g_signal_connect(button, "clicked", clicked, &manage_ctx);
	gtk_box_append(GTK_BOX(box), button);
	return button;
}

void eqpresets_dialog_manage(const EqPresetDialog * dialog)
{
	GtkWidget *vbox, *lists, *actions, *footer, *close;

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
			{ "move-new", manage_move_action, NULL, NULL, NULL }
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
	gtk_window_set_default_size(GTK_WINDOW(manage_window), 720, 500);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(manage_window), vbox);

	lists = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_set_homogeneous(GTK_BOX(lists), TRUE);
	gtk_widget_set_vexpand(lists, TRUE);
	gtk_box_append(GTK_BOX(vbox), lists);

	manage_presets_list = manage_pane(lists, _("_Presets"), _("No presets"));
	manage_auto_list = manage_pane(lists, _("_Auto presets"), _("No auto presets"));

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_box_append(GTK_BOX(vbox), actions);
	load_btn = manage_button(actions, _("Load preset"), G_CALLBACK(manage_load));
	move_btn = gtk_menu_button_new();
	gtk_menu_button_set_label(GTK_MENU_BUTTON(move_btn), _("Move to group"));
	gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(move_btn), TRUE);
	gtk_menu_button_set_create_popup_func(GTK_MENU_BUTTON(move_btn),
					      manage_move_popup, NULL, NULL);
	gtk_box_append(GTK_BOX(actions), move_btn);
	rename_btn = manage_button(actions, _("Rename preset"), G_CALLBACK(manage_rename));
	delete_btn = manage_button(actions, _("Delete preset"), G_CALLBACK(manage_delete));

	gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_box_append(GTK_BOX(vbox), footer);
	manage_button(footer, _("Import EQF"), G_CALLBACK(eqpresets_files_import));
	manage_button(footer, _("Export current settings"), G_CALLBACK(eqpresets_files_export));
	close = gtk_button_new_with_label(_("Close"));
	gtk_widget_set_hexpand(close, TRUE);
	gtk_widget_set_halign(close, GTK_ALIGN_END);
	g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_window_destroy),
				 manage_window);
	gtk_box_append(GTK_BOX(footer), close);

	g_signal_connect(manage_presets_list, "row-selected",
			 G_CALLBACK(manage_row_selected), manage_auto_list);
	g_signal_connect(manage_auto_list, "row-selected",
			 G_CALLBACK(manage_row_selected), manage_presets_list);
	manage_row_selected(GTK_LIST_BOX(manage_presets_list), NULL, NULL);

	manage_refill();
	gtk_window_present(GTK_WINDOW(manage_window));
}
