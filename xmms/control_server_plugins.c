#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <string.h>

#include "control_server_plugins.h"
#include "control_server_util.h"
#include "libxmms/trace.h"

XmmsCtrlPluginInfo *xmms_ctrl_plugin_info_new(guint16 index, guint16 category,
					      guint16 flags,
					      const gchar *identity,
					      const gchar *description)
{
	XmmsCtrlPluginInfo *info = g_new0(XmmsCtrlPluginInfo, 1);

	info->index = index;
	info->category = category;
	info->flags = flags;
	info->identity = g_strdup(identity ? identity : "");
	info->description = g_strdup(description ? description : "");
	return info;
}

void xmms_ctrl_plugin_info_free(gpointer data)
{
	XmmsCtrlPluginInfo *info = data;

	if (!info)
		return;
	g_free(info->identity);
	g_free(info->description);
	g_free(info);
}

static GPtrArray *list_plugins(const XmmsCtrlBackend *backend,
			       guint16 category)
{
	if (!backend || !backend->list_plugins)
		return NULL;
	return backend->list_plugins(backend->user_data, category);
}

static gboolean identity_unique(GPtrArray *plugins, guint16 category,
				const gchar *identity)
{
	guint32 matches = 0;
	guint32 i;

	if (!plugins || !identity || !identity[0])
		return FALSE;
	for (i = 0; i < plugins->len; i++)
	{
		XmmsCtrlPluginInfo *info = g_ptr_array_index(plugins, i);

		if (info->category == category &&
		    g_strcmp0(info->identity, identity) == 0)
			matches++;
	}
	return matches == 1;
}

static gboolean resolve_identity(const XmmsCtrlBackend *backend,
				 guint16 category, const gchar *identity,
				 gchar **resolved)
{
	GPtrArray *plugins = list_plugins(backend, category);
	gboolean ok;

	ok = identity_unique(plugins, category, identity);
	if (ok)
		*resolved = g_strdup(identity);
	if (plugins)
		g_ptr_array_unref(plugins);
	return ok;
}

static gboolean resolve_index(const XmmsCtrlBackend *backend,
			      guint16 category, guint16 index,
			      gchar **identity)
{
	GPtrArray *plugins = list_plugins(backend, category);
	XmmsCtrlPluginInfo *found = NULL;
	guint32 matches = 0;
	guint32 i;
	gboolean ok = FALSE;

	if (!plugins)
		return FALSE;
	for (i = 0; i < plugins->len; i++)
	{
		XmmsCtrlPluginInfo *info = g_ptr_array_index(plugins, i);

		if (info->category == category && info->index == index)
		{
			found = info;
			matches++;
		}
	}
	if (matches == 1 && found && found->identity &&
	    identity_unique(plugins, category, found->identity))
	{
		*identity = g_strdup(found->identity);
		ok = TRUE;
	}
	g_ptr_array_unref(plugins);
	return ok;
}

static guint16 clamped_length(gsize length)
{
	return length > G_MAXUINT16 ? G_MAXUINT16 : (guint16) length;
}

static gboolean decode_category_request(gconstpointer data, guint32 length,
					XmmsCtrlCategoryRequest *request)
{
	return data && length >= XMMS_CTRL_CATEGORY_REQUEST_SIZE &&
	       xmms_ctrl_category_request_decode(data,
						 XMMS_CTRL_CATEGORY_REQUEST_SIZE,
						 request);
}

GByteArray *xmms_ctrl_handle_plugin_list(const XmmsCtrlBackend *backend,
					 gconstpointer data, guint32 length)
{
	XmmsCtrlCategoryRequest request;
	GByteArray *payload = g_byte_array_new();
	GPtrArray *plugins = NULL;
	guint8 count_bytes[4];
	guint32 count = 0;
	guint32 i;

	if (decode_category_request(data, length, &request))
	{
		plugins = list_plugins(backend, request.category);
		if (plugins)
			count = plugins->len;
	}
	xmms_ctrl_u32_encode(count, count_bytes);
	g_byte_array_append(payload, count_bytes, sizeof (count_bytes));
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginInfo *info = g_ptr_array_index(plugins, i);
		XmmsCtrlPluginEntry entry;
		guint8 encoded[XMMS_CTRL_PLUGIN_ENTRY_SIZE];
		gsize description_length = strlen(info->description) + 1;

		entry.index = info->index;
		entry.category = info->category;
		entry.flags = info->flags;
		entry.description_length = clamped_length(description_length);
		xmms_ctrl_plugin_entry_encode(&entry, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) info->description,
				    entry.description_length);
	}
	if (plugins)
		g_ptr_array_unref(plugins);
	return payload;
}

