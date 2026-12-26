#include "prefs_options_private.h"

#include <stdlib.h>

#include "libxmms/util.h"
#include "prefs_config.h"

typedef struct
{
	PrefsOptions *options;
	GCancellable *cancel;
	PrefsClientResultFunc done;
	gpointer data;
	gint step;
	gint option_count;
	gboolean ok;
	GError *first_error;
} OptionsContext;

static void options_context_clear(OptionsContext *context)
{
	g_clear_object(&context->cancel);
	g_clear_error(&context->first_error);
	g_free(context);
}

static GtkWidget *text_entry_for_step(PrefsOptions *options, gint step)
{
	switch (step)
	{
	case 0:
		return options->playlist_font_entry;
	case 1:
		return options->mainwin_font_entry;
	case 2:
		return options->title_entry;
	}
	return NULL;
}

static void options_read_next(OptionsContext *context);

static void options_read_finish(OptionsContext *context, const GError *error)
{
	PrefsClientResultFunc done = context->done;
	gpointer data = context->data;
	PrefsOptions *options = context->options;

	options->is_opening = FALSE;
	options_context_clear(context);
	done(error == NULL, error, data);
}

static void options_text_ready(PrefsClient *client, const gchar *value,
			       const GError *error, gpointer data)
{
	OptionsContext *context = data;
	GtkWidget *entry;
	(void) client;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		options_read_finish(context, &canceled);
		return;
	}
	if (error)
	{
		options_read_finish(context, error);
		return;
	}
	entry = text_entry_for_step(context->options, context->step);
	gtk_editable_set_text(GTK_EDITABLE(entry), value ? value : "");
	context->step++;
	options_read_next(context);
}

static void options_int_ready(PrefsClient *client, gint value,
			      const GError *error, gpointer data)
{
	OptionsContext *context = data;
	PrefsOptions *options = context->options;
	gint clamped;

	(void) client;
	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		options_read_finish(context, &canceled);
		return;
	}
	if (error)
	{
		options_read_finish(context, error);
		return;
	}
	if (context->step == 3)
	{
		gchar *text;

		clamped = CLAMP(value, XMMS_SNAP_MIN, XMMS_SNAP_MAX);
		text = g_strdup_printf("%d", clamped);
		gtk_editable_set_text(GTK_EDITABLE(options->snap_entry), text);
		g_free(text);
		prefs_client_config_baseline_set_int(options->client, "xmms",
						     "snap_distance", clamped);
	}
	else if (context->step == context->option_count + 4)
	{
		gchar *text;

		clamped = CLAMP(value, XMMS_PAUSE_MIN, XMMS_PAUSE_MAX);
		text = g_strdup_printf("%d", clamped);
		gtk_editable_set_text(GTK_EDITABLE(options->pause_entry), text);
		g_free(text);
		prefs_client_config_baseline_set_int(options->client, "xmms",
						     "pause_between_songs_time",
						     clamped);
	}
	else
	{
		clamped = CLAMP(value, XMMS_MOUSE_MIN, XMMS_MOUSE_MAX);
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(options->mouse_spin),
					  clamped);
		prefs_client_config_baseline_set_int(options->client, "xmms",
						     "mouse_wheel_change",
						     clamped);
	}
	context->step++;
	options_read_next(context);
}

static void options_bool_ready(PrefsClient *client, gboolean value,
			       const GError *error, gpointer data)
{
	OptionsContext *context = data;
	struct option_info *info;
	gint index;
	(void) client;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		options_read_finish(context, &canceled);
		return;
	}
	if (error)
	{
		options_read_finish(context, error);
		return;
	}
	index = context->step - 4;
	info = g_list_nth_data(context->options->option_list, index);
	if (info)
		gtk_check_button_set_active(GTK_CHECK_BUTTON(info->button),
					    value);
	context->step++;
	options_read_next(context);
}

static void options_read_next(OptionsContext *context)
{
	PrefsOptions *options = context->options;
	gint step = context->step;

	if (step < 3)
	{
		static const gchar *keys[] = {
			"playlist_font", "mainwin_font",
			"generic_title_format"
		};

		prefs_client_config_get_string_async(options->client, "xmms",
			keys[step], context->cancel, options_text_ready,
			context);
	}
	else if (step == 3)
	{
		prefs_client_config_get_int_value_async(options->client,
			"xmms", "snap_distance", context->cancel,
			options_int_ready, context);
	}
	else if (step < context->option_count + 4)
	{
		struct option_info *info = g_list_nth_data(
			options->option_list, step - 4);

		prefs_client_config_get_bool_value_async(options->client,
			"xmms", info->key, context->cancel,
			options_bool_ready, context);
	}
	else if (step == context->option_count + 4)
	{
		prefs_client_config_get_int_value_async(options->client,
			"xmms", "pause_between_songs_time",
			context->cancel, options_int_ready, context);
	}
	else if (step == context->option_count + 5)
	{
		prefs_client_config_get_int_value_async(options->client,
			"xmms", "mouse_wheel_change", context->cancel,
			options_int_ready, context);
	}
	else
		options_read_finish(context, NULL);
}

