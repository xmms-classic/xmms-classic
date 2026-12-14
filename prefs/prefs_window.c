#include "prefs_window.h"

#include "prefs_options.h"
#include "prefs_plugin.h"
#include "prefplugin.h"
#include "libxmms/util.h"
#include "i18n.h"

struct PrefsWindow
{
	GtkWidget *window;
	GtkWidget *notebook;
	GtkWidget *ok;
	PrefPluginPage *output_page;
	PrefPluginPage *vis_page;
	PrefPluginPage *vis_client_page;
	guint vis_page_index;
	PrefsOptions *options;
};

static gboolean prefs_window_apply(PrefsWindow *window)
{
	gboolean options_ok;
	gboolean output_ok;

	options_ok = prefs_options_write(window->options);
	output_ok = prefplugin_page_commit(window->output_page);
	return options_ok && output_ok;
}

static void apply_failed(void)
{
	xmms_show_message(_("Preferences"),
			  _("Unable to apply preferences to the player."),
			  _("OK"), FALSE, NULL, NULL);
}

static void prefs_window_ok_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	if (!prefs_window_apply(window))
	{
		apply_failed();
		return;
	}
	gtk_window_destroy(GTK_WINDOW(window->window));
}

/* Both sections on the Visualizations page poll only while that page is
 * the selected one; a hidden page leaves the core alone. */
static void sync_polling(PrefsWindow *window, guint page_num)
{
	gboolean visible = page_num == window->vis_page_index;

	prefplugin_page_set_visible(window->vis_page, visible);
	prefplugin_page_set_visible(window->vis_client_page, visible);
}

static void notebook_switch_page(GtkNotebook *notebook, GtkWidget *child,
				 guint page_num, gpointer data)
{
	PrefsWindow *window = data;

	(void) notebook;
	(void) child;
	sync_polling(window, page_num);
}

static void prefs_window_cancel_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	gtk_window_destroy(GTK_WINDOW(window->window));
}

static void prefs_window_apply_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	if (!prefs_window_apply(window))
		apply_failed();
}

PrefsWindow *prefs_window_new(PrefsClient *client)
{
	PrefsWindow *window = g_new0(PrefsWindow, 1);
	GtkWidget *vbox, *hbox, *button;
	GtkWidget *audio_vbox, *vis_box;
	PrefPluginPage *page;

	window->window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window->window), _("Preferences"));
	gtk_window_set_resizable(GTK_WINDOW(window->window), FALSE);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(window->window), vbox);
	window->notebook = gtk_notebook_new();
	xmms_box_pack_start(GTK_BOX(vbox), window->notebook, TRUE, 0);

	audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_INPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox), prefplugin_page_widget(page),
			    TRUE, 0);
	window->output_page =
		prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_OUTPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox),
			    prefplugin_page_widget(window->output_page),
			    FALSE, 0);
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook), audio_vbox,
				 gtk_label_new(_("Audio I/O Plugins")));

	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_EFFECT));
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook),
				 prefplugin_page_widget(page),
				 gtk_label_new(_("Effects Plugins")));

	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_GENERAL));
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook),
				 prefplugin_page_widget(page),
				 gtk_label_new(_("General Plugins")));

	window->vis_page =
		prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_VIS));
	vis_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	xmms_box_pack_start(GTK_BOX(vis_box),
			    prefplugin_page_widget(window->vis_page),
			    TRUE, 0);
	window->vis_page_index = gtk_notebook_append_page(
		GTK_NOTEBOOK(window->notebook), vis_box,
		gtk_label_new(_("Visualization Plugins")));

	/* The vis host plugins ride below the classic in-process list:
	 * always rendered, checkbox-only, no configure or about. */
	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_VIS_CLIENT));
	window->vis_client_page = page;
	xmms_box_pack_start(GTK_BOX(vis_box),
			    prefplugin_page_widget(page), TRUE, 0);
	g_signal_connect(window->notebook, "switch-page",
			 G_CALLBACK(notebook_switch_page), window);
	sync_polling(window, gtk_notebook_get_current_page(
		GTK_NOTEBOOK(window->notebook)));

	window->options = prefs_options_new(client);
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook),
				 prefs_options_options_page(window->options),
				 gtk_label_new(_("Options")));
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook),
				 prefs_options_fonts_page(window->options),
				 gtk_label_new(_("Fonts")));
	gtk_notebook_append_page(GTK_NOTEBOOK(window->notebook),
				 prefs_options_title_page(window->options),
				 gtk_label_new(_("Title")));

	hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(hbox), TRUE);
	gtk_widget_set_halign(hbox, GTK_ALIGN_END);
	xmms_box_pack_start(GTK_BOX(vbox), hbox, FALSE, 0);

	window->ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(window->ok, "clicked",
			 G_CALLBACK(prefs_window_ok_clicked), window);
	xmms_box_pack_start(GTK_BOX(hbox), window->ok, TRUE, 0);
	button = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect(button, "clicked",
			 G_CALLBACK(prefs_window_cancel_clicked), window);
	xmms_box_pack_start(GTK_BOX(hbox), button, TRUE, 0);
	button = gtk_button_new_with_label(_("Apply"));
	g_signal_connect(button, "clicked",
			 G_CALLBACK(prefs_window_apply_clicked), window);
	xmms_box_pack_start(GTK_BOX(hbox), button, TRUE, 0);

	gtk_window_set_default_widget(GTK_WINDOW(window->window), window->ok);
	if (!prefs_options_read(window->options))
	{
		gtk_window_destroy(GTK_WINDOW(window->window));
		g_free(window);
		return NULL;
	}

	return window;
}

GtkWidget *prefs_window_widget(PrefsWindow *window)
{
	return window->window;
}

void prefs_window_show_vis_page(PrefsWindow *window)
{
	gtk_notebook_set_current_page(GTK_NOTEBOOK(window->notebook),
				      window->vis_page_index);
	sync_polling(window, window->vis_page_index);
}
