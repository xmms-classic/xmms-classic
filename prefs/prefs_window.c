#include "prefs_window.h"

#include <gdk/gdkkeysyms.h>

#include "prefs_about.h"
#include "prefs_equalizer.h"
#include "prefs_options.h"
#include "prefs_plugin.h"
#include "prefs_vis.h"
#include "prefplugin.h"
#include "libxmms/trace.h"
#include "libxmms/util.h"
#include "i18n.h"

struct PrefsWindow
{
	GtkWidget *window;
	GtkWidget *stack;
	GtkWidget *sidebar;
	GtkWidget *ok;
	PrefPluginPage *input_page;
	PrefPluginPage *effect_page;
	PrefPluginPage *general_page;
	PrefPluginPage *output_page;
	PrefsVisPage *vis_page;
	PrefsOptions *options;
	PrefsEqualizer *equalizer;
};

static gboolean prefs_window_apply(PrefsWindow *window)
{
	gboolean options_ok;
	gboolean output_ok;
	gboolean equalizer_ok;
	gint64 started = g_get_monotonic_time();
	gchar detail[64];

	xmms_trace_stage("prefs.apply.begin", NULL);
	options_ok = prefs_options_write(window->options);
	output_ok = prefplugin_page_commit(window->output_page);
	equalizer_ok = prefs_equalizer_write(window->equalizer);
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail),
			   "ok=%d waited_us=%" G_GINT64_FORMAT,
			   options_ok && output_ok && equalizer_ok,
			   g_get_monotonic_time() - started);
		xmms_trace_stage("prefs.apply.end", detail);
	}
	return options_ok && output_ok && equalizer_ok;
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
	xmms_trace_stage("prefs.ok", NULL);
	if (!prefs_window_apply(window))
	{
		apply_failed();
		return;
	}
	gtk_window_destroy(GTK_WINDOW(window->window));
}

static void sync_page_polling(PrefsWindow *window, PrefPluginPage *page)
{
	GtkWidget *visible = gtk_stack_get_visible_child(GTK_STACK(window->stack));
	GtkWidget *widget = prefplugin_page_widget(page);

	prefplugin_page_set_visible(page,
				    visible == widget ||
				    visible == gtk_widget_get_parent(widget));
}

static void sync_polling(PrefsWindow *window)
{
	gboolean visible = gtk_stack_get_visible_child(
		GTK_STACK(window->stack)) ==
		prefs_vis_page_widget(window->vis_page);

	sync_page_polling(window, window->input_page);
	sync_page_polling(window, window->output_page);
	sync_page_polling(window, window->effect_page);
	sync_page_polling(window, window->general_page);
	prefs_vis_page_set_visible(window->vis_page, visible);
}

static GtkWidget *sidebar_header(PrefsWindow *window, const gchar *title)
{
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *label = gtk_label_new(title);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_widget_add_css_class(label, "heading");
	gtk_widget_add_css_class(label, "dim-label");
	gtk_widget_set_margin_start(label, 6);
	gtk_widget_set_margin_top(label, 8);
	gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
	gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_append(GTK_LIST_BOX(window->sidebar), row);
	return row;
}

static void sidebar_page(PrefsWindow *window, GtkWidget *page,
			 const gchar *title)
{
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *label = gtk_label_new(title);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_widget_set_margin_start(label, 6);
	gtk_widget_set_margin_top(label, 4);
	gtk_widget_set_margin_bottom(label, 4);
	g_object_set_data(G_OBJECT(row), "page", page);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_append(GTK_LIST_BOX(window->sidebar), row);
}

static void sidebar_row_selected(GtkListBox *box, GtkListBoxRow *row,
				 gpointer data)
{
	PrefsWindow *window = data;
	GtkWidget *page;

	(void) box;
	if (!row)
		return;
	page = g_object_get_data(G_OBJECT(row), "page");
	if (!page)
		return;
	gtk_stack_set_visible_child(GTK_STACK(window->stack), page);
}

static void sync_sidebar_selection(PrefsWindow *window)
{
	GtkWidget *visible = gtk_stack_get_visible_child(
		GTK_STACK(window->stack));
	guint i;

	for (i = 0; ; i++)
	{
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(
			GTK_LIST_BOX(window->sidebar), i);

		if (!row)
			return;
		if (g_object_get_data(G_OBJECT(row), "page") ==
		    (gpointer) visible)
		{
			gtk_list_box_select_row(GTK_LIST_BOX(window->sidebar),
						row);
			return;
		}
	}
}

