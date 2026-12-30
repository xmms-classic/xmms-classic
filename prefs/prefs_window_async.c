#include "prefs_window_private.h"

#include "libxmms/trace.h"
#include "libxmms/util.h"
#include "i18n.h"

#include "prefs_async_state.h"

typedef struct
{
	PrefsWindow *window;
	PrefsAsyncState state;
	gint pending;
	gint64 started;
} LoadContext;

typedef struct
{
	PrefsWindow *window;
	PrefsAsyncState state;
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
	if (error && error->code == PREFS_CLIENT_ERROR_UNCERTAIN)
		prefs_window_show_error(
			_("Unable to confirm whether preferences were saved."),
			error);
	else
		prefs_window_show_error(
			_("Unable to apply preferences to the player."), error);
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
	prefs_async_state_clear(&context->state);
	g_free(context);
}

static void apply_commit_done(gboolean ok, gpointer data)
{
	ApplyContext *context = data;
	PrefsWindow *window = context->window;
	ApplyContext *saved;
	gboolean succeeded;
	gboolean close_after;
	GError *apply_error = NULL;
	gint64 started;
	gchar detail[64];

	if (prefs_async_state_cancelled(&context->state))
	{
		apply_context_free(context);
		return;
	}
	prefs_async_state_record_failure(&context->state, ok, NULL);
	succeeded = prefs_async_state_take_result(&context->state,
						  &apply_error);
	close_after = context->close_after;
	started = context->started;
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
		g_clear_error(&apply_error);
		return;
	}
	if (!succeeded)
		apply_failed(apply_error);
	g_clear_error(&apply_error);
	if (succeeded && close_after)
		gtk_window_destroy(GTK_WINDOW(window->window));
}

static void apply_config_done(PrefsClient *client, GPtrArray *results,
			      const GError *error, gpointer data)
{
	ApplyContext *context = data;
	PrefsWindow *window = context->window;
	GError *conflict_error = NULL;
	(void) client;

	if (prefs_async_state_cancelled(&context->state))
	{
		apply_context_free(context);
		return;
	}
	if (error)
	{
		if (results)
		{
			prefs_options_apply_conflicts(window->options, results);
			prefs_equalizer_apply_conflicts(window->equalizer,
							results);
		}
		prefs_async_state_record(&context->state, error);
		apply_commit_done(FALSE, context);
		return;
	}
	{
		gboolean conflicts =
			prefs_options_apply_conflicts(window->options,
						      results);

		conflicts |= prefs_equalizer_apply_conflicts(
			window->equalizer, results);
		if (conflicts)
		{
			g_set_error_literal(&conflict_error,
				PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_REJECTED,
				"Some settings were changed in the player.");
			prefs_async_state_record(&context->state,
						 conflict_error);
			g_clear_error(&conflict_error);
		}
		prefs_equalizer_commit_widgets(window->equalizer);
	}
	prefplugin_page_commit_async(window->output_page,
				     apply_commit_done, context);
}

void prefs_window_start_apply(PrefsWindow *window, gboolean close_after)
{
	ApplyContext *context;
	GPtrArray *changes = g_ptr_array_new_with_free_func(
		prefs_client_config_change_free);

	if (window->destroyed || window->loading || window->applying)
	{
		g_ptr_array_unref(changes);
		return;
	}
	window->applying = TRUE;
	prefs_window_set_content_sensitive(window, FALSE);
	g_clear_object(&window->apply_cancel);
	window->apply_cancel = g_cancellable_new();
	context = g_new0 (ApplyContext, 1);
	context->window = window;
	prefs_async_state_init(&context->state, window->apply_cancel,
			       NULL, NULL);
	context->close_after = close_after;
	context->started = g_get_monotonic_time();
	xmms_trace_stage("prefs.apply.begin", NULL);
	prefs_options_collect_changes(window->options, changes);
	prefs_equalizer_collect_changes(window->equalizer, changes);
	prefs_client_config_apply_async(window->client, changes,
					window->apply_cancel,
					apply_config_done, context);
	g_ptr_array_unref(changes);
}

