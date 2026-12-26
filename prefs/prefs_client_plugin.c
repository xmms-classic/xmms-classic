#include "prefs_client_private.h"

static GPtrArray *parse_plugin_list(gconstpointer reply, guint32 reply_length,
				    GError **error)
{
	GPtrArray *plugins;
	const guint8 *bytes = reply;
	guint32 count;
	guint32 offset = sizeof (count);
	guint32 i;

	if (!reply || reply_length < sizeof (count))
	{
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return NULL;
	}
	memcpy(&count, bytes, sizeof (count));
	if (count > XMMS_CTRL_MAX_PAYLOAD / sizeof (XmmsCtrlPluginEntry))
	{
		prefs_client_set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
			  "The player sent an invalid reply.");
		return NULL;
	}
	plugins = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginEntry wire;
		PrefsPluginEntry *entry;

		if (reply_length - offset < sizeof (wire))
			break;
		memcpy(&wire, bytes + offset, sizeof (wire));
		offset += sizeof (wire);
		if (wire.description_length == 0 ||
		    reply_length - offset < wire.description_length)
			break;
		entry = g_new0(PrefsPluginEntry, 1);
		entry->index = wire.index;
		entry->category = wire.category;
		entry->flags = wire.flags;
		entry->description =
			g_strndup((const gchar *) bytes + offset,
				  wire.description_length - 1);
		offset += wire.description_length;
		g_ptr_array_add(plugins, entry);
	}
	return plugins;
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	XmmsCtrlCategoryRequest request_data = { category, 0 };
	gpointer reply = NULL;
	guint32 reply_length = 0;
	GPtrArray *plugins;

	if (!prefs_client_sync_request(client, CMD_PLUGIN_LIST, &request_data,
			  sizeof (request_data), NULL, NULL, NULL,
			  &reply, &reply_length, NULL))
		return NULL;
	plugins = parse_plugin_list(reply, reply_length, NULL);
	g_free(reply);
	return plugins;
}

typedef struct
{
	PrefsClientListFunc callback;
	gpointer data;
} ListContext;

static void list_ready(PrefsClient *client, PrefsClientRawResult *result, gpointer data)
{
	ListContext *context = data;
	GPtrArray *plugins = NULL;
	GError *error = NULL;

	if (result->error)
		error = result->error;
	else
		plugins = parse_plugin_list(result->reply, result->reply_length,
					     &error);
	context->callback(client, plugins, error, context->data);
	if (plugins)
		g_ptr_array_unref(plugins);
	g_free(context);
}

void prefs_client_list_plugins_async(PrefsClient *client, guint16 category,
				     GCancellable *cancellable,
				     PrefsClientListFunc callback,
				     gpointer data)
{
	XmmsCtrlCategoryRequest request = { category, 0 };
	ListContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (ListContext, 1);
	context->callback = callback;
	context->data = data;
	prefs_client_async_request(client, CMD_PLUGIN_LIST, &request, sizeof (request),
		      FALSE, NULL, NULL, NULL, cancellable, list_ready,
		      context);
}

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *entry = data;

	if (!entry)
		return;
	g_free(entry->description);
	g_free(entry);
}

typedef struct
{
	PrefsClientActionFunc callback;
	gpointer data;
	PrefsClientError rejected;
} ActionContext;

static void action_ready(PrefsClient *client, PrefsClientRawResult *result, gpointer data)
{
	ActionContext *context = data;
	GError *error = NULL;

	if (result->error)
		error = result->error;
	else if (!result->skipped)
		prefs_client_parse_status(result->reply, result->reply_length, &error,
			     context->rejected);
	context->callback(client, error, context->data);
	g_free(context);
}

void prefs_client_action_async(PrefsClient *client, guint16 command,
			       const void *argument, guint32 length,
			       GCancellable *cancellable,
			       PrefsClientActionFunc callback, gpointer data,
			       PrefsClientError rejected,
			       const gchar *baseline_section,
			       const gchar *baseline_key,
			       const gchar *baseline_value)
{
	ActionContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (ActionContext, 1);
	context->callback = callback;
	context->data = data;
	context->rejected = rejected;
	prefs_client_async_request(client, command, argument, length, FALSE,
		      baseline_section, baseline_key, baseline_value,
		      cancellable, action_ready, context);
}

static gboolean send_status(PrefsClient *client, guint16 command,
			    const void *argument, guint32 length)
{
	gpointer reply = NULL;
	guint32 reply_length = 0;
	gboolean ok;

	if (!prefs_client_sync_request(client, command, argument, length, NULL, NULL, NULL,
			  &reply, &reply_length, NULL))
		return FALSE;
	ok = prefs_client_status_ok(reply, reply_length);
	g_free(reply);
	return ok;
}

gboolean prefs_client_set_plugin_enabled(PrefsClient *client, guint16 category,
					 guint16 index, gboolean enabled)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };

	return send_status(client, CMD_PLUGIN_SET_ENABLED, &state,
			   sizeof (state));
}

void prefs_client_set_plugin_enabled_async(PrefsClient *client,
					   guint16 category, guint16 index,
					   gboolean enabled,
					   GCancellable *cancellable,
					   PrefsClientActionFunc callback,
					   gpointer data)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };

	prefs_client_action_async(client, CMD_PLUGIN_SET_ENABLED, &state,
				  sizeof (state), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_CONFIGURE, &ref, sizeof (ref));
}

void prefs_client_plugin_configure_async(PrefsClient *client,
					 guint16 category, guint16 index,
					 GCancellable *cancellable,
					 PrefsClientActionFunc callback,
					 gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };

	prefs_client_action_async(client, CMD_PLUGIN_CONFIGURE, &ref,
				  sizeof (ref), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };

	return send_status(client, CMD_PLUGIN_ABOUT, &ref, sizeof (ref));
}

void prefs_client_plugin_about_async(PrefsClient *client, guint16 category,
				     guint16 index,
				     GCancellable *cancellable,
				     PrefsClientActionFunc callback,
				     gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };

	prefs_client_action_async(client, CMD_PLUGIN_ABOUT, &ref, sizeof (ref),
				  cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_select_output(PrefsClient *client, guint16 index)
{
	XmmsCtrlOutputSelect select = { index, 0 };

	return send_status(client, CMD_OUTPUT_SELECT, &select, sizeof (select));
}

void prefs_client_select_output_async(PrefsClient *client, guint16 index,
				      GCancellable *cancellable,
				      PrefsClientActionFunc callback,
				      gpointer data)
{
	XmmsCtrlOutputSelect select = { index, 0 };

	prefs_client_action_async(client, CMD_OUTPUT_SELECT, &select,
				  sizeof (select), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}
