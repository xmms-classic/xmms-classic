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
	PrefsClient *client;
	GtkWidget *window;
	GtkWidget *stack;
	GtkWidget *sidebar;
	GtkWidget *ok;
	GtkWidget *apply;
	PrefPluginPage *input_page;
	PrefPluginPage *effect_page;
	PrefPluginPage *general_page;
	PrefPluginPage *output_page;
	PrefsVisPage *vis_page;
	PrefsOptions *options;
	PrefsEqualizer *equalizer;
	GCancellable *load_cancel;
	GCancellable *apply_cancel;
	gboolean loading;
	gboolean loaded;
	gboolean applying;
	gboolean destroyed;
};

typedef struct
{
	PrefsWindow *window;
	GCancellable *cancel;
	PrefsClientResultFunc done;
	gpointer data;
	gint pending;
	gboolean ok;
	GError *first_error;
	gint64 started;
} LoadContext;

typedef struct
{
	PrefsWindow *window;
	GCancellable *cancel;
	gboolean ok;
	GError *first_error;
	gboolean close_after;
	gint64 started;
} ApplyContext;

static void show_error(const gchar *heading, const GError *error)
{
	gchar *text;

	if (error && error->message)
		text = g_strdup_printf("%s\n%s", heading, error->message);
	else
		text = g_strdup(heading);
	xmms_show_message(_("Preferences"), text, _("OK"), FALSE, NULL, NULL);
	g_free(text);
}

static void apply_failed(const GError *error)
{
	show_error(_("Unable to apply preferences to the player."), error);
}

static void set_content_sensitive(PrefsWindow *window, gboolean sensitive)
{
	if (window->destroyed)
		return;
	gtk_widget_set_sensitive(window->stack, sensitive);
	gtk_widget_set_sensitive(window->apply, sensitive);
	gtk_widget_set_sensitive(window->ok, sensitive);
}

static void apply_context_free(ApplyContext *context)
{
	g_clear_object(&context->cancel);
	g_clear_error(&context->first_error);
	g_free(context);
}

static void apply_equalizer_done(gboolean ok, const GError *error,
				 gpointer data);
static void apply_commit_done(gboolean ok, gpointer data);

static void apply_options_done(gboolean ok, const GError *error,
			       gpointer data)
{
	ApplyContext *context = data;
	PrefsWindow *window = context->window;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		apply_context_free(context);
		return;
	}
	if (!ok)
	{
		context->ok = FALSE;
		if (!context->first_error && error)
			context->first_error = g_error_copy(error);
	}
	prefplugin_page_commit_async(window->output_page,
				     apply_commit_done, context);
}

static void apply_commit_done(gboolean ok, gpointer data)
{
	ApplyContext *context = data;
	PrefsWindow *window = context->window;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		apply_context_free(context);
		return;
	}
	if (!ok)
		context->ok = FALSE;
	prefs_equalizer_write_async(window->equalizer, context->cancel,
				    apply_equalizer_done, context);
}

static void apply_equalizer_done(gboolean ok, const GError *error,
				 gpointer data)
{
	ApplyContext *context = data;
	PrefsWindow *window = context->window;
	ApplyContext *saved;
	gboolean succeeded;
	gboolean close_after;
	GError *first_error;
	gint64 started;
	gchar detail[64];

	if (g_cancellable_is_cancelled(context->cancel))
	{
		apply_context_free(context);
		return;
	}
	if (!ok)
	{
		context->ok = FALSE;
		if (!context->first_error && error)
			context->first_error = g_error_copy(error);
	}
	succeeded = context->ok && context->first_error == NULL;
	close_after = context->close_after;
	first_error = context->first_error;
	started = context->started;
	context->first_error = NULL;
	saved = context;
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail),
			   "ok=%d waited_us=%" G_GINT64_FORMAT,
			   succeeded, g_get_monotonic_time() - started);
		xmms_trace_stage("prefs.apply.end", detail);
	}
	if (!window->destroyed)
	{
		window->applying = FALSE;
		set_content_sensitive(window, TRUE);
	}
	apply_context_free(saved);
	if (window->destroyed)
	{
		g_clear_error(&first_error);
		return;
	}
	if (!succeeded)
		apply_failed(first_error);
	g_clear_error(&first_error);
	if (succeeded && close_after)
		gtk_window_destroy(GTK_WINDOW(window->window));
}

