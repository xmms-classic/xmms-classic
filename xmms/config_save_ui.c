/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "main_internal.h"
#include "config_save_ui.h"
#include "libxmms/xmms_paths.h"

static GtkWidget *error_window;
static GtkWidget *error_label;
static GtkWidget *conflict_window;
static GtkWidget *conflict_label;
static guint conflict_shown_serial;
static guint conflict_dismissed_serial;
static gboolean conflict_have_dismissed;
static gboolean conflict_dismiss_on_close = TRUE;
static GtkWidget *shutdown_window;
static GtkWidget *shutdown_label;
static ConfigSaveUiAction shutdown_retry_action;
static ConfigSaveUiAction shutdown_exit_action;
static gpointer shutdown_action_data;
static guint shown_serial;
static guint dismissed_serial;
static gboolean have_dismissed;
static gboolean dismiss_on_close = TRUE;

static void update_error_text(const gchar *error)
{
	gchar *path = xmms_user_path("config");
	gchar *text = g_strdup_printf(
		_("XMMS could not save its configuration to:\n%s\n\n%s\n\n"
		  "Your changes remain active in this session. XMMS will "
		  "retry automatically; choose Retry to try again now."),
		path, error);

	gtk_label_set_text(GTK_LABEL(error_label), text);
	g_free(path);
	g_free(text);
}

static void close_error_window(void)
{
	GtkWidget *window = error_window;

	if (!window)
		return;
	error_window = NULL;
	error_label = NULL;
	dismiss_on_close = FALSE;
	gtk_window_destroy(GTK_WINDOW(window));
	dismiss_on_close = TRUE;
}

static void dismiss_current(void)
{
	if (shown_serial)
	{
		dismissed_serial = shown_serial;
		have_dismissed = TRUE;
	}
	close_error_window();
}

static void retry_clicked(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	config_save_retry();
}

static void dismiss_clicked(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	dismiss_current();
}

static gboolean error_close_requested(GtkWindow *window, gpointer data)
{
	(void) window;
	(void) data;
	if (dismiss_on_close && shown_serial)
	{
		dismissed_serial = shown_serial;
		have_dismissed = TRUE;
	}
	return FALSE;
}

static void error_window_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	error_window = NULL;
	error_label = NULL;
}

static void create_error_window(void)
{
	GtkWidget *box, *buttons, *retry, *dismiss;

	error_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(error_window),
			     _("Unable to save configuration"));
	if (mainwin)
		gtk_window_set_transient_for(GTK_WINDOW(error_window),
					     GTK_WINDOW(mainwin));
	gtk_window_set_modal(GTK_WINDOW(error_window), FALSE);
	gtk_window_set_resizable(GTK_WINDOW(error_window), FALSE);
	g_signal_connect(error_window, "close-request",
			 G_CALLBACK(error_close_requested), NULL);
	g_signal_connect(error_window, "destroy",
			 G_CALLBACK(error_window_destroyed), NULL);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(box, 12);
	gtk_widget_set_margin_end(box, 12);
	gtk_widget_set_margin_top(box, 12);
	gtk_widget_set_margin_bottom(box, 12);
	gtk_window_set_child(GTK_WINDOW(error_window), box);
	error_label = gtk_label_new("");
	gtk_label_set_wrap(GTK_LABEL(error_label), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(error_label), 60);
	gtk_label_set_xalign(GTK_LABEL(error_label), 0.0f);
	gtk_box_append(GTK_BOX(box), error_label);
	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(buttons, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(box), buttons);
	retry = gtk_button_new_with_label(_("Retry"));
	g_signal_connect(retry, "clicked", G_CALLBACK(retry_clicked), NULL);
	gtk_box_append(GTK_BOX(buttons), retry);
	dismiss = gtk_button_new_with_label(_("Dismiss"));
	g_signal_connect(dismiss, "clicked", G_CALLBACK(dismiss_clicked),
			 NULL);
	gtk_box_append(GTK_BOX(buttons), dismiss);
	gtk_window_set_default_widget(GTK_WINDOW(error_window), retry);
}

