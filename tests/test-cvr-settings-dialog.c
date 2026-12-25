/* Headless immediate-apply tests for the CoverViewerXP settings dialog.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_stub_skin.h"

static guint save_calls;
static gboolean last_saved_slideshow;


/* Link-time wraps (see meson --wrap args). */
void __wrap_cvr_request_disable(void)
{
	(void) 0;
}

void __wrap_cvr_config_save(const CvrConfig *cfg)
{
	save_calls++;
	last_saved_slideshow = cfg ? cfg->slideshow : FALSE;
}

void __wrap_cvr_window_apply_skin_size(CvrState *st, gint skin_w,
				       gint skin_h)
{
	(void) st;
	(void) skin_w;
	(void) skin_h;
}

static GtkWidget *find_child(GtkWidget *root, GCallback match,
			     gpointer user)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		gboolean (*is_match)(GtkWidget *, gpointer) =
			(gboolean (*)(GtkWidget *, gpointer)) match;

		if (is_match(child, user))
			return child;
		found = find_child(child, match, user);
		if (found)
			return found;
	}
	return NULL;
}

static gboolean match_check(GtkWidget *w, gpointer label)
{
	return GTK_IS_CHECK_BUTTON(w) &&
	       g_strcmp0(gtk_check_button_get_label(GTK_CHECK_BUTTON(w)),
			 label) == 0;
}

static gboolean match_button(GtkWidget *w, gpointer label)
{
	return GTK_IS_BUTTON(w) &&
	       g_strcmp0(gtk_button_get_label(GTK_BUTTON(w)), label) == 0;
}

static gboolean match_spin(GtkWidget *w, gpointer unused)
{
	(void) unused;
	return GTK_IS_SPIN_BUTTON(w);
}

static gboolean match_entry(GtkWidget *w, gpointer unused)
{
	(void) unused;
	return GTK_IS_EDITABLE(w) && !GTK_IS_SPIN_BUTTON(w);
}

static GtkWidget *find_check(GtkWidget *root, const gchar *label)
{
	return find_child(root, (GCallback) match_check, (gpointer) label);
}

static GtkWidget *find_button(GtkWidget *root, const gchar *label)
{
	return find_child(root, (GCallback) match_button, (gpointer) label);
}

/* The state is owned by the dialog destroy path (cvr_state_free), so
 * every test must destroy the window and never free st itself. */
static CvrState *dialog_state_new(void)
{
	CvrState *st = g_new0(CvrState, 1);

	st->session = -1;
	st->active_line = -1;
	st->settings_window = NULL;
	st->about_window = NULL;
	st->window = NULL;
	cvr_config_init_defaults(&st->cfg);
	cvr_dialogs_settings(st);
	g_assert_nonnull(st->settings_window);
	save_calls = 0;
	return st;
}

static void dialog_close(CvrState *st)
{
	gtk_window_destroy(GTK_WINDOW(st->settings_window));
	g_assert_null(st->settings_window);
}

static void test_glossary_labels_and_close_only(void)
{
	CvrState *st = dialog_state_new();

	g_assert_nonnull(find_check(st->settings_window,
				    "Show cover index strip"));
	g_assert_nonnull(find_check(st->settings_window,
				    "Hide when no cover is available"));
	g_assert_nonnull(find_check(st->settings_window, "Slideshow"));
	g_assert_null(find_check(st->settings_window, "Show picture index"));
	g_assert_null(find_check(st->settings_window, "Skinned"));
	g_assert_null(find_check(st->settings_window, "Fullscreen"));
	g_assert_nonnull(find_button(st->settings_window, "Close"));
	g_assert_null(find_button(st->settings_window, "Apply"));
	dialog_close(st);
}

static void test_checkbox_applies_and_saves_immediately(void)
{
	CvrState *st = dialog_state_new();
	GtkWidget *check = find_check(st->settings_window, "Show title");

	g_assert_true(st->cfg.show_title);
	g_assert_nonnull(check);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), FALSE);
	g_assert_false(st->cfg.show_title);
	g_assert_cmpuint(save_calls, ==, 1);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE);
	g_assert_true(st->cfg.show_title);
	g_assert_cmpuint(save_calls, ==, 2);
	dialog_close(st);
}

static void test_interval_applies_immediately(void)
{
	CvrState *st = dialog_state_new();
	GtkWidget *spin =
		find_child(st->settings_window, (GCallback) match_spin, NULL);

	g_assert_nonnull(spin);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin), 7.0);
	g_assert_cmpint(st->cfg.slideshow_interval_ms, ==, 7000);
	g_assert_cmpuint(save_calls, ==, 1);
	dialog_close(st);
}