static void append_plugin_identity_entries(GByteArray *payload,
					   GPtrArray *plugins,
					   guint16 category, gboolean filter,
					   guint32 *count)
{
	guint32 i;

	for (i = 0; i < plugins->len; i++)
	{
		XmmsCtrlPluginInfo *info = g_ptr_array_index(plugins, i);
		XmmsCtrlPluginIdentityEntry entry;
		guint8 encoded[XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE];
		const gchar *identity = info->identity ? info->identity : "";
		gsize identity_length = strlen(identity) + 1;
		gsize description_length = strlen(info->description) + 1;

		if (filter && info->category != category)
			continue;
		entry.index = info->index;
		entry.category = info->category;
		entry.flags = info->flags;
		entry.identity_length = clamped_length(identity_length);
		entry.description_length = clamped_length(description_length);
		entry.reserved = 0;
		xmms_ctrl_plugin_identity_entry_encode(&entry, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) identity,
				    entry.identity_length);
		g_byte_array_append(payload, (const guint8 *) info->description,
				    entry.description_length);
		(*count)++;
	}
}

static void write_identity_header(GByteArray *payload, guint32 count)
{
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

	if (payload->len < sizeof (header))
		return;
	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, count, header);
	memcpy(payload->data, header, sizeof (header));
}

GByteArray *xmms_ctrl_handle_plugin_list_identities(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length)
{
	XmmsCtrlCategoryRequest request;
	GByteArray *payload = g_byte_array_new();
	GPtrArray *plugins = NULL;
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];
	guint32 count = 0;

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, 0, header);
	g_byte_array_append(payload, header, sizeof (header));
	if (decode_category_request(data, length, &request))
	{
		plugins = list_plugins(backend, request.category);
		if (plugins)
			append_plugin_identity_entries(payload, plugins,
					       request.category, FALSE,
					       &count);
	}
	write_identity_header(payload, count);
	if (plugins)
		g_ptr_array_unref(plugins);
	return payload;
}

GByteArray *xmms_ctrl_handle_plugin_list_batch_identities(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length)
{
	const guint8 *bytes = data;
	GByteArray *payload = g_byte_array_new();
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];
	guint32 count = 0;
	guint32 request_count;
	guint32 i;

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC, 0, header);
	g_byte_array_append(payload, header, sizeof (header));
	if (bytes && length > 0 &&
	    length % XMMS_CTRL_CATEGORY_REQUEST_SIZE == 0)
	{
		request_count = length / XMMS_CTRL_CATEGORY_REQUEST_SIZE;
		if (request_count <= XMMS_CTRL_PLUGIN_BATCH_MAX)
		{
			for (i = 0; i < request_count; i++)
			{
				XmmsCtrlCategoryRequest request;
				GPtrArray *plugins;

				if (!xmms_ctrl_category_request_decode(
					    bytes + i *
					    XMMS_CTRL_CATEGORY_REQUEST_SIZE,
					    XMMS_CTRL_CATEGORY_REQUEST_SIZE,
					    &request))
					continue;
				plugins = list_plugins(backend,
						       request.category);
				if (!plugins)
					continue;
				append_plugin_identity_entries(payload, plugins,
							       request.category, TRUE,
							       &count);
				g_ptr_array_unref(plugins);
			}
		}
	}
	write_identity_header(payload, count);
	return payload;
}

GByteArray *xmms_ctrl_handle_plugin_state(const XmmsCtrlBackend *backend,
					  gconstpointer data,
					  guint32 length)
{
	XmmsCtrlPluginState state;
	gchar *identity = NULL;
	gboolean ok = FALSE;

	if (backend && backend->set_plugin_enabled &&
	    data && length >= XMMS_CTRL_PLUGIN_STATE_SIZE &&
	    xmms_ctrl_plugin_state_decode(data, XMMS_CTRL_PLUGIN_STATE_SIZE,
					  &state) &&
	    resolve_index(backend, state.category, state.index, &identity))
	{
		ok = backend->set_plugin_enabled(backend->user_data,
						 state.category, identity,
						 state.enabled != 0);
		g_free(identity);
	}
	return xmms_ctrl_status_payload(ok);
}

GByteArray *xmms_ctrl_handle_plugin_identity_state(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length)
{
	XmmsCtrlPluginIdentityState state;
	const gchar *identity;
	gchar *resolved = NULL;
	guint32 offset = XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE;
	gboolean ok = FALSE;

	if (backend && backend->set_plugin_enabled &&
	    data && length >= XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE &&
	    xmms_ctrl_plugin_identity_state_decode(
		    data, XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE, &state))
	{
		identity = xmms_ctrl_next_string(data, length, &offset);
		if (identity && identity[0] && offset == length &&
		    resolve_identity(backend, state.category, identity,
				     &resolved))
		{
			ok = backend->set_plugin_enabled(backend->user_data,
							 state.category,
							 identity,
							 state.enabled != 0);
			g_free(resolved);
		}
	}
	return xmms_ctrl_status_payload(ok);
}

