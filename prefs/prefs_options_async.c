#include "prefs_options_private.h"

#include <stddef.h>
#include <stdlib.h>

#include "libxmms/util.h"
#include "prefs_config.h"
#include "prefs_async_state.h"

typedef enum
{
	FIELD_STRING,
	FIELD_INT_ENTRY,
	FIELD_INT_SPIN,
	FIELD_BOOL_LIST
} OptionFieldKind;

typedef struct
{
	const gchar *key;
	OptionFieldKind kind;
	gsize widget_offset;
	gint minimum;
	gint maximum;
} OptionField;

typedef struct
{
	const OptionField *field;
	struct option_info *info;
} OptionBinding;

typedef struct
{
	PrefsOptions *options;
	PrefsAsyncState state;
	GArray *bindings;
	guint step;
} OptionsContext;

static const OptionField option_fields[] = {
	{ "playlist_font", FIELD_STRING,
	  offsetof(PrefsOptions, playlist_font_entry), 0, 0 },
	{ "mainwin_font", FIELD_STRING,
	  offsetof(PrefsOptions, mainwin_font_entry), 0, 0 },
	{ "generic_title_format", FIELD_STRING,
	  offsetof(PrefsOptions, title_entry), 0, 0 },
	{ "snap_distance", FIELD_INT_ENTRY,
	  offsetof(PrefsOptions, snap_entry),
	  XMMS_SNAP_MIN, XMMS_SNAP_MAX },
	{ NULL, FIELD_BOOL_LIST, 0, 0, 0 },
	{ "pause_between_songs_time", FIELD_INT_ENTRY,
	  offsetof(PrefsOptions, pause_entry),
	  XMMS_PAUSE_MIN, XMMS_PAUSE_MAX },
	{ "mouse_wheel_change", FIELD_INT_SPIN,
	  offsetof(PrefsOptions, mouse_spin),
	  XMMS_MOUSE_MIN, XMMS_MOUSE_MAX },
};

static GtkWidget *option_widget(PrefsOptions *options,
				const OptionBinding *binding)
{
	if (binding->field->kind == FIELD_BOOL_LIST)
		return binding->info->button;
	return *(GtkWidget **) ((guint8 *) options +
				binding->field->widget_offset);
}

static GArray *options_bindings_new(PrefsOptions *options)
{
	GArray *bindings = g_array_new(FALSE, FALSE, sizeof (OptionBinding));
	guint i;

	for (i = 0; i < G_N_ELEMENTS(option_fields); i++)
	{
		const OptionField *field = &option_fields[i];
		OptionBinding binding;

		if (field->kind == FIELD_BOOL_LIST)
		{
			GList *node;

			for (node = options->option_list; node;
			     node = node->next)
			{
				binding.field = field;
				binding.info = node->data;
				g_array_append_val(bindings, binding);
			}
		}
		else
		{
			binding.field = field;
			binding.info = NULL;
			g_array_append_val(bindings, binding);
		}
	}
	return bindings;
}

static const OptionBinding *options_current_binding(OptionsContext *context)
{
	if (context->step >= context->bindings->len)
		return NULL;
	return &g_array_index(context->bindings, OptionBinding, context->step);
}

static void options_context_free(OptionsContext *context)
{
	prefs_async_state_clear(&context->state);
	g_array_free(context->bindings, TRUE);
	g_free(context);
}

static void options_read_next(OptionsContext *context);

static void options_read_finish(OptionsContext *context, const GError *error)
{
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;

	context->options->is_opening = FALSE;
	options_context_free(context);
	done(error == NULL, error, data);
}

static void options_text_ready(PrefsClient *client, const gchar *value,
			       const GError *error, gpointer data)
{
	OptionsContext *context = data;
	const GError *failure;
	const OptionBinding *binding;
	(void) client;

	failure = prefs_async_state_failure(&context->state, error);
	if (failure)
	{
		options_read_finish(context, failure);
		return;
	}
	binding = options_current_binding(context);
	gtk_editable_set_text(GTK_EDITABLE(option_widget(context->options,
							 binding)),
			      value ? value : "");
	context->step++;
	options_read_next(context);
}