static GtkWidget *find_entry_by_suffix(GtkWidget *root, const gchar *suffix)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		if (match_entry(child, NULL) &&
		    g_str_has_suffix(gtk_editable_get_text(
					     GTK_EDITABLE(child)),
				     suffix))
			return child;
		found = find_entry_by_suffix(child, suffix);
		if (found)
			return found;
	}
	return NULL;
}

static gchar *test_covers_dir(void)
{
	const gchar *base = g_getenv("TMPDIR");
	gchar *dir;

	if (!base || !*base)
		base = g_get_tmp_dir();
	dir = g_build_filename(base, "cvr-settings-test-covers", NULL);
	return dir;
}

static void remove_test_covers_dir(gchar *dir)
{
	/* cvr_ensure_dir may have created it; drop it so nothing leaks. */
	if (dir)
	{
		rmdir(dir);
		g_free(dir);
	}
}

static void test_entry_applies_on_activate_and_focus_out(void)
{
	CvrState *st = dialog_state_new();
	GtkWidget *dir = find_entry_by_suffix(st->settings_window, "Covers");
	GtkWidget *title = find_entry_by_suffix(st->settings_window, "%a)");
	GtkWidget *font = find_entry_by_suffix(st->settings_window, "Sans 10");
	gchar *covers = test_covers_dir();

	g_assert_nonnull(dir);
	g_assert_nonnull(title);
	g_assert_nonnull(font);
	gtk_editable_set_text(GTK_EDITABLE(dir), covers);
	/* Typing alone must not apply. */
	g_assert_cmpuint(save_calls, ==, 0);
	g_signal_emit_by_name(dir, "activate");
	g_assert_cmpstr(st->cfg.cover_directory, ==, covers);
	g_assert_cmpuint(save_calls, ==, 1);

	gtk_editable_set_text(GTK_EDITABLE(title), "new format");
	/* Emulate focus-out by emitting "leave" on the entry's focus
	 * controller (grab_focus is not reliable headless). */
	{
		GListModel *controllers =
			gtk_widget_observe_controllers(title);
		gpointer item;
		guint i = 0;
		gboolean left = FALSE;

		while (g_list_model_get_n_items(controllers) > i)
		{
			GtkEventController *controller;

			item = g_list_model_get_item(controllers, i++);
			if (!GTK_IS_EVENT_CONTROLLER_FOCUS(item))
				continue;
			controller = GTK_EVENT_CONTROLLER(item);
			g_signal_emit_by_name(controller, "leave");
			left = TRUE;
			g_object_unref(item);
			break;
		}
		g_object_unref(controllers);
		g_assert_true(left);
	}
	g_assert_cmpstr(st->cfg.title_format, ==, "new format");
	g_assert_cmpuint(save_calls, ==, 2);
	dialog_close(st);
	remove_test_covers_dir(covers);
}

static void test_close_keeps_applied_changes(void)
{
	CvrState *st = dialog_state_new();
	GtkWidget *check = find_check(st->settings_window, "Slideshow");
	GtkWidget *close_btn = find_button(st->settings_window, "Close");

	g_assert_nonnull(close_btn);
	/* Slideshow defaults to FALSE, so turn it on: a real change. */
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE);
	g_assert_true(st->cfg.slideshow);
	g_assert_cmpuint(save_calls, ==, 1);
	dialog_close(st);
	/* Closing discards nothing: the last save carried the applied
	 * value, so nothing was lost at close time. */
	g_assert_true(last_saved_slideshow);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	gtk_init();
	cvr_stub_skin_set(FALSE);
	g_test_add_func("/coverviewerxp-settings/labels-and-close-only",
			test_glossary_labels_and_close_only);
	g_test_add_func("/coverviewerxp-settings/checkbox-applies-immediately",
			test_checkbox_applies_and_saves_immediately);
	g_test_add_func("/coverviewerxp-settings/interval-applies-immediately",
			test_interval_applies_immediately);
	g_test_add_func("/coverviewerxp-settings/entry-activate-and-focus-out",
			test_entry_applies_on_activate_and_focus_out);
	g_test_add_func("/coverviewerxp-settings/close-keeps-applied-changes",
			test_close_keeps_applied_changes);
	return g_test_run();
}
