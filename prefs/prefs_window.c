#include "prefs_window.h"

#include <gdk/gdkkeysyms.h>

#include "prefs_options.h"
#include "prefs_plugin.h"
#include "prefplugin.h"
#include "libxmms/util.h"
#include "i18n.h"

struct PrefsWindow
{
	GtkWidget *window;
	GtkWidget *stack;
	GtkWidget *vis_box;
	GtkWidget *ok;
	PrefPluginPage *output_page;
	PrefPluginPage *vis_page;
	PrefPluginPage *vis_client_page;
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
static void sync_polling(PrefsWindow *window)
{
	gboolean visible = gtk_stack_get_visible_child(
		GTK_STACK(window->stack)) == window->vis_box;

	prefplugin_page_set_visible(window->vis_page, visible);
	prefplugin_page_set_visible(window->vis_client_page, visible);
}

static void stack_switch_page(GObject *stack, GParamSpec *pspec,
			      gpointer data)
{
	(void) stack;
	(void) pspec;
	sync_polling(data);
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

static gboolean prefs_window_key_pressed(GtkEventControllerKey *controller,
					 guint keyval, guint keycode,
					 GdkModifierType state, gpointer data)
{
	PrefsWindow *window = data;

	(void) controller;
	(void) keycode;
	(void) state;
	if (keyval != GDK_KEY_Escape)
		return FALSE;
	gtk_window_destroy(GTK_WINDOW(window->window));
	return TRUE;
}

static void add_page(PrefsWindow *window, GtkWidget *child,
		     const gchar *name, const gchar *title)
{
	gtk_stack_add_titled(GTK_STACK(window->stack), child, name, title);
}

static GtkWidget *action_button(const gchar *label, GCallback callback,
				gpointer data)
{
	GtkWidget *button = gtk_button_new_with_label(label);

	g_signal_connect(button, "clicked", callback, data);
	return button;
}

PrefsWindow *prefs_window_new(PrefsClient *client)
{
	PrefsWindow *window = g_new0(PrefsWindow, 1);
	GtkWidget *vbox, *content, *actions, *left, *right, *sidebar;
	GtkWidget *audio_vbox, *vis_box;
	PrefPluginPage *page;
	GtkEventController *keys;

	window->window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window->window), _("Preferences"));
	gtk_window_set_default_size(GTK_WINDOW(window->window), 860, 640);
	gtk_widget_set_size_request(window->window, 640, 460);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(vbox, 12);
	gtk_widget_set_margin_end(vbox, 12);
	gtk_widget_set_margin_top(vbox, 12);
	gtk_widget_set_margin_bottom(vbox, 12);
	gtk_window_set_child(GTK_WINDOW(window->window), vbox);

	content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	xmms_box_pack_start(GTK_BOX(vbox), content, TRUE, 0);

	window->stack = gtk_stack_new();
	gtk_stack_set_transition_type(GTK_STACK(window->stack),
				      GTK_STACK_TRANSITION_TYPE_NONE);
	gtk_widget_set_hexpand(window->stack, TRUE);
	gtk_widget_set_vexpand(window->stack, TRUE);

	sidebar = gtk_stack_sidebar_new();
	gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(sidebar),
				    GTK_STACK(window->stack));
	gtk_widget_set_size_request(sidebar, 180, -1);
	gtk_box_append(GTK_BOX(content), sidebar);
	gtk_box_append(GTK_BOX(content), window->stack);

	audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_vexpand(audio_vbox, TRUE);
	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_INPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox), prefplugin_page_widget(page),
			    TRUE, 0);
	window->output_page =
		prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_OUTPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox),
			    prefplugin_page_widget(window->output_page),
			    FALSE, 0);
	add_page(window, audio_vbox, "audio", _("Audio I/O"));

	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_EFFECT));
	add_page(window, prefplugin_page_widget(page), "effects",
		 _("Effects Plugins"));

	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_GENERAL));
	add_page(window, prefplugin_page_widget(page), "general",
		 _("General Plugins"));

	window->vis_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	vis_box = window->vis_box;
	gtk_widget_set_vexpand(vis_box, TRUE);
	window->vis_page =
		prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_VIS));
	xmms_box_pack_start(GTK_BOX(vis_box),
			    prefplugin_page_widget(window->vis_page),
			    TRUE, 0);
	/* The vis host plugins ride below the classic in-process list:
	 * always rendered, checkbox-only, no configure or about. */
	page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_VIS_CLIENT));
	window->vis_client_page = page;
	xmms_box_pack_start(GTK_BOX(vis_box),
			    prefplugin_page_widget(page), TRUE, 0);
	add_page(window, vis_box, "vis", _("Visualization Plugins"));

	window->options = prefs_options_new(client);
	add_page(window, prefs_options_options_page(window->options),
		 "options", _("Options"));
	add_page(window, prefs_options_fonts_page(window->options),
		 "fonts", _("Fonts"));
	add_page(window, prefs_options_title_page(window->options),
		 "title", _("Title"));

	g_signal_connect(window->stack, "notify::visible-child",
			 G_CALLBACK(stack_switch_page), window);
	sync_polling(window);

	actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	xmms_box_pack_start(GTK_BOX(vbox), actions, FALSE, 0);

	left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_append(GTK_BOX(actions), left);
	right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_hexpand(right, TRUE);
	gtk_widget_set_halign(right, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(actions), right);

	gtk_box_append(GTK_BOX(left),
		action_button(_("Cancel"),
			      G_CALLBACK(prefs_window_cancel_clicked), window));
	gtk_box_append(GTK_BOX(right),
		action_button(_("Apply"),
			      G_CALLBACK(prefs_window_apply_clicked), window));
	window->ok = action_button(_("OK"),
				   G_CALLBACK(prefs_window_ok_clicked), window);
	gtk_widget_add_css_class(window->ok, "suggested-action");
	gtk_box_append(GTK_BOX(right), window->ok);

	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed",
			 G_CALLBACK(prefs_window_key_pressed), window);
	gtk_widget_add_controller(window->window, keys);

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
	gtk_stack_set_visible_child_name(GTK_STACK(window->stack), "vis");
	sync_polling(window);
}
