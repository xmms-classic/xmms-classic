#include "prefs_client_private.h"

GPtrArray *prefs_client_parse_plugin_list(gconstpointer reply, guint32 reply_length,
				    GError **error)
{
	GPtrArray *plugins;
	const guint8 *bytes = reply;
	guint32 count;
	guint32 offset = 4;
	guint32 i;

	if (!reply || reply_length < offset ||
	    !xmms_ctrl_u32_decode(bytes, 4, &count) ||
	    count > XMMS_CTRL_MAX_PAYLOAD / XMMS_CTRL_PLUGIN_ENTRY_SIZE)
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

		if (reply_length - offset < XMMS_CTRL_PLUGIN_ENTRY_SIZE ||
		    !xmms_ctrl_plugin_entry_decode(
			    bytes + offset, XMMS_CTRL_PLUGIN_ENTRY_SIZE,
			    &wire))
			break;
		offset += XMMS_CTRL_PLUGIN_ENTRY_SIZE;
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

GPtrArray *prefs_client_parse_plugin_list_identities(gconstpointer reply,
					       guint32 reply_length,
					       GError **error)
{
	GPtrArray *plugins;
	const guint8 *bytes = reply;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	guint32 i;

	if (!reply || reply_length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     &count) ||
	    magic != XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD /
		    XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE)
		goto invalid;
	plugins = g_ptr_array_new_with_free_func(prefs_plugin_entry_free);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginIdentityEntry wire;
		PrefsPluginEntry *entry;

		if (reply_length - offset <
			    XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE ||
		    !xmms_ctrl_plugin_identity_entry_decode(
			    bytes + offset,
			    XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE, &wire))
			goto invalid_plugins;
		offset += XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE;
		if (wire.identity_length == 0 ||
		    wire.description_length == 0 ||
		    reply_length - offset < wire.identity_length)
			goto invalid_plugins;
		if (bytes[offset + wire.identity_length - 1] != '\0')
			goto invalid_plugins;
		entry = g_new0(PrefsPluginEntry, 1);
		entry->index = wire.index;
		entry->category = wire.category;
		entry->flags = wire.flags;
		entry->identity =
			g_strndup((const gchar *) bytes + offset,
				  wire.identity_length - 1);
		offset += wire.identity_length;
		if (reply_length - offset < wire.description_length ||
		    bytes[offset + wire.description_length - 1] != '\0')
		{
			prefs_plugin_entry_free(entry);
			goto invalid_plugins;
		}
		entry->description =
			g_strndup((const gchar *) bytes + offset,
				  wire.description_length - 1);
		offset += wire.description_length;
		g_ptr_array_add(plugins, entry);
	}
	if (offset != reply_length)
		goto invalid_plugins;
	return plugins;
invalid_plugins:
	g_ptr_array_unref(plugins);
invalid:
	prefs_client_set_error(error, PREFS_CLIENT_ERROR_PROTOCOL,
		  "The player sent an invalid reply.");
	return NULL;
}

static void encode_category_request(guint16 category,
				    guint8 out[XMMS_CTRL_CATEGORY_REQUEST_SIZE])
{
	XmmsCtrlCategoryRequest request = { category, 0 };

	xmms_ctrl_category_request_encode(&request, out);
}

static GPtrArray *list_plugins_stable(PrefsClient *client, guint16 category)
{
	guint8 request_data[XMMS_CTRL_CATEGORY_REQUEST_SIZE];
	gpointer reply = NULL;
	guint32 reply_length = 0;
	GPtrArray *plugins = NULL;
	GError *error = NULL;

	encode_category_request(category, request_data);
	if (prefs_client_sync_request(client, CMD_PLUGIN_LIST_IDENTITIES,
				      request_data, sizeof (request_data),
				      NULL, NULL, NULL, &reply,
				      &reply_length, NULL))
	{
		plugins = prefs_client_parse_plugin_list_identities(reply, reply_length,
						       &error);
		g_clear_error(&error);
		g_free(reply);
	}
	return plugins;
}

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category)
{
	guint8 request_data[XMMS_CTRL_CATEGORY_REQUEST_SIZE];
	gpointer reply = NULL;
	guint32 reply_length = 0;
	GPtrArray *plugins;

	plugins = list_plugins_stable(client, category);
	if (plugins)
		return plugins;
	encode_category_request(category, request_data);
	if (!prefs_client_sync_request(client, CMD_PLUGIN_LIST, request_data,
			  sizeof (request_data), NULL, NULL, NULL,
			  &reply, &reply_length, NULL))
		return NULL;
	plugins = prefs_client_parse_plugin_list(reply, reply_length, NULL);
	g_free(reply);
	return plugins;
}

typedef struct
{
	PrefsClientListFunc callback;
	gpointer data;
	guint8 request[XMMS_CTRL_CATEGORY_REQUEST_SIZE];
	gboolean legacy_stage;
	GCancellable *cancellable;
} ListContext;

static void list_context_free(ListContext *context)
{
	g_clear_object(&context->cancellable);
	g_free(context);
}

