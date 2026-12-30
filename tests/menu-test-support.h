/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMMS_TEST_MENU_SUPPORT_H
#define XMMS_TEST_MENU_SUPPORT_H

#include <gtk/gtk.h>

void menu_test_pump(void);
GtkWidget *menu_test_find_button(GtkWidget * widget, const gchar * text);
gboolean menu_test_widget_has_label(GtkWidget * widget, const gchar * text);
GtkWidget *menu_test_find_popover_with_label(GtkWidget * widget,
					     const gchar * label);
GtkEventController *menu_test_find_controller(GtkWidget * widget,
					      GType type);
void menu_test_hover_button(GtkWidget * button);

#endif