static void options_int_ready(PrefsClient *client, gint value,
			      const GError *error, gpointer data)
{
	OptionsContext *context = data;
	const GError *failure;
	const OptionBinding *binding;
	const OptionField *field;
	GtkWidget *widget;
	gint clamped;
	(void) client;

	failure = prefs_async_state_failure(&context->state, error);
	if (failure)
	{
		options_read_finish(context, failure);
		return;
	}
	binding = options_current_binding(context);
	field = binding->field;
	widget = option_widget(context->options, binding);
	clamped = CLAMP(value, field->minimum, field->maximum);
	if (field->kind == FIELD_INT_SPIN)
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(widget), clamped);
	else
	{
		gchar *text = g_strdup_printf("%d", clamped);

		gtk_editable_set_text(GTK_EDITABLE(widget), text);
		g_free(text);
	}
	prefs_client_config_baseline_set_int(context->options->client, "xmms",
					     field->key, clamped);
	context->step++;
	options_read_next(context);
}

static void options_bool_ready(PrefsClient *client, gboolean value,
			       const GError *error, gpointer data)
{
	OptionsContext *context = data;
	const GError *failure;
	const OptionBinding *binding;
	(void) client;

	failure = prefs_async_state_failure(&context->state, error);
	if (failure)
	{
		options_read_finish(context, failure);
		return;
	}
	binding = options_current_binding(context);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(binding->info->button),
				    value);
	context->step++;
	options_read_next(context);
}

static void options_read_next(OptionsContext *context)
{
	const OptionBinding *binding = options_current_binding(context);
	const OptionField *field;

	if (!binding)
	{
		options_read_finish(context, NULL);
		return;
	}
	field = binding->field;
	if (field->kind == FIELD_BOOL_LIST)
		prefs_client_config_get_bool_value_async(context->options->client,
			"xmms", binding->info->key, context->state.cancel,
			options_bool_ready, context);
	else if (field->kind == FIELD_STRING)
		prefs_client_config_get_string_async(context->options->client,
			"xmms", field->key, context->state.cancel,
			options_text_ready, context);
	else
		prefs_client_config_get_int_value_async(context->options->client,
			"xmms", field->key, context->state.cancel,
			options_int_ready, context);
}

void prefs_options_read_async(PrefsOptions *options, GCancellable *cancellable,
			      PrefsClientResultFunc callback, gpointer data)
{
	OptionsContext *context = g_new0 (OptionsContext, 1);

	context->options = options;
	prefs_async_state_init(&context->state, cancellable, callback, data);
	context->bindings = options_bindings_new(options);
	options->is_opening = TRUE;
	options_read_next(context);
}

static void options_write_next(OptionsContext *context);

static void options_write_finish(OptionsContext *context)
{
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;
	GError *error = NULL;
	gboolean ok;

	ok = prefs_async_state_take_result(&context->state, &error);
	options_context_free(context);
	done(ok, error, data);
	g_clear_error(&error);
}

static void options_write_ready(PrefsClient *client, const GError *error,
				gpointer data)
{
	OptionsContext *context = data;
	(void) client;

	if (prefs_async_state_cancelled(&context->state))
	{
		prefs_async_state_record(&context->state,
					 prefs_async_cancelled_error());
		options_write_finish(context);
		return;
	}
	prefs_async_state_record(&context->state, error);
	context->step++;
	options_write_next(context);
}

static void options_write_next(OptionsContext *context)
{
	const OptionBinding *binding = options_current_binding(context);
	const OptionField *field;
	PrefsClient *client = context->options->client;
	GtkWidget *widget;

	if (!binding)
	{
		options_write_finish(context);
		return;
	}
	field = binding->field;
	widget = option_widget(context->options, binding);
	if (field->kind == FIELD_BOOL_LIST)
		prefs_client_config_set_bool_async(client, "xmms",
			binding->info->key,
			gtk_check_button_get_active(
				GTK_CHECK_BUTTON(widget)),
			context->state.cancel, options_write_ready, context);
	else if (field->kind == FIELD_STRING)
		prefs_client_config_set_string_async(client, "xmms",
			field->key,
			gtk_editable_get_text(GTK_EDITABLE(widget)),
			context->state.cancel, options_write_ready, context);
	else
	{
		gint value;

		if (field->kind == FIELD_INT_SPIN)
			value = gtk_spin_button_get_value_as_int(
				GTK_SPIN_BUTTON(widget));
		else
			value = atoi(gtk_editable_get_text(
				GTK_EDITABLE(widget)));
		value = CLAMP(value, field->minimum, field->maximum);
		prefs_client_config_set_int_async(client, "xmms",
			field->key, value, context->state.cancel,
			options_write_ready, context);
	}
}

void prefs_options_write_async(PrefsOptions *options, GCancellable *cancellable,
			       PrefsClientResultFunc callback, gpointer data)
{
	OptionsContext *context = g_new0 (OptionsContext, 1);

	context->options = options;
	prefs_async_state_init(&context->state, cancellable, callback, data);
	context->bindings = options_bindings_new(options);
	options_write_next(context);
}