static void stack_switch_page(GObject *stack, GParamSpec *pspec,
			      gpointer data)
{
	PrefsWindow *window = data;

	(void) stack;
	(void) pspec;
	sync_sidebar_selection(window);
	sync_polling(window);
}

static void prefs_window_cancel_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	xmms_trace_stage("prefs.cancel", "source=button");
	gtk_window_destroy(GTK_WINDOW(window->window));
}

static void prefs_window_apply_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	xmms_trace_stage("prefs.apply-button", NULL);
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
	xmms_trace_stage("prefs.cancel", "source=escape");
	gtk_window_destroy(GTK_WINDOW(window->window));
	return TRUE;
}

static gboolean prefs_window_close_requested(GtkWindow *window,
					     gpointer data)
{
	(void) window;
	(void) data;
	xmms_trace_stage("prefs.cancel", "source=close-request");
	return FALSE;
}

static void add_page(PrefsWindow *window, GtkWidget *child,
		     const gchar *name, const gchar *title,
		     const gchar *category)
{
	gtk_stack_add_titled(GTK_STACK(window->stack), child, name, title);
	if (category)
		sidebar_header(window, category);
	sidebar_page(window, child, title);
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
	GtkWidget *vbox, *content, *actions, *left, *right;
	GtkWidget *audio_vbox;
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

	window->sidebar = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(window->sidebar),
					GTK_SELECTION_SINGLE);
	gtk_widget_add_css_class(window->sidebar, "navigation-sidebar");
	gtk_widget_set_size_request(window->sidebar, 180, -1);
	gtk_widget_set_valign(window->sidebar, GTK_ALIGN_FILL);
	gtk_box_append(GTK_BOX(content), window->sidebar);
	gtk_box_append(GTK_BOX(content), window->stack);

	audio_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_vexpand(audio_vbox, TRUE);
	window->input_page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_INPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox), prefplugin_page_widget(window->input_page),
			    TRUE, 0);
	window->output_page =
		prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_OUTPUT));
	xmms_box_pack_start(GTK_BOX(audio_vbox),
			    prefplugin_page_widget(window->output_page),
			    FALSE, 0);
	add_page(window, audio_vbox, "audio", _("Audio I/O"), _("Plugins"));

	window->effect_page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_EFFECT));
	add_page(window, prefplugin_page_widget(window->effect_page),
		 "effects", _("Effects Plugins"), NULL);

	window->general_page = prefplugin_page_new(prefs_plugin_ops(PREF_PLUGIN_GENERAL));
	add_page(window, prefplugin_page_widget(window->general_page), "general",
		 _("General Plugins"), NULL);

	window->vis_page = prefs_vis_page_new(
		prefs_plugin_ops(PREF_PLUGIN_VIS),
		prefs_plugin_ops(PREF_PLUGIN_VIS_CLIENT));
	add_page(window, prefs_vis_page_widget(window->vis_page), "vis",
		 _("Visualization Plugins"), NULL);

	window->options = prefs_options_new(client);
	add_page(window, prefs_options_options_page(window->options),
		 "options", _("Options"), _("Interface"));
	add_page(window, prefs_options_fonts_page(window->options),
		 "fonts", _("Fonts"), NULL);
	add_page(window, prefs_options_title_page(window->options),
		 "title", _("Title"), NULL);

	window->equalizer = prefs_equalizer_new(client);
	add_page(window, prefs_equalizer_page(window->equalizer),
		 "equalizer", _("Equalizer"), NULL);

	add_page(window, prefs_about_page_new(), "about", _("About"), NULL);

	g_signal_connect(window->sidebar, "row-selected",
			 G_CALLBACK(sidebar_row_selected), window);
	g_signal_connect(window->stack, "notify::visible-child",
			 G_CALLBACK(stack_switch_page), window);
	sync_sidebar_selection(window);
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
	g_signal_connect(window->window, "close-request",
			 G_CALLBACK(prefs_window_close_requested), NULL);

	gtk_window_set_default_widget(GTK_WINDOW(window->window), window->ok);
	if (!prefs_options_read(window->options))
	{
		gtk_window_destroy(GTK_WINDOW(window->window));
		g_free(window);
		return NULL;
	}
	prefs_equalizer_read(window->equalizer);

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

void prefs_window_show_about_page(PrefsWindow *window)
{
	gtk_stack_set_visible_child_name(GTK_STACK(window->stack), "about");
	sync_polling(window);
}
