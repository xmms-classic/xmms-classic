#include "prefs_client_private.h"

#include <stdlib.h>
#include <string.h>

void prefs_client_config_baseline_set(PrefsClient *client,
				      const gchar *section,
				      const gchar *key,
				      const gchar *value)
{
	gchar *identity;

	if (!client || !section || !key)
		return;
	identity = prefs_client_config_identity(section, key);
	g_mutex_lock(&client->baseline_lock);
	if (!value)
	{
		g_hash_table_remove(client->baseline, identity);
		g_free(identity);
	}
	else
		g_hash_table_replace(client->baseline, identity,
				     g_strdup(value));
	g_mutex_unlock(&client->baseline_lock);
}

void prefs_client_config_baseline_set_bool(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gboolean value)
{
	prefs_client_config_baseline_set(client, section, key,
					 value ? "TRUE" : "FALSE");
}

void prefs_client_config_baseline_set_int(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  gint value)
{
	gchar *text = g_strdup_printf("%d", value);

	prefs_client_config_baseline_set(client, section, key, text);
	g_free(text);
}

typedef struct
{
	PrefsClientStringFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} StringContext;

static void get_string_ready(PrefsClient *client, PrefsClientRawResult *result,
			     gpointer data)
{
	StringContext *context = data;
	XmmsCtrlConfigReply config;
	GError *error = NULL;
	gchar *value = NULL;

	if (result->error)
		error = result->error;
	else if (!result->reply ||
		 result->reply_length < sizeof (config))
		prefs_client_set_error(&error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
	else
	{
		memcpy(&config, result->reply, sizeof (config));
		if (!config.found)
			prefs_client_set_error(&error, PREFS_CLIENT_ERROR_NOT_FOUND,
				  "The setting is not present.");
		else if (result->reply_length > sizeof (config))
		{
			const gchar *text = (const gchar *) result->reply +
					    sizeof (config);
			guint32 available = result->reply_length -
					    sizeof (config);

			if (memchr(text, '\0', available))
				value = g_strdup(text);
		}
		if (!error && !value)
			prefs_client_set_error(&error, PREFS_CLIENT_ERROR_PROTOCOL,
				  "The player sent an invalid reply.");
	}
	if (value)
		prefs_client_config_baseline_set(client, context->section,
						 context->key, value);
	context->callback(client, value, error, context->data);
	g_free(value);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  GCancellable *cancellable,
					  PrefsClientStringFunc callback,
					  gpointer data)
{
	GByteArray *request_data;
	StringContext *context;

	if (!client || !callback)
		return;
	request_data = g_byte_array_new();
	if (!prefs_client_append_string(request_data, section) ||
	    !prefs_client_append_string(request_data, key))
	{
		g_byte_array_free(request_data, TRUE);
		return;
	}
	context = g_new0 (StringContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	prefs_client_async_request(client, CMD_CONFIG_GET, request_data->data,
		      request_data->len, FALSE, NULL, NULL, NULL, cancellable,
		      get_string_ready, context);
	g_byte_array_free(request_data, TRUE);
}

gboolean prefs_client_config_get_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, gchar **value)
{
	GByteArray *request_data;
	XmmsCtrlConfigReply config;
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean found = FALSE;

	if (!value)
		return FALSE;
	*value = NULL;
	request_data = g_byte_array_new();
	if (!prefs_client_append_string(request_data, section) ||
	    !prefs_client_append_string(request_data, key))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	if (prefs_client_sync_request(client, CMD_CONFIG_GET, request_data->data,
			 request_data->len, NULL, NULL, NULL, &reply,
			 &reply_length, NULL) &&
	    reply && reply_length >= sizeof (config))
	{
		memcpy(&config, reply, sizeof (config));
		if (config.found && reply_length > sizeof (config))
		{
			const gchar *text = (const gchar *) reply +
					    sizeof (config);
			guint32 available = reply_length - sizeof (config);

			if (memchr(text, '\0', available))
			{
				*value = g_strdup(text);
				found = TRUE;
			}
		}
	}
	if (found)
		prefs_client_config_baseline_set(client, section, key,
						 *value);
	g_free(reply);
	g_byte_array_free(request_data, TRUE);
	return found;
}

gboolean prefs_client_config_set_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, const gchar *value)
{
	GByteArray *request_data;
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean ok;

	if (!client || !section || !key || !value)
		return FALSE;
	request_data = g_byte_array_new();
	if (!prefs_client_append_string(request_data, section) ||
	    !prefs_client_append_string(request_data, key) ||
	    !prefs_client_append_string(request_data, value))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	if (!prefs_client_sync_request(client, CMD_CONFIG_SET, request_data->data,
			  request_data->len, section, key, value, &reply,
			  &reply_length, NULL))
	{
		g_byte_array_free(request_data, TRUE);
		return FALSE;
	}
	ok = prefs_client_status_ok(reply, reply_length);
	if (ok)
		prefs_client_config_baseline_set(client, section, key, value);
	g_free(reply);
	g_byte_array_free(request_data, TRUE);
	return ok;
}

void prefs_client_config_set_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  const gchar *value,
					  GCancellable *cancellable,
					  PrefsClientActionFunc callback,
					  gpointer data)
{
	GByteArray *request_data;

	if (!client || !callback || !section || !key || !value)
		return;
	request_data = g_byte_array_new();
	if (!prefs_client_append_string(request_data, section) ||
	    !prefs_client_append_string(request_data, key) ||
	    !prefs_client_append_string(request_data, value))
	{
		g_byte_array_free(request_data, TRUE);
		return;
	}
	prefs_client_action_async(client, CMD_CONFIG_SET, request_data->data,
				  request_data->len, cancellable, callback,
				  data, PREFS_CLIENT_ERROR_REJECTED,
				  section, key, value);
	g_byte_array_free(request_data, TRUE);
}

