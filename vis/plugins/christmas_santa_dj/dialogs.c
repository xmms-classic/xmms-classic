/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include <gio/gio.h>
#include <gtk/gtk.h>
#include <glib/gstdio.h>

#include "xmms/i18n.h"
#include "dialogs.h"

typedef enum
{
	PREF_PIPE,
	PREF_STROBE,
	PREF_KEEP_AWAKE,
	PREF_COUNT
} PreferenceIndex;

typedef struct
{
	const gchar *name;
	gint enabled;
} SantaPreference;

static SantaPreference preferences[PREF_COUNT] = {
	{ "santa-dj-pipe", TRUE },
	{ "santa-dj-strobe", TRUE },
	{ "santa-dj-keep-awake", TRUE }
};
static gint preference_holders;
static gboolean preferences_loaded;
static GFileMonitor *config_monitor;
static GFileMonitor *root_monitor;

static void clear_monitor(GFileMonitor **monitor)
{
	if (!*monitor)
		return;
	g_file_monitor_cancel(*monitor);
	g_clear_object(monitor);
}

static void dialog_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	santa_dj_preferences_shutdown();
}

static GtkWidget *new_dialog(const gchar *title, const gchar *heading,
			     GtkWidget **box_out)
{
	GtkWidget *window = gtk_window_new();
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *label = gtk_label_new(heading);

	gtk_window_set_title(GTK_WINDOW(window), title);
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_widget_add_css_class(label, "title-2");
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), label);
	gtk_widget_set_margin_start(box, 18);
	gtk_widget_set_margin_end(box, 18);
	gtk_widget_set_margin_top(box, 18);
	gtk_widget_set_margin_bottom(box, 18);
	gtk_window_set_child(GTK_WINDOW(window), box);
	g_signal_connect(window, "destroy", G_CALLBACK(dialog_destroyed), NULL);
	santa_dj_preferences_init();
	*box_out = box;
	return window;
}