static void config_save_ui_observer(gboolean failed, const gchar *error,
				    guint serial, gpointer data)
{
	(void) data;
	if (!failed)
	{
		have_dismissed = FALSE;
		dismissed_serial = 0;
		shown_serial = 0;
		close_error_window();
		return;
	}
	if (!mainwin || xmms_quitting)
		return;
	if (have_dismissed && dismissed_serial == serial)
		return;
	if (!error_window)
	{
		create_error_window();
		shown_serial = serial;
		update_error_text(error);
		gtk_window_present(GTK_WINDOW(error_window));
	}
	else if (shown_serial != serial)
	{
		shown_serial = serial;
		update_error_text(error);
		gtk_window_present(GTK_WINDOW(error_window));
	}
}

static void close_conflict_window(void)
{
	GtkWidget *window = conflict_window;

	if (!window)
		return;
	conflict_window = NULL;
	conflict_label = NULL;
	conflict_dismiss_on_close = FALSE;
	gtk_window_destroy(GTK_WINDOW(window));
	conflict_dismiss_on_close = TRUE;
}

static void update_conflict_text(const gchar *message)
{
	gchar *text = g_strdup_printf(
		_("XMMS merged shared configuration and kept the saved "
		  "value:\n\n%s\n\nReview the saved preferences before "
		  "changing them again."),
		message ? message : "");

	gtk_label_set_text(GTK_LABEL(conflict_label), text);
	g_free(text);
}

static void conflict_dismiss_clicked(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	if (conflict_shown_serial)
	{
		conflict_dismissed_serial = conflict_shown_serial;
		conflict_have_dismissed = TRUE;
	}
	close_conflict_window();
}

static gboolean conflict_close_requested(GtkWindow *window, gpointer data)
{
	(void) window;
	(void) data;
	if (conflict_dismiss_on_close && conflict_shown_serial)
	{
		conflict_dismissed_serial = conflict_shown_serial;
		conflict_have_dismissed = TRUE;
	}
	return FALSE;
}

static void conflict_window_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
	conflict_window = NULL;
	conflict_label = NULL;
}

static void create_conflict_window(void)
{
	GtkWidget *box, *buttons, *dismiss;

	conflict_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(conflict_window),
			     _("Configuration conflict"));
	if (mainwin)
		gtk_window_set_transient_for(GTK_WINDOW(conflict_window),
					     GTK_WINDOW(mainwin));
	gtk_window_set_modal(GTK_WINDOW(conflict_window), FALSE);
	gtk_window_set_resizable(GTK_WINDOW(conflict_window), FALSE);
	g_signal_connect(conflict_window, "close-request",
			 G_CALLBACK(conflict_close_requested), NULL);
	g_signal_connect(conflict_window, "destroy",
			 G_CALLBACK(conflict_window_destroyed), NULL);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(box, 12);
	gtk_widget_set_margin_end(box, 12);
	gtk_widget_set_margin_top(box, 12);
	gtk_widget_set_margin_bottom(box, 12);
	gtk_window_set_child(GTK_WINDOW(conflict_window), box);
	conflict_label = gtk_label_new("");
	gtk_label_set_wrap(GTK_LABEL(conflict_label), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(conflict_label), 60);
	gtk_label_set_xalign(GTK_LABEL(conflict_label), 0.0f);
	gtk_box_append(GTK_BOX(box), conflict_label);
	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(buttons, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(box), buttons);
	dismiss = gtk_button_new_with_label(_("Dismiss"));
	g_signal_connect(dismiss, "clicked",
			 G_CALLBACK(conflict_dismiss_clicked), NULL);
	gtk_box_append(GTK_BOX(buttons), dismiss);
	gtk_window_set_default_widget(GTK_WINDOW(conflict_window), dismiss);
}