void prefs_options_read_async(PrefsOptions *options, GCancellable *cancellable,
			      PrefsClientResultFunc callback, gpointer data)
{
	OptionsContext *context = g_new0 (OptionsContext, 1);

	context->options = options;
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->done = callback;
	context->data = data;
	context->option_count = g_list_length(options->option_list);
	options->is_opening = TRUE;
	options_read_next(context);
}

static void options_write_next(OptionsContext *context);

static void options_write_finish(OptionsContext *context)
{
	PrefsClientResultFunc done = context->done;
	gpointer data = context->data;
	gboolean ok = context->ok && context->first_error == NULL;
	GError *error = context->first_error;

	context->first_error = NULL;
	options_context_clear(context);
	done(ok, error, data);
	g_clear_error(&error);
}

static void options_write_ready(PrefsClient *client, const GError *error,
				gpointer data)
{
	OptionsContext *context = data;
	(void) client;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		if (!context->first_error)
			context->first_error = g_error_copy(&canceled);
		context->ok = FALSE;
		options_write_finish(context);
		return;
	}
	if (error)
	{
		context->ok = FALSE;
		if (!context->first_error)
			context->first_error = g_error_copy(error);
	}
	context->step++;
	options_write_next(context);
}

static void options_write_next(OptionsContext *context)
{
	PrefsOptions *options = context->options;
	gint step = context->step;
	gint n = context->option_count;

	if (step < n)
	{
		struct option_info *info = g_list_nth_data(
			options->option_list, step);

		prefs_client_config_set_bool_async(options->client, "xmms",
			info->key,
			gtk_check_button_get_active(
				GTK_CHECK_BUTTON(info->button)),
			context->cancel, options_write_ready, context);
	}
	else if (step == n)
	{
		gint value = CLAMP(atoi(gtk_editable_get_text(
			GTK_EDITABLE(options->snap_entry))),
			XMMS_SNAP_MIN, XMMS_SNAP_MAX);

		prefs_client_config_set_int_async(options->client, "xmms",
			"snap_distance", value, context->cancel,
			options_write_ready, context);
	}
	else if (step == n + 1)
	{
		prefs_client_config_set_string_async(options->client, "xmms",
			"playlist_font",
			gtk_editable_get_text(GTK_EDITABLE(
				options->playlist_font_entry)),
			context->cancel, options_write_ready, context);
	}
	else if (step == n + 2)
	{
		prefs_client_config_set_string_async(options->client, "xmms",
			"mainwin_font",
			gtk_editable_get_text(GTK_EDITABLE(
				options->mainwin_font_entry)),
			context->cancel, options_write_ready, context);
	}
	else if (step == n + 3)
	{
		prefs_client_config_set_string_async(options->client, "xmms",
			"generic_title_format",
			gtk_editable_get_text(GTK_EDITABLE(
				options->title_entry)),
			context->cancel, options_write_ready, context);
	}
	else if (step == n + 4)
	{
		gint value = CLAMP(atoi(gtk_editable_get_text(
			GTK_EDITABLE(options->pause_entry))),
			XMMS_PAUSE_MIN, XMMS_PAUSE_MAX);

		prefs_client_config_set_int_async(options->client, "xmms",
			"pause_between_songs_time", value,
			context->cancel, options_write_ready, context);
	}
	else if (step == n + 5)
	{
		prefs_client_config_set_int_async(options->client, "xmms",
			"mouse_wheel_change",
			gtk_spin_button_get_value_as_int(
				GTK_SPIN_BUTTON(options->mouse_spin)),
			context->cancel, options_write_ready, context);
	}
	else
		options_write_finish(context);
}

void prefs_options_write_async(PrefsOptions *options, GCancellable *cancellable,
			       PrefsClientResultFunc callback, gpointer data)
{
	OptionsContext *context = g_new0 (OptionsContext, 1);

	context->options = options;
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->done = callback;
	context->data = data;
	context->option_count = g_list_length(options->option_list);
	context->ok = TRUE;
	options_write_next(context);
}