static void add_close_button(GtkWidget *window, GtkWidget *box)
{
	GtkWidget *close = gtk_button_new_with_label(_("Close"));

	gtk_widget_set_halign(close, GTK_ALIGN_END);
	g_signal_connect_swapped(close, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	gtk_box_append(GTK_BOX(box), close);
	gtk_window_set_default_widget(GTK_WINDOW(window), close);
}

static gchar *config_path(const gchar *name)
{
	return g_build_filename(g_get_user_config_dir(), "xmms-classic",
				name, NULL);
}

static gboolean read_setting(const gchar *name)
{
	g_autofree gchar *path = config_path(name);
	g_autofree gchar *contents = NULL;

	if (!g_file_get_contents(path, &contents, NULL, NULL))
		return TRUE;
	g_strstrip(contents);
	return g_strcmp0(contents, "disabled") != 0;
}

static void refresh_preferences(void)
{
	guint i;

	for (i = 0; i < PREF_COUNT; i++)
		g_atomic_int_set(&preferences[i].enabled,
				 read_setting(preferences[i].name));
}

static gchar *config_directory(void)
{
	return g_build_filename(g_get_user_config_dir(), "xmms-classic", NULL);
}

static void directory_changed(GFileMonitor *monitor, GFile *file,
			      GFile *other, GFileMonitorEvent event,
			      gpointer data)
{
	(void) monitor;
	(void) file;
	(void) other;
	(void) event;
	(void) data;
	refresh_preferences();
}

static void root_changed(GFileMonitor *monitor, GFile *file, GFile *other,
			 GFileMonitorEvent event, gpointer data);

static void start_config_monitor(void)
{
	g_autofree gchar *directory = config_directory();
	g_autofree gchar *root_path = NULL;
	GFile *file;
	GFileMonitor *monitor;
	GError *error = NULL;

	if (config_monitor)
		return;
	if (g_file_test(directory, G_FILE_TEST_IS_DIR))
	{
		file = g_file_new_for_path(directory);
		monitor = g_file_monitor_directory(
			file, G_FILE_MONITOR_WATCH_MOVES, NULL, &error);
		g_object_unref(file);
		if (monitor)
		{
			config_monitor = monitor;
			clear_monitor(&root_monitor);
			g_signal_connect(config_monitor, "changed",
					 G_CALLBACK(directory_changed), NULL);
		}
		else if (error)
			g_error_free(error);
		return;
	}
	if (root_monitor)
		return;
	root_path = g_strdup(g_get_user_config_dir());
	if (!g_file_test(root_path, G_FILE_TEST_IS_DIR))
		return;
	file = g_file_new_for_path(root_path);
	root_monitor = g_file_monitor_directory(
		file, G_FILE_MONITOR_WATCH_MOVES, NULL, &error);
	g_object_unref(file);
	if (root_monitor)
		g_signal_connect(root_monitor, "changed",
				 G_CALLBACK(root_changed), NULL);
	else if (error)
		g_error_free(error);
}

static void root_changed(GFileMonitor *monitor, GFile *file, GFile *other,
			 GFileMonitorEvent event, gpointer data)
{
	(void) monitor;
	(void) file;
	(void) other;
	(void) event;
	(void) data;
	start_config_monitor();
	refresh_preferences();
}

static void ensure_preferences_loaded(void)
{
	if (preferences_loaded)
		return;
	preferences_loaded = TRUE;
	refresh_preferences();
}

void santa_dj_preferences_init(void)
{
	if (preference_holders == 0)
	{
		ensure_preferences_loaded();
		start_config_monitor();
	}
	preference_holders++;
}

void santa_dj_preferences_shutdown(void)
{
	if (preference_holders == 0)
		return;
	preference_holders--;
	if (preference_holders > 0)
		return;
	clear_monitor(&config_monitor);
	clear_monitor(&root_monitor);
	preferences_loaded = FALSE;
}

static gboolean preference_enabled(SantaPreference *preference)
{
	ensure_preferences_loaded();
	return g_atomic_int_get(&preference->enabled) != 0;
}

gboolean santa_dj_pipe_enabled(void)
{
	return preference_enabled(&preferences[PREF_PIPE]);
}

gboolean santa_dj_keep_awake_enabled(void)
{
	return preference_enabled(&preferences[PREF_KEEP_AWAKE]);
}

gboolean santa_dj_strobe_enabled(void)
{
	return preference_enabled(&preferences[PREF_STROBE]);
}

static void toggle_setting(GtkCheckButton *button, gpointer data)
{
	gint index = GPOINTER_TO_INT(data);
	SantaPreference *preference = &preferences[index];
	g_autofree gchar *path = config_path(preference->name);
	g_autofree gchar *dir = g_path_get_dirname(path);
	gboolean enabled = gtk_check_button_get_active(button);

	ensure_preferences_loaded();
	if (g_mkdir_with_parents(dir, 0700) != 0 ||
	    !g_file_set_contents(path, enabled ? "enabled\n" : "disabled\n", -1, NULL))
	{
		g_warning("Santa DJ: could not update %s", path);
		g_signal_handlers_block_by_func(button, toggle_setting, data);
		gtk_check_button_set_active(button, !enabled);
		g_signal_handlers_unblock_by_func(button, toggle_setting, data);
	}
	else
	{
		g_atomic_int_set(&preference->enabled, enabled);
		start_config_monitor();
	}
}

static GtkWidget *add_section(GtkWidget *box, const gchar *title)
{
	GtkWidget *section = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget *heading = gtk_label_new(title);

	gtk_label_set_xalign(GTK_LABEL(heading), 0.0);
	gtk_widget_add_css_class(heading, "heading");
	gtk_box_append(GTK_BOX(section), heading);
	gtk_box_append(GTK_BOX(box), section);
	return section;
}

void santa_dj_show_configure(void)
{
	GtkWidget *box;
	GtkWidget *window = new_dialog(
		_("Santa DJ Visualization Configuration"),
		_("Santa DJ Visualization"), &box);
	GtkWidget *scene = add_section(box, _("Scene"));
	GtkWidget *fullscreen = add_section(box, _("Fullscreen"));
	GtkWidget *pipe = gtk_check_button_new_with_label(
		_("Santa tobacco pipe"));
	GtkWidget *strobe = gtk_check_button_new_with_label(
		_("Strobe lights on strong beats"));
	GtkWidget *keep_awake = gtk_check_button_new_with_label(
		_("Keep screen awake"));
	GtkWidget *drinks = gtk_check_button_new_with_label(
		_("Empty drinks accumulating over time"));

	gtk_check_button_set_active(GTK_CHECK_BUTTON(pipe), santa_dj_pipe_enabled());
	g_signal_connect(pipe, "toggled", G_CALLBACK(toggle_setting),
			 GINT_TO_POINTER(PREF_PIPE));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(strobe), santa_dj_strobe_enabled());
	g_signal_connect(strobe, "toggled", G_CALLBACK(toggle_setting),
			 GINT_TO_POINTER(PREF_STROBE));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(keep_awake),
				    santa_dj_keep_awake_enabled());
	gtk_widget_set_tooltip_text(
		keep_awake,
		_("Prevents the screen saver while the visualization is "
		   "fullscreen."));
	g_signal_connect(keep_awake, "toggled", G_CALLBACK(toggle_setting),
			 GINT_TO_POINTER(PREF_KEEP_AWAKE));
	gtk_widget_set_sensitive(drinks, FALSE);
	gtk_box_append(GTK_BOX(scene), pipe);
	gtk_box_append(GTK_BOX(scene), strobe);
	gtk_box_append(GTK_BOX(scene), drinks);
	gtk_box_append(GTK_BOX(fullscreen), keep_awake);
	add_close_button(window, box);
	gtk_window_present(GTK_WINDOW(window));
}

void santa_dj_show_about(void)
{
	GtkWidget *box;
	GtkWidget *window = new_dialog(_("About Santa DJ Visualization"),
				       _("Santa DJ Visualization"), &box);
	GtkWidget *details = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	GtkWidget *author = gtk_label_new(_("Tuomo Tuunanen"));
	GtkWidget *created = gtk_label_new(_("Created in December 2026"));
	GtkWidget *shortcuts = gtk_label_new(_("Keyboard shortcuts"));
	GtkWidget *fullscreen = gtk_label_new(
		_("F11 or Alt+Enter: Toggle fullscreen"));
	GtkWidget *leave = gtk_label_new(_("Escape: Leave fullscreen"));

	gtk_label_set_xalign(GTK_LABEL(author), 0.0);
	gtk_label_set_xalign(GTK_LABEL(created), 0.0);
	gtk_label_set_xalign(GTK_LABEL(shortcuts), 0.0);
	gtk_label_set_xalign(GTK_LABEL(fullscreen), 0.0);
	gtk_label_set_xalign(GTK_LABEL(leave), 0.0);
	gtk_widget_add_css_class(created, "dim-label");
	gtk_widget_add_css_class(shortcuts, "heading");
	gtk_widget_set_margin_top(shortcuts, 8);
	gtk_box_append(GTK_BOX(details), author);
	gtk_box_append(GTK_BOX(details), created);
	gtk_box_append(GTK_BOX(details), shortcuts);
	gtk_box_append(GTK_BOX(details), fullscreen);
	gtk_box_append(GTK_BOX(details), leave);
	gtk_box_append(GTK_BOX(box), details);
	add_close_button(window, box);
	gtk_window_present(GTK_WINDOW(window));
}
