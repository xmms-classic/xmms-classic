#include "prefs_window_private.h"

#include "libxmms/trace.h"
#include "libxmms/util.h"
#include "i18n.h"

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

void prefs_window_show_error(const gchar *heading, const GError *error)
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
	prefs_window_show_error(_("Unable to apply preferences to the player."), error);
}

void prefs_window_set_content_sensitive(PrefsWindow *window, gboolean sensitive)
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
		prefs_window_set_content_sensitive(window, TRUE);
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

void prefs_window_start_apply(PrefsWindow *window, gboolean close_after)
{
	ApplyContext *context;

	if (window->destroyed || window->loading || window->applying)
		return;
	window->applying = TRUE;
	prefs_window_set_content_sensitive(window, FALSE);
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
			prefs_window_set_content_sensitive(window, TRUE);
		}
		else
			prefs_window_show_error(_("Unable to read preferences from the player."),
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