static void list_ready(PrefsClient *client, PrefsClientRawResult *result, gpointer data)
{
	ListContext *context = data;
	GPtrArray *plugins = NULL;
	GError *error = NULL;

	if (!context->legacy_stage)
	{
		if (!result->error)
		{
			plugins = prefs_client_parse_plugin_list_identities(
				result->reply, result->reply_length, &error);
			g_clear_error(&error);
			if (plugins)
			{
				context->callback(client, plugins, NULL,
						  context->data);
				g_ptr_array_unref(plugins);
				list_context_free(context);
				return;
			}
		}
		else if (result->error->code ==
			 PREFS_CLIENT_ERROR_CANCELLED ||
			 result->error->code == PREFS_CLIENT_ERROR_TIMEOUT)
		{
			context->callback(client, NULL, result->error,
					  context->data);
			list_context_free(context);
			return;
		}
		context->legacy_stage = TRUE;
		prefs_client_async_request(client, CMD_PLUGIN_LIST,
			      context->request, sizeof (context->request),
			      FALSE, NULL, NULL, NULL,
			      context->cancellable, list_ready, context);
		return;
	}
	if (result->error)
		error = result->error;
	else
		plugins = prefs_client_parse_plugin_list(result->reply, result->reply_length,
						     &error);
	context->callback(client, plugins, error, context->data);
	if (plugins)
		g_ptr_array_unref(plugins);
	list_context_free(context);
}

void prefs_client_list_plugins_async(PrefsClient *client, guint16 category,
				     GCancellable *cancellable,
				     PrefsClientListFunc callback,
				     gpointer data)
{
	ListContext *context;

	if (!client || !callback)
		return;
	context = g_new0 (ListContext, 1);
	context->callback = callback;
	context->data = data;
	encode_category_request(category, context->request);
	if (cancellable)
		context->cancellable = g_object_ref(cancellable);
	prefs_client_async_request(client, CMD_PLUGIN_LIST_IDENTITIES,
		      context->request, sizeof (context->request),
		      FALSE, NULL, NULL, NULL, cancellable, list_ready,
		      context);
}

void prefs_plugin_entry_free(gpointer data)
{
	PrefsPluginEntry *entry = data;

	if (!entry)
		return;
	g_free(entry->identity);
	g_free(entry->description);
	g_free(entry);
}

PrefsPluginEntry *prefs_plugin_entry_copy(const PrefsPluginEntry *entry)
{
	PrefsPluginEntry *copy;

	if (!entry)
		return NULL;
	copy = g_new0(PrefsPluginEntry, 1);
	copy->index = entry->index;
	copy->category = entry->category;
	copy->flags = entry->flags;
	copy->identity = g_strdup(entry->identity);
	copy->description = g_strdup(entry->description);
	return copy;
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

gboolean prefs_client_send_status(PrefsClient *client, guint16 command,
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
	guint8 encoded[XMMS_CTRL_PLUGIN_STATE_SIZE];

	xmms_ctrl_plugin_state_encode(&state, encoded);
	return prefs_client_send_status(client, CMD_PLUGIN_SET_ENABLED, encoded,
					sizeof (encoded));
}

void prefs_client_set_plugin_enabled_async(PrefsClient *client,
					   guint16 category, guint16 index,
					   gboolean enabled,
					   GCancellable *cancellable,
					   PrefsClientActionFunc callback,
					   gpointer data)
{
	XmmsCtrlPluginState state = { category, index, enabled ? 1 : 0, 0 };
	guint8 encoded[XMMS_CTRL_PLUGIN_STATE_SIZE];

	xmms_ctrl_plugin_state_encode(&state, encoded);
	prefs_client_action_async(client, CMD_PLUGIN_SET_ENABLED, encoded,
				  sizeof (encoded), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };
	guint8 encoded[XMMS_CTRL_PLUGIN_REF_SIZE];

	xmms_ctrl_plugin_ref_encode(&ref, encoded);
	return prefs_client_send_status(client, CMD_PLUGIN_CONFIGURE, encoded,
					sizeof (encoded));
}

void prefs_client_plugin_configure_async(PrefsClient *client,
					 guint16 category, guint16 index,
					 GCancellable *cancellable,
					 PrefsClientActionFunc callback,
					 gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };
	guint8 encoded[XMMS_CTRL_PLUGIN_REF_SIZE];

	xmms_ctrl_plugin_ref_encode(&ref, encoded);
	prefs_client_action_async(client, CMD_PLUGIN_CONFIGURE, encoded,
				  sizeof (encoded), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index)
{
	XmmsCtrlPluginRef ref = { category, index };
	guint8 encoded[XMMS_CTRL_PLUGIN_REF_SIZE];

	xmms_ctrl_plugin_ref_encode(&ref, encoded);
	return prefs_client_send_status(client, CMD_PLUGIN_ABOUT, encoded,
					sizeof (encoded));
}

void prefs_client_plugin_about_async(PrefsClient *client, guint16 category,
				     guint16 index,
				     GCancellable *cancellable,
				     PrefsClientActionFunc callback,
				     gpointer data)
{
	XmmsCtrlPluginRef ref = { category, index };
	guint8 encoded[XMMS_CTRL_PLUGIN_REF_SIZE];

	xmms_ctrl_plugin_ref_encode(&ref, encoded);
	prefs_client_action_async(client, CMD_PLUGIN_ABOUT, encoded,
				  sizeof (encoded), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}

gboolean prefs_client_select_output(PrefsClient *client, guint16 index)
{
	XmmsCtrlOutputSelect select = { index, 0 };
	guint8 encoded[XMMS_CTRL_OUTPUT_SELECT_SIZE];

	xmms_ctrl_output_select_encode(&select, encoded);
	return prefs_client_send_status(client, CMD_OUTPUT_SELECT, encoded,
					sizeof (encoded));
}

void prefs_client_select_output_async(PrefsClient *client, guint16 index,
				      GCancellable *cancellable,
				      PrefsClientActionFunc callback,
				      gpointer data)
{
	XmmsCtrlOutputSelect select = { index, 0 };
	guint8 encoded[XMMS_CTRL_OUTPUT_SELECT_SIZE];

	xmms_ctrl_output_select_encode(&select, encoded);
	prefs_client_action_async(client, CMD_OUTPUT_SELECT, encoded,
				  sizeof (encoded), cancellable, callback, data,
				  PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
}
