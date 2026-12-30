#include "prefs_options_private.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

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
} OptionsReadContext;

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

static void options_add_key(GPtrArray *keys, const gchar *key)
{
	guint i;

	if (!key || !key[0])
		return;
	for (i = 0; i < keys->len; i++)
	{
		if (g_strcmp0(g_ptr_array_index(keys, i), key) == 0)
			return;
	}
	g_ptr_array_add(keys, (gpointer) key);
}

void prefs_options_collect_keys(PrefsOptions *options, GPtrArray *keys)
{
	GList *node;
	guint i;

	if (!options || !keys)
		return;
	for (i = 0; i < G_N_ELEMENTS(option_fields); i++)
	{
		if (option_fields[i].kind != FIELD_BOOL_LIST)
			options_add_key(keys, option_fields[i].key);
	}
	for (node = options->option_list; node; node = node->next)
	{
		struct option_info *info = node->data;

		options_add_key(keys, info->key);
	}
}

void prefs_options_set_opening(PrefsOptions *options, gboolean opening)
{
	if (options)
		options->is_opening = opening;
}

static gboolean parse_bool_value(const gchar *value, gboolean *out)
{
	if (!value)
		return FALSE;
	*out = g_ascii_strcasecmp(value, "TRUE") == 0 ||
	       g_ascii_strcasecmp(value, "YES") == 0 ||
	       g_strcmp0(value, "1") == 0;
	return TRUE;
}

gboolean prefs_options_apply_snapshot(PrefsOptions *options,
				      GHashTable *values, GError **error)
{
	GArray *bindings;
	guint i;
	gboolean ok = TRUE;
	gboolean was_opening;

	if (!options)
		return FALSE;
	was_opening = options->is_opening;
	options->is_opening = TRUE;
	bindings = options_bindings_new(options);
	for (i = 0; i < bindings->len; i++)
	{
		const OptionBinding *binding = &g_array_index(
			bindings, OptionBinding, i);
		const OptionField *field = binding->field;
		const gchar *key = field->kind == FIELD_BOOL_LIST ?
			binding->info->key : field->key;
		const gchar *value = values ?
			g_hash_table_lookup(values, key) : NULL;
		GtkWidget *widget;

		if (!value)
		{
			g_set_error_literal(error, PREFS_CLIENT_ERROR,
					    PREFS_CLIENT_ERROR_NOT_FOUND,
					    "The setting is not present.");
			ok = FALSE;
			break;
		}
		widget = option_widget(options, binding);
		if (field->kind == FIELD_BOOL_LIST)
		{
			gboolean active = FALSE;

			parse_bool_value(value, &active);
			gtk_check_button_set_active(GTK_CHECK_BUTTON(widget),
						    active);
			prefs_client_config_baseline_set_bool(
				options->client, "xmms", key, active);
		}
		else if (field->kind == FIELD_STRING)
		{
			gtk_editable_set_text(GTK_EDITABLE(widget), value);
			prefs_client_config_baseline_set(options->client, "xmms",
							 key, value);
		}
		else
		{
			gint clamped = CLAMP(atoi(value), field->minimum,
					     field->maximum);

			if (field->kind == FIELD_INT_SPIN)
				gtk_spin_button_set_value(
					GTK_SPIN_BUTTON(widget), clamped);
			else
			{
				gchar *text = g_strdup_printf("%d", clamped);

				gtk_editable_set_text(GTK_EDITABLE(widget), text);
				g_free(text);
			}
			prefs_client_config_baseline_set_int(
				options->client, "xmms", key, clamped);
		}
	}
	options->is_opening = was_opening;
	g_array_free(bindings, TRUE);
	return ok;
}

static void options_read_finish(OptionsReadContext *context,
				const GError *error)
{
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;

	context->options->is_opening = FALSE;
	prefs_async_state_clear(&context->state);
	g_free(context);
	done(error == NULL, error, data);
}

static void options_snapshot_ready(PrefsClient *client, GHashTable *values,
				   const GError *error, gpointer data)
{
	OptionsReadContext *context = data;
	const GError *failure;
	GError *apply_error = NULL;
	(void) client;

	failure = prefs_async_state_failure(&context->state, error);
	if (!failure &&
	    !prefs_options_apply_snapshot(context->options, values,
					  &apply_error))
		failure = prefs_async_state_failure(&context->state,
						    apply_error);
	options_read_finish(context, failure);
	g_clear_error(&apply_error);
}