GByteArray *xmms_ctrl_handle_plugin_ref(const XmmsCtrlBackend *backend,
					gconstpointer data, guint32 length,
					gboolean configure)
{
	XmmsCtrlPluginRef ref;
	gchar *identity = NULL;
	gboolean ok = FALSE;
	const gchar *stage = configure ? "plugin.configure" : "plugin.about";

	XMMS_TRACE_CALLBACK(stage);
	if (backend && data && length >= XMMS_CTRL_PLUGIN_REF_SIZE &&
	    xmms_ctrl_plugin_ref_decode(data, XMMS_CTRL_PLUGIN_REF_SIZE,
					&ref) &&
	    resolve_index(backend, ref.category, ref.index, &identity))
	{
		if (configure && backend->plugin_configure)
			ok = backend->plugin_configure(backend->user_data,
						       ref.category,
						       identity);
		else if (!configure && backend->plugin_about)
			ok = backend->plugin_about(backend->user_data,
						   ref.category, identity);
		g_free(identity);
	}
	return xmms_ctrl_status_payload(ok);
}

GByteArray *xmms_ctrl_handle_plugin_identity_ref(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length,
	gboolean configure)
{
	XmmsCtrlPluginIdentityRef ref;
	const gchar *identity;
	gchar *resolved = NULL;
	guint32 offset = XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE;
	gboolean ok = FALSE;
	const gchar *stage = configure ? "plugin.configure" : "plugin.about";

	XMMS_TRACE_CALLBACK(stage);
	if (data && length >= XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE &&
	    xmms_ctrl_plugin_identity_ref_decode(
		    data, XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE, &ref))
	{
		identity = xmms_ctrl_next_string(data, length, &offset);
		if (identity && identity[0] && offset == length &&
		    resolve_identity(backend, ref.category, identity,
				     &resolved))
		{
			if (configure && backend->plugin_configure)
				ok = backend->plugin_configure(
					backend->user_data, ref.category,
					identity);
			else if (!configure && backend->plugin_about)
				ok = backend->plugin_about(
					backend->user_data, ref.category,
					identity);
			g_free(resolved);
		}
	}
	return xmms_ctrl_status_payload(ok);
}

GByteArray *xmms_ctrl_handle_output_select(const XmmsCtrlBackend *backend,
					   gconstpointer data,
					   guint32 length)
{
	XmmsCtrlOutputSelect select;
	gchar *identity = NULL;
	gboolean ok = FALSE;

	if (backend && backend->select_output && data &&
	    length >= XMMS_CTRL_OUTPUT_SELECT_SIZE &&
	    xmms_ctrl_output_select_decode(
		    data, XMMS_CTRL_OUTPUT_SELECT_SIZE, &select) &&
	    resolve_index(backend, XMMS_CTRL_PLUGIN_OUTPUT, select.index,
			  &identity))
	{
		ok = backend->select_output(backend->user_data, identity);
		g_free(identity);
	}
	return xmms_ctrl_status_payload(ok);
}

GByteArray *xmms_ctrl_handle_output_select_identity(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length)
{
	const gchar *identity;
	gchar *resolved = NULL;
	guint32 offset = 0;
	gboolean ok = FALSE;

	identity = xmms_ctrl_next_string(data, length, &offset);
	if (backend && backend->select_output && identity && identity[0] &&
	    offset == length &&
	    resolve_identity(backend, XMMS_CTRL_PLUGIN_OUTPUT, identity,
			     &resolved))
	{
		ok = backend->select_output(backend->user_data, identity);
		g_free(resolved);
	}
	return xmms_ctrl_status_payload(ok);
}

XmmsCtrlServeResult xmms_ctrl_handle_plugin_snapshot(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length,
	GByteArray **reply)
{
	(void) data;
	if (length != 0 || !backend || !backend->plugin_state_snapshot ||
	    !reply ||
	    !backend->plugin_state_snapshot(backend->user_data, reply))
		return XMMS_CTRL_SERVE_ERROR;
	return XMMS_CTRL_SERVE_KEEP_OPEN;
}

GByteArray *xmms_ctrl_handle_vis_frame(const XmmsCtrlBackend *backend,
				    gconstpointer data, guint32 length)
{
	XmmsCtrlVisRequest request;
	XmmsCtrlVisTitleFrame reply = { 0 };
	GByteArray *payload = g_byte_array_new();

	if (!xmms_ctrl_read_fixed(data, length, &request, sizeof (request)))
	{
		g_byte_array_append(payload, (const guint8 *) &reply.frame,
				    sizeof (reply.frame));
		return payload;
	}
	reply.frame.wants = request.wants;
	reply.frame.pcm_channels = request.pcm_channels;
	reply.frame.freq_channels = request.freq_channels;
	if (backend && backend->vis_frame)
		backend->vis_frame(backend->user_data, &request, &reply.frame);
	if (request.title_revision && backend && backend->vis_title)
		reply.title_revision = backend->vis_title(request.title_revision,
							 reply.title, sizeof (reply.title));
	if (reply.title_revision && reply.title_revision != request.title_revision)
		g_byte_array_append(payload, (const guint8 *) &reply,
				    sizeof (reply));
	else
		g_byte_array_append(payload, (const guint8 *) &reply.frame,
				    sizeof (reply.frame));
	return payload;
}