static void prefs_window_start_apply(PrefsWindow *window, gboolean close_after)
{
	ApplyContext *context;

	if (window->destroyed || window->loading || window->applying)
		return;
	window->applying = TRUE;
	set_content_sensitive(window, FALSE);
	g_clear_object(&window->apply_cancel);
	window->apply_cancel = g_cancellable_new();
	context = g_new0 (ApplyContext, 1);
	context->window = window;
	context->cancel = g_object_ref(window->apply_cancel);
	context->ok = TRUE;
	context->close_after = close_after;
	context->started = g_get_monotonic_time();
	xmms_trace_stage("prefs.apply.begin", NULL);
	prefs_options_write_async(window->options, window->apply_cancel,
				  apply_options_done, context);
}

static void prefs_window_ok_clicked(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	xmms_trace_stage("prefs.ok", NULL);
	prefs_window_start_apply(window, TRUE);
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
	prefs_window_start_apply(window, FALSE);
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

static void prefs_window_destroyed(GtkWidget *widget, gpointer data)
{
	PrefsWindow *window = data;

	(void) widget;
	window->destroyed = TRUE;
	if (window->load_cancel)
		g_cancellable_cancel(window->load_cancel);
	if (window->apply_cancel)
		g_cancellable_cancel(window->apply_cancel);
}

PrefsWindow *prefs_window_new(PrefsClient *client)
{
	PrefsWindow *window = g_new0(PrefsWindow, 1);
	GtkWidget *vbox, *content, *actions, *left, *right;
	GtkWidget *audio_vbox;
	GtkEventController *keys;

	window->client = client;
	window->load_cancel = g_cancellable_new();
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
	window->apply = action_button(_("Apply"),
				       G_CALLBACK(prefs_window_apply_clicked),
				       window);
	gtk_box_append(GTK_BOX(right), window->apply);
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
	g_signal_connect(window->window, "destroy",
			 G_CALLBACK(prefs_window_destroyed), window);
	gtk_window_set_default_widget(GTK_WINDOW(window->window), window->ok);
	set_content_sensitive(window, FALSE);

	return window;
}

static void load_context_free(LoadContext *context)
{
	g_clear_object(&context->cancel);
	g_clear_error(&context->first_error);
	g_free(context);
}

static void load_finish(LoadContext *context)
{
	PrefsWindow *window = context->window;
	PrefsClientResultFunc done = context->done;
	gpointer data = context->data;
	gboolean ok = context->ok && context->first_error == NULL;
	GError *error = context->first_error;
	gint64 started = context->started;
	gchar detail[64];

	context->first_error = NULL;
	load_context_free(context);
	window->loading = FALSE;
	window->loaded = ok;
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail),
			   "ok=%d waited_us=%" G_GINT64_FORMAT,
			   ok, g_get_monotonic_time() - started);
		xmms_trace_stage("prefs.initial-read.end", detail);
	}
	if (!window->destroyed)
	{
		if (ok)
		{
			prefplugin_page_refresh(window->input_page);
			prefplugin_page_refresh(window->output_page);
			prefplugin_page_refresh(window->effect_page);
			prefplugin_page_refresh(window->general_page);
			prefs_vis_page_refresh(window->vis_page);
			set_content_sensitive(window, TRUE);
		}
		else
			show_error(_("Unable to read preferences from the player."),
				   error);
	}
	if (done)
		done(ok, ok ? NULL : error, data);
	g_clear_error(&error);
}

static void load_component_done(gboolean ok, const GError *error,
				gpointer data)
{
	LoadContext *context = data;

	if (!ok)
	{
		context->ok = FALSE;
		if (!context->first_error && error)
			context->first_error = g_error_copy(error);
	}
	context->pending--;
	if (context->pending == 0)
		load_finish(context);
}

static void load_plugin_done(gboolean ok, const GError *error, gpointer data)
{
	LoadContext *context = data;
	gint64 now = g_get_monotonic_time();

	if (xmms_trace_enabled())
	{
		gchar detail[64];

		g_snprintf(detail, sizeof (detail),
			   "ok=%d waited_us=%" G_GINT64_FORMAT,
			   ok, now - context->started);
		xmms_trace_stage("prefs.plugin-lists.end", detail);
	}
	load_component_done(ok, error, data);
}

void prefs_window_load_async(PrefsWindow *window,
			     PrefsClientResultFunc callback, gpointer data)
{
	LoadContext *context;

	if (!window || window->loading || window->loaded || window->destroyed)
		return;
	window->loading = TRUE;
	context = g_new0 (LoadContext, 1);
	context->window = window;
	context->cancel = g_object_ref(window->load_cancel);
	context->done = callback;
	context->data = data;
	context->pending = 3;
	context->ok = TRUE;
	context->started = g_get_monotonic_time();
	prefs_plugin_init_async(window->client, window->load_cancel,
				load_plugin_done, context);
	prefs_options_read_async(window->options, window->load_cancel,
				 load_component_done, context);
	prefs_equalizer_read_async(window->equalizer, window->load_cancel,
				   load_component_done, context);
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