void prefs_options_read_async(PrefsOptions *options, GCancellable *cancellable,
			      PrefsClientResultFunc callback, gpointer data)
{
	OptionsReadContext *context;
	GPtrArray *keys;

	if (!options || !callback)
		return;
	context = g_new0(OptionsReadContext, 1);
	context->options = options;
	prefs_async_state_init(&context->state, cancellable, callback, data);
	keys = g_ptr_array_new();
	prefs_options_collect_keys(options, keys);
	options->is_opening = TRUE;
	prefs_client_config_snapshot_async(options->client, "xmms",
					   (const gchar *const *) keys->pdata,
					   keys->len, cancellable,
					   options_snapshot_ready, context);
	g_ptr_array_free(keys, TRUE);
}

static gchar *options_binding_value(PrefsOptions *options,
				    const OptionBinding *binding)
{
	const OptionField *field = binding->field;
	GtkWidget *widget = option_widget(options, binding);

	if (field->kind == FIELD_BOOL_LIST)
		return g_strdup(gtk_check_button_get_active(
			GTK_CHECK_BUTTON(widget)) ? "TRUE" : "FALSE");
	if (field->kind == FIELD_STRING)
		return g_strdup(gtk_editable_get_text(GTK_EDITABLE(widget)));
	{
		gint value;

		if (field->kind == FIELD_INT_SPIN)
			value = gtk_spin_button_get_value_as_int(
				GTK_SPIN_BUTTON(widget));
		else
			value = atoi(gtk_editable_get_text(
				GTK_EDITABLE(widget)));
		value = CLAMP(value, field->minimum, field->maximum);
		return g_strdup_printf("%d", value);
	}
}

void prefs_options_collect_changes(PrefsOptions *options, GPtrArray *changes)
{
	GArray *bindings;
	guint i;

	if (!options || !changes)
		return;
	bindings = options_bindings_new(options);
	for (i = 0; i < bindings->len; i++)
	{
		const OptionBinding *binding = &g_array_index(
			bindings, OptionBinding, i);
		const gchar *key = binding->field->kind == FIELD_BOOL_LIST ?
			binding->info->key : binding->field->key;
		gchar *value = options_binding_value(options, binding);

		g_ptr_array_add(changes, prefs_client_config_change_new(
			"xmms", key, value));
		g_free(value);
	}
	g_array_free(bindings, TRUE);
}

static gboolean apply_conflict_value(PrefsOptions *options,
				     const OptionBinding *binding,
				     const gchar *value)
{
	const OptionField *field = binding->field;
	GtkWidget *widget = option_widget(options, binding);
	gboolean changed = TRUE;

	if (field->kind == FIELD_BOOL_LIST)
	{
		gboolean active = FALSE;

		parse_bool_value(value, &active);
		gtk_check_button_set_active(GTK_CHECK_BUTTON(widget), active);
	}
	else if (field->kind == FIELD_STRING)
		gtk_editable_set_text(GTK_EDITABLE(widget), value);
	else
	{
		gint clamped = CLAMP(atoi(value), field->minimum,
				     field->maximum);

		if (field->kind == FIELD_INT_SPIN)
			gtk_spin_button_set_value(
				GTK_SPIN_BUTTON(widget), clamped);
		else
		{
			gchar *text = g_strdup_printf("%d", clamped);

			gtk_editable_set_text(GTK_EDITABLE(widget), text);
			g_free(text);
		}
	}
	return changed;
}

gboolean prefs_options_apply_conflicts(PrefsOptions *options,
				       GPtrArray *results)
{
	GArray *bindings;
	guint i;
	gboolean conflicts = FALSE;
	gboolean was_opening;

	if (!options || !results)
		return FALSE;
	bindings = options_bindings_new(options);
	was_opening = options->is_opening;
	options->is_opening = TRUE;
	for (i = 0; i < results->len; i++)
	{
		PrefsClientConfigApplyResult *result =
			g_ptr_array_index(results, i);
		guint j;

		if (!result || !result->observed ||
		    result->status != PREFS_CLIENT_APPLY_CONFLICT)
			continue;
		for (j = 0; j < bindings->len; j++)
		{
			const OptionBinding *binding = &g_array_index(
				bindings, OptionBinding, j);
			const gchar *key = binding->field->kind ==
				FIELD_BOOL_LIST ? binding->info->key :
				binding->field->key;

			if (g_strcmp0(key, result->key) == 0 &&
			    result->current)
			{
				gchar *shown;

				apply_conflict_value(options, binding,
						     result->current);
				shown = options_binding_value(options,
							      binding);
				prefs_client_config_baseline_set(
					options->client, "xmms", key, shown);
				g_free(shown);
				conflicts = TRUE;
				break;
			}
		}
	}
	options->is_opening = was_opening;
	g_array_free(bindings, TRUE);
	return conflicts;
}