static void config_save_ui_conflict_observer(const gchar *message,
					     guint serial, gpointer data)
{
	(void) data;
	if (!mainwin || xmms_quitting)
		return;
	if (conflict_have_dismissed && conflict_dismissed_serial == serial)
		return;
	if (!conflict_window)
	{
		create_conflict_window();
		conflict_shown_serial = serial;
		update_conflict_text(message);
		gtk_window_present(GTK_WINDOW(conflict_window));
	}
	else if (conflict_shown_serial != serial)
	{
		conflict_shown_serial = serial;
		update_conflict_text(message);
		gtk_window_present(GTK_WINDOW(conflict_window));
	}
}

static void shutdown_retry_clicked(GtkWidget *widget, gpointer data)
{
	ConfigSaveUiAction action = shutdown_retry_action;
	gpointer action_data = shutdown_action_data;

	(void) widget;
	(void) data;
	config_save_ui_close_shutdown_error();
	if (action)
		action(action_data);
}

static void shutdown_exit_clicked(GtkWidget *widget, gpointer data)
{
	ConfigSaveUiAction action = shutdown_exit_action;
	gpointer action_data = shutdown_action_data;

	(void) widget;
	(void) data;
	config_save_ui_close_shutdown_error();
	if (action)
		action(action_data);
}

static gboolean shutdown_close_requested(GtkWindow *window, gpointer data)
{
	(void) window;
	(void) data;
	shutdown_exit_clicked(NULL, NULL);
	return TRUE;
}

void config_save_ui_close_shutdown_error(void)
{
	if (!shutdown_window)
		return;
	gtk_window_destroy(GTK_WINDOW(shutdown_window));
	shutdown_window = NULL;
	shutdown_label = NULL;
}

void config_save_ui_show_shutdown_error(const gchar *message,
					ConfigSaveUiAction retry,
					ConfigSaveUiAction exit_anyway,
					gpointer data)
{
	GtkWidget *box, *buttons, *retry_button, *exit_button;

	config_save_ui_close_shutdown_error();
	close_error_window();
	shutdown_retry_action = retry;
	shutdown_exit_action = exit_anyway;
	shutdown_action_data = data;
	shutdown_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(shutdown_window),
			     _("Unable to save configuration"));
	if (mainwin)
		gtk_window_set_transient_for(GTK_WINDOW(shutdown_window),
					     GTK_WINDOW(mainwin));
	gtk_window_set_modal(GTK_WINDOW(shutdown_window), FALSE);
	gtk_window_set_resizable(GTK_WINDOW(shutdown_window), FALSE);
	g_signal_connect(shutdown_window, "close-request",
			 G_CALLBACK(shutdown_close_requested), NULL);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(box, 12);
	gtk_widget_set_margin_end(box, 12);
	gtk_widget_set_margin_top(box, 12);
	gtk_widget_set_margin_bottom(box, 12);
	gtk_window_set_child(GTK_WINDOW(shutdown_window), box);
	shutdown_label = gtk_label_new(message ? message : "");
	gtk_label_set_wrap(GTK_LABEL(shutdown_label), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(shutdown_label), 60);
	gtk_label_set_xalign(GTK_LABEL(shutdown_label), 0.0f);
	gtk_box_append(GTK_BOX(box), shutdown_label);
	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(buttons, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(box), buttons);
	retry_button = gtk_button_new_with_label(_("Retry"));
	g_signal_connect(retry_button, "clicked",
			 G_CALLBACK(shutdown_retry_clicked), NULL);
	gtk_box_append(GTK_BOX(buttons), retry_button);
	exit_button = gtk_button_new_with_label(_("Exit Anyway"));
	g_signal_connect(exit_button, "clicked",
			 G_CALLBACK(shutdown_exit_clicked), NULL);
	gtk_box_append(GTK_BOX(buttons), exit_button);
	gtk_window_set_default_widget(GTK_WINDOW(shutdown_window),
				      exit_button);
	gtk_widget_grab_focus(exit_button);
	gtk_window_present(GTK_WINDOW(shutdown_window));
}

void config_save_ui_init(void)
{
	config_save_set_observer(config_save_ui_observer, NULL);
	config_save_set_conflict_observer(
		config_save_ui_conflict_observer, NULL);
}