typedef struct
{
	PrefsClientBoolFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} BoolContext;

typedef struct
{
	PrefsClientIntFunc callback;
	gpointer data;
	gchar *section;
	gchar *key;
} IntContext;

static void get_bool_ready(PrefsClient *client, const gchar *value,
			   const GError *error, gpointer data)
{
	BoolContext *context = data;
	gboolean parsed = FALSE;

	if (!error && value)
	{
		parsed = g_ascii_strcasecmp(value, "TRUE") == 0 ||
			 g_ascii_strcasecmp(value, "YES") == 0 ||
			 g_strcmp0(value, "1") == 0;
		prefs_client_config_baseline_set_bool(client,
						      context->section,
						      context->key, parsed);
	}
	context->callback(client, parsed, error, context->data);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_bool_value_async(PrefsClient *client,
					      const gchar *section,
					      const gchar *key,
					      GCancellable *cancellable,
					      PrefsClientBoolFunc callback,
					      gpointer data)
{
	BoolContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (BoolContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	prefs_client_config_get_string_async(client, section, key,
					     cancellable, get_bool_ready,
					     context);
}

gboolean prefs_client_config_get_bool_value(PrefsClient *client,
					    const gchar *section,
					    const gchar *key,
					    gboolean *value)
{
	gchar *text = NULL;
	gboolean ok;

	if (!value)
		return FALSE;
	ok = prefs_client_config_get_string(client, section, key, &text);
	if (!ok || !text)
	{
		g_free(text);
		return FALSE;
	}
	*value = g_ascii_strcasecmp(text, "TRUE") == 0 ||
		 g_ascii_strcasecmp(text, "YES") == 0 ||
		 g_strcmp0(text, "1") == 0;
	g_free(text);
	prefs_client_config_baseline_set_bool(client, section, key, *value);
	return TRUE;
}

gboolean prefs_client_config_get_bool(PrefsClient *client,
				      const gchar *section, const gchar *key)
{
	gboolean value = FALSE;

	prefs_client_config_get_bool_value(client, section, key, &value);
	return value;
}

gboolean prefs_client_config_set_bool(PrefsClient *client,
				      const gchar *section, const gchar *key,
				      gboolean value)
{
	return prefs_client_config_set_string(client, section, key,
					      value ? "TRUE" : "FALSE");
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
} BoolSetContext;

static void set_bool_ready(PrefsClient *client, const GError *error,
			   gpointer data)
{
	BoolSetContext *context = data;

	context->callback(client, error, context->data);
	g_free(context);
}

void prefs_client_config_set_bool_async(PrefsClient *client,
					const gchar *section,
					const gchar *key, gboolean value,
					GCancellable *cancellable,
					PrefsClientActionFunc callback,
					gpointer data)
{
	BoolSetContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (BoolSetContext, 1);
	context->callback = callback;
	context->data = data;
	prefs_client_config_set_string_async(client, section, key,
					     value ? "TRUE" : "FALSE",
					     cancellable, set_bool_ready,
					     context);
}

static void get_int_ready(PrefsClient *client, const gchar *value,
			  const GError *error, gpointer data)
{
	IntContext *context = data;
	gint parsed = 0;

	if (!error && value)
	{
		parsed = atoi(value);
		prefs_client_config_baseline_set_int(client,
						     context->section,
						     context->key, parsed);
	}
	context->callback(client, parsed, error, context->data);
	g_free(context->section);
	g_free(context->key);
	g_free(context);
}

void prefs_client_config_get_int_value_async(PrefsClient *client,
					     const gchar *section,
					     const gchar *key,
					     GCancellable *cancellable,
					     PrefsClientIntFunc callback,
					     gpointer data)
{
	IntContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (IntContext, 1);
	context->callback = callback;
	context->data = data;
	context->section = g_strdup(section);
	context->key = g_strdup(key);
	prefs_client_config_get_string_async(client, section, key,
					     cancellable, get_int_ready,
					     context);
}

gboolean prefs_client_config_get_int_value(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gint *value)
{
	gchar *text = NULL;
	gboolean ok;

	if (!value)
		return FALSE;
	ok = prefs_client_config_get_string(client, section, key, &text);
	if (!ok || !text)
	{
		g_free(text);
		return FALSE;
	}
	*value = atoi(text);
	g_free(text);
	prefs_client_config_baseline_set_int(client, section, key, *value);
	return TRUE;
}

gint prefs_client_config_get_int(PrefsClient *client, const gchar *section,
				 const gchar *key)
{
	gint value = 0;

	prefs_client_config_get_int_value(client, section, key, &value);
	return value;
}

gboolean prefs_client_config_set_int(PrefsClient *client, const gchar *section,
				     const gchar *key, gint value)
{
	gchar *text = g_strdup_printf("%d", value);
	gboolean ok = prefs_client_config_set_string(client, section, key,
						     text);

	g_free(text);
	return ok;
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
} IntSetContext;

static void set_int_ready(PrefsClient *client, const GError *error,
			  gpointer data)
{
	IntSetContext *context = data;

	context->callback(client, error, context->data);
	g_free(context);
}

void prefs_client_config_set_int_async(PrefsClient *client,
				       const gchar *section,
				       const gchar *key, gint value,
				       GCancellable *cancellable,
				       PrefsClientActionFunc callback,
				       gpointer data)
{
	IntSetContext *context;
	gchar *text;

	if (!client || !callback)
		return;
	context = g_new0 (IntSetContext, 1);
	context->callback = callback;
	context->data = data;
	text = g_strdup_printf("%d", value);
	prefs_client_config_set_string_async(client, section, key, text,
					     cancellable, set_int_ready,
					     context);
	g_free(text);
}
