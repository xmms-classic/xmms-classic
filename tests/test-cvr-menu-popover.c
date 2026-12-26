/* Live popover tests for the CoverViewerXP context menu.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>
#include <string.h>

#include "General/coverviewerxp/cvr_ui.h"

static guint manage_calls;
static guint lyrics_calls;
static guint settings_calls;
static guint fullscreen_calls;

void cvr_manager_show(CvrState *st)
{
	(void) st;
	manage_calls++;
}

void cvr_editor_show(CvrState *st)
{
	(void) st;
	lyrics_calls++;
}

void cvr_dialogs_settings(CvrState *st)
{
	(void) st;
	settings_calls++;
}

void cvr_window_toggle_fullscreen(CvrState *st)
{
	fullscreen_calls++;
	st->cfg.fullscreen = !st->cfg.fullscreen;
}

static void pump_ms(guint ms)
{
	gint64 deadline = g_get_monotonic_time() + (gint64) ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_usleep(2000);
	}
}

static gboolean pump_until(gboolean (*predicate)(gpointer), gpointer data,
			   guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (!predicate(data) && g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_usleep(2000);
	}
	return predicate(data);
}

static GtkWidget *find_popover(GtkWidget *parent)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(parent); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		if (GTK_IS_POPOVER(child))
			return child;
	}
	return NULL;
}

static guint count_popovers(GtkWidget *parent)
{
	GtkWidget *child;
	guint n = 0;

	for (child = gtk_widget_get_first_child(parent); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		if (GTK_IS_POPOVER(child))
			n++;
	}
	return n;
}

static void collect_buttons(GtkWidget *widget, GPtrArray *out)
{
	GtkWidget *child;

	if (g_strcmp0(G_OBJECT_TYPE_NAME(widget), "GtkModelButton") == 0)
		g_ptr_array_add(out, widget);
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
		collect_buttons(child, out);
}

static const gchar *button_label(GtkWidget *button)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(button); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		if (GTK_IS_LABEL(child))
			return gtk_label_get_text(GTK_LABEL(child));
	}
	return NULL;
}

static gboolean popover_items_fit(gpointer data)
{
	GtkWidget *popover = data;
	GPtrArray *buttons;
	gboolean fits = TRUE;
	guint i;

	if (!gtk_widget_get_mapped(popover) ||
	    gtk_widget_get_height(popover) <= 0)
		return FALSE;
	buttons = g_ptr_array_new();
	collect_buttons(popover, buttons);
	if (buttons->len != 4)
		fits = FALSE;
	for (i = 0; fits && i < buttons->len; i++)
	{
		GtkWidget *button = g_ptr_array_index(buttons, i);
		double bx = 0, by = 0;

		if (!gtk_widget_translate_coordinates(button, popover, 0, 0,
						      &bx, &by) ||
		    by + gtk_widget_get_height(button) >
			    (double)gtk_widget_get_height(popover))
			fits = FALSE;
	}
	g_ptr_array_free(buttons, TRUE);
	return fits;
}

static GtkWidget *wait_for_popover_items(GtkWidget *area)
{
	GtkWidget *popover = find_popover(area);

	g_assert_nonnull(popover);
	g_assert_true(pump_until(popover_items_fit, popover, 5000));
	return popover;
}

static void assert_popover_items_fit(GtkWidget *popover)
{
	static const gchar *labels[] = {
		"Manage covers…", "Edit lyrics…", "Fullscreen", "Settings…"
	};
	GPtrArray *buttons = g_ptr_array_new();
	guint i;

	g_assert_true(gtk_widget_get_mapped(popover));
	g_assert_cmpint(gtk_widget_get_height(popover), >, 0);
	collect_buttons(popover, buttons);
	g_assert_cmpuint(buttons->len, ==, 4);
	for (i = 0; i < 4; i++)
	{
		GtkWidget *button = g_ptr_array_index(buttons, i);
		double bx = 0, by = 0;
		gboolean ok;

		g_assert_cmpstr(button_label(button), ==, labels[i]);
		ok = gtk_widget_translate_coordinates(button, popover, 0, 0,
						      &bx, &by);
		g_assert_true(ok);
		g_assert_cmpfloat(by + gtk_widget_get_height(button), <=,
				  (double)gtk_widget_get_height(popover));
	}
	g_ptr_array_free(buttons, TRUE);
}

static gboolean widget_mapped(gpointer data)
{
	return gtk_widget_get_mapped(GTK_WIDGET(data));
}

static GtkWidget *new_fixture(CvrState *st, GtkWidget **window_out)
{
	GtkWidget *window = gtk_window_new();
	GtkWidget *area = gtk_drawing_area_new();

	gtk_window_set_default_size(GTK_WINDOW(window), 550, 464);
	gtk_window_set_child(GTK_WINDOW(window), area);
	*window_out = window;
	memset(st, 0, sizeof(*st));
	st->window = window;
	st->area = area;
	gtk_window_present(GTK_WINDOW(window));
	g_assert_true(pump_until(widget_mapped, window, 5000));
	return area;
}

static gboolean popovers_closed(gpointer data)
{
	return count_popovers(data) == 0;
}

static void close_fixture(GtkWidget *window, GtkWidget *area)
{
	g_assert_true(pump_until(popovers_closed, area, 5000));
	gtk_window_destroy(GTK_WINDOW(window));
	pump_ms(50);
}

static void test_popover_items_fit(void)
{
	CvrState st;
	GtkWidget *window, *area, *popover;

	area = new_fixture(&st, &window);
	cvr_menu_popup(&st, 40, 40);
	popover = wait_for_popover_items(area);
	assert_popover_items_fit(popover);

	gtk_popover_popdown(GTK_POPOVER(popover));
	close_fixture(window, area);
}

static gboolean stall_main_loop_cb(gpointer data)
{
	(void) data;
	g_usleep(500 * G_TIME_SPAN_MILLISECOND);
	return G_SOURCE_REMOVE;
}

static void test_popover_items_fit_after_stalled_loop(void)
{
	CvrState st;
	GtkWidget *window, *area, *popover;

	area = new_fixture(&st, &window);
	g_timeout_add(0, stall_main_loop_cb, NULL);
	cvr_menu_popup(&st, 40, 40);
	popover = wait_for_popover_items(area);
	assert_popover_items_fit(popover);

	gtk_popover_popdown(GTK_POPOVER(popover));
	close_fixture(window, area);
}

static void test_live_buttons_activate(void)
{
	CvrState st;
	GtkWidget *window, *area;
	guint i;

	for (i = 0; i < 4; i++)
	{
		GtkWidget *popover;
		GPtrArray *buttons = g_ptr_array_new();
		gboolean fs_before;
		guint manage_before = manage_calls;
		guint lyrics_before = lyrics_calls;
		guint settings_before = settings_calls;
		guint fullscreen_before = fullscreen_calls;

		area = new_fixture(&st, &window);
		fs_before = st.cfg.fullscreen;
		cvr_menu_popup(&st, 40, 40);
		popover = wait_for_popover_items(area);
		collect_buttons(popover, buttons);
		g_assert_cmpuint(buttons->len, ==, 4);
		g_assert_true(gtk_widget_activate(g_ptr_array_index(buttons, i)));
		close_fixture(window, area);

		g_assert_cmpuint(manage_calls, ==,
				 manage_before + (i == 0 ? 1 : 0));
		g_assert_cmpuint(lyrics_calls, ==,
				 lyrics_before + (i == 1 ? 1 : 0));
		g_assert_cmpuint(fullscreen_calls, ==,
				 fullscreen_before + (i == 2 ? 1 : 0));
		g_assert_cmpuint(settings_calls, ==,
				 settings_before + (i == 3 ? 1 : 0));
		if (i == 2)
			g_assert_true(st.cfg.fullscreen != fs_before);
		g_ptr_array_free(buttons, TRUE);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_add_func("/coverviewerxp-menu/popover-items-fit",
			test_popover_items_fit);
	g_test_add_func("/coverviewerxp-menu/popover-items-fit-after-stalled-loop",
			test_popover_items_fit_after_stalled_loop);
	g_test_add_func("/coverviewerxp-menu/live-buttons-activate",
			test_live_buttons_activate);
	return g_test_run();
}
