/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef FLYOUT_MENU_H
#define FLYOUT_MENU_H

#include "util_menu.h"

#define UTIL_MENU_FLYOUT_ATTACH_OFFSET 9

typedef struct UtilFlyoutLevel UtilFlyoutLevel;

typedef struct
{
	UtilFlyoutLevel *level;
	gchar *action_name;
	GVariant *target;
	GMenuModel *submenu;
	GtkWidget *indicator;
} UtilFlyoutRow;

struct UtilFlyoutLevel
{
	GtkWidget *popover;
	GtkWidget *box;
	GActionGroup *actions;
	UtilFlyoutLevel *root;
	UtilFlyoutLevel *parent;
	UtilFlyoutLevel *child;
	GtkWidget *trigger_button;
	GtkWidget *hover_button;
	GPtrArray *items;
	guint hover_tag;
	gboolean has_rows;
	gboolean separator_pending;
	gboolean has_indicators;
};

GtkWidget *util_flyout_menu_new(GtkWidget **box_out);
GtkWidget *util_flyout_menu_item_new(GtkAccessibleRole role);
void util_flyout_update_state(GtkWidget *button, UtilFlyoutRow *row,
			      GVariant *state);
void util_flyout_item_set_label(GtkWidget *item, const gchar *label);
void util_flyout_item_set_submenu(GtkWidget *item, gboolean submenu);
void util_flyout_item_set_enabled(GtkWidget *item, gboolean enabled);
void util_flyout_item_set_expanded(GtkWidget *item, gboolean expanded);
void util_flyout_install_navigation(UtilFlyoutLevel *level);
void util_flyout_focus_first(UtilFlyoutLevel *level);
void util_flyout_cancel_hover(UtilFlyoutLevel *level);
void util_flyout_close_child(UtilFlyoutLevel *level);
void util_flyout_dismiss(UtilFlyoutLevel *root);
void util_flyout_activate_row(UtilFlyoutRow *row, GtkWidget *button);
const gchar *util_flyout_action_name(GActionGroup *actions,
				     const gchar *action);
void util_flyout_watch_actions(UtilFlyoutLevel *level);

#endif