static void refresh_plugin_pages(PrefsWindow *window)
{
	prefplugin_page_refresh(window->input_page);
	prefplugin_page_refresh(window->output_page);
	prefplugin_page_refresh(window->effect_page);
	prefplugin_page_refresh(window->general_page);
	prefs_vis_page_refresh(window->vis_page);
}

static void set_plugin_polling(PrefsWindow *window, gboolean enabled)
{
	prefplugin_page_set_poll_enabled(window->input_page, enabled);
	prefplugin_page_set_poll_enabled(window->output_page, enabled);
	prefplugin_page_set_poll_enabled(window->effect_page, enabled);
	prefplugin_page_set_poll_enabled(window->general_page, enabled);
	prefs_vis_page_set_poll_enabled(window->vis_page, enabled);
}

static void plugin_watch_state(const XmmsCtrlPluginStateSnapshot *state,
			       gboolean resync, gpointer data)
{
	PrefsWindow *window = data;
	gboolean changed;

	if (!window || window->destroyed)
		return;
	changed = prefs_plugin_apply_state(state);
	if (window->loaded && (changed || resync))
		refresh_plugin_pages(window);
}

static void plugin_watch_mode(gboolean subscribed, gpointer data)
{
	PrefsWindow *window = data;

	if (!window || window->destroyed)
		return;
	window->plugin_watch_subscribed = subscribed;
	set_plugin_polling(window, !subscribed);
}

static void start_plugin_watch(PrefsWindow *window)
{
	if (window->plugin_watch || !window->client || window->destroyed)
		return;
	window->plugin_watch = prefs_plugin_watch_new(
		prefs_client_get_session(window->client),
		plugin_watch_state, plugin_watch_mode, window);
}

static void load_context_free(LoadContext *context)
{
	prefs_async_state_clear(&context->state);
	g_free(context);
}

static void load_finish(LoadContext *context)
{
	PrefsWindow *window = context->window;
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;
	GError *error = NULL;
	gboolean ok;
	gint64 started = context->started;
	gchar detail[64];

	ok = prefs_async_state_take_result(&context->state, &error);
	load_context_free(context);
	window->loading = FALSE;
	window->loaded = ok;
	prefs_options_set_opening(window->options, FALSE);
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
			start_plugin_watch(window);
		}
		else
			prefs_window_show_error(
				_("Unable to read preferences from the player."),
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

	prefs_async_state_record_failure(&context->state, ok, error);
	context->pending--;
	if (context->pending == 0)
		load_finish(context);
}

static void load_snapshot_done(PrefsClient *client, GHashTable *values,
			       const GError *error, gpointer data)
{
	LoadContext *context = data;
	PrefsWindow *window = context->window;
	GError *apply_error = NULL;
	gboolean ok = TRUE;
	(void) client;

	if (prefs_async_state_cancelled(&context->state) ||
	    window->destroyed)
	{
		prefs_async_state_record(&context->state,
					 prefs_async_cancelled_error());
	}
	else if (error)
		prefs_async_state_record(&context->state, error);
	else
	{
		ok = prefs_options_apply_snapshot(window->options, values,
						  &apply_error);
		prefs_async_state_record_failure(&context->state, ok,
						 apply_error);
		prefs_equalizer_apply_snapshot(window->equalizer, values);
		g_clear_error(&apply_error);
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
	prefs_options_set_opening(window->options, TRUE);
	context = g_new0 (LoadContext, 1);
	context->window = window;
	prefs_async_state_init(&context->state, window->load_cancel,
			       callback, data);
	context->pending = 2;
	context->started = g_get_monotonic_time();
	prefs_plugin_init_async(window->client, window->load_cancel,
				load_plugin_done, context);
	{
		GPtrArray *keys = g_ptr_array_new();

		prefs_options_collect_keys(window->options, keys);
		prefs_equalizer_collect_keys(keys);
		prefs_client_config_snapshot_async(
			window->client, "xmms",
			(const gchar *const *) keys->pdata, keys->len,
			window->load_cancel, load_snapshot_done, context);
		g_ptr_array_free(keys, TRUE);
	}
}
