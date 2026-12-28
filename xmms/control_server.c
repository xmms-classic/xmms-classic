/*  XMMS - Cross-platform multimedia player
 *
 *  Control-socket commands for control clients. The command handler is
 *  display-server independent: the core supplies a backend, tests supply
 *  a fake over a socket pair.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <string.h>

#include "control_server.h"
#include "control_registry.h"
#include "libxmms/work.h"

XmmsCtrlPluginInfo *xmms_ctrl_plugin_info_new(guint16 index, guint16 category,
					      guint16 flags,
					      const gchar *description)
{
	XmmsCtrlPluginInfo *info = g_new0(XmmsCtrlPluginInfo, 1);

	info->index = index;
	info->category = category;
	info->flags = flags;
	info->description = g_strdup(description ? description : "");
	return info;
}

void xmms_ctrl_plugin_info_free(gpointer data)
{
	XmmsCtrlPluginInfo *info = data;

	if (!info)
		return;
	g_free(info->description);
	g_free(info);
}

gboolean xmms_ctrl_server_handles(guint16 command)
{
	return command >= CMD_PLUGIN_LIST && command <= CMD_CLIENT_UNREGISTER;
}

gboolean xmms_ctrl_registration_command(guint16 command)
{
	return command == CMD_CLIENT_REGISTER ||
	       command == CMD_CLIENT_UNREGISTER;
}

static GByteArray *status_payload(gboolean ok)
{
	XmmsCtrlStatus status = { ok ? 1 : 0, 0 };
	GByteArray *reply = g_byte_array_new();

	g_byte_array_append(reply, (const guint8 *) &status, sizeof (status));
	return reply;
}

static gboolean read_fixed(gconstpointer data, guint32 length, gpointer out,
			   gsize size)
{
	if (!data || length < size)
		return FALSE;
	memcpy(out, data, size);
	return TRUE;
}

static const gchar *next_string(gconstpointer data, guint32 length,
				guint32 *offset)
{
	const gchar *start;
	const gchar *nul;
	guint32 left;

	if (!data || *offset >= length)
		return NULL;
	start = (const gchar *) data + *offset;
	left = length - *offset;
	nul = memchr(start, '\0', left);
	if (!nul)
		return NULL;
	*offset += (guint32) (nul - start) + 1;
	return start;
}

static GByteArray *config_value_payload(gboolean found, const gchar *value)
{
	GByteArray *payload = g_byte_array_new();
	XmmsCtrlConfigReply reply = { found ? 1 : 0, 0 };

	g_byte_array_append(payload, (const guint8 *) &reply, sizeof (reply));
	if (found && value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	return payload;
}

static GByteArray *handle_plugin_list(const XmmsCtrlBackend *backend,
				      gconstpointer data, guint32 length)
{
	XmmsCtrlCategoryRequest request;
	GByteArray *payload = g_byte_array_new();
	GPtrArray *plugins = NULL;
	guint32 count = 0;
	guint32 i;

	if (backend && backend->list_plugins &&
	    read_fixed(data, length, &request, sizeof (request)))
	{
		plugins = backend->list_plugins(backend->user_data,
						request.category);
		if (plugins)
			count = plugins->len;
	}

	g_byte_array_append(payload, (const guint8 *) &count, sizeof (count));
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginInfo *info = g_ptr_array_index(plugins, i);
		XmmsCtrlPluginEntry entry;
		gsize description_length = strlen(info->description) + 1;

		if (description_length > G_MAXUINT16)
			description_length = G_MAXUINT16;
		entry.index = info->index;
		entry.category = info->category;
		entry.flags = info->flags;
		entry.description_length = (guint16) description_length;
		g_byte_array_append(payload, (const guint8 *) &entry,
				    sizeof (entry));
		g_byte_array_append(payload, (const guint8 *) info->description,
				    entry.description_length);
	}
	if (plugins)
		g_ptr_array_unref(plugins);
	return payload;
}

static GByteArray *handle_config_get(const XmmsCtrlBackend *backend,
				     gconstpointer data, guint32 length)
{
	const gchar *section;
	const gchar *key;
	gchar *value = NULL;
	gboolean found = FALSE;
	guint32 offset = 0;
	GByteArray *reply;

	if (!backend || !backend->config_get)
		return config_value_payload(FALSE, NULL);
	section = next_string(data, length, &offset);
	key = section ? next_string(data, length, &offset) : NULL;
	if (!section || !key || offset != length)
		return config_value_payload(FALSE, NULL);
	found = backend->config_get(backend->user_data, section, key, &value) &&
		value != NULL;
	if (!found)
	{
		g_free(value);
		value = NULL;
	}
	reply = config_value_payload(found, value);
	g_free(value);
	return reply;
}

static GByteArray *handle_config_set(const XmmsCtrlBackend *backend,
				     gconstpointer data, guint32 length)
{
	const gchar *section;
	const gchar *key;
	const gchar *value;
	guint32 offset = 0;
	gboolean ok = FALSE;

	if (backend && backend->config_set)
	{
		section = next_string(data, length, &offset);
		key = section ? next_string(data, length, &offset) : NULL;
		value = key ? next_string(data, length, &offset) : NULL;
		if (section && key && value && offset == length)
			ok = backend->config_set(backend->user_data, section,
						 key, value);
	}
	return status_payload(ok);
}

static GByteArray *handle_plugin_state(const XmmsCtrlBackend *backend,
				       gconstpointer data, guint32 length)
{
	XmmsCtrlPluginState state;
	gboolean ok = FALSE;

	if (backend && backend->set_plugin_enabled &&
	    read_fixed(data, length, &state, sizeof (state)))
		ok = backend->set_plugin_enabled(backend->user_data,
						 state.category,
						 state.index,
						 state.enabled != 0);
	return status_payload(ok);
}

static GByteArray *handle_plugin_ref(const XmmsCtrlBackend *backend,
				     gconstpointer data, guint32 length,
				     gboolean configure)
{
	XmmsCtrlPluginRef ref;
	gboolean ok = FALSE;
	const gchar *stage = configure ? "plugin.configure" : "plugin.about";

	XMMS_WORK_TRACE_CALLBACK(stage);
	if (backend && read_fixed(data, length, &ref, sizeof (ref)))
	{
		if (configure && backend->plugin_configure)
			ok = backend->plugin_configure(backend->user_data,
						       ref.category,
						       ref.index);
		else if (!configure && backend->plugin_about)
			ok = backend->plugin_about(backend->user_data,
						   ref.category, ref.index);
	}
	return status_payload(ok);
}

static GByteArray *handle_output_select(const XmmsCtrlBackend *backend,
					gconstpointer data, guint32 length)
{
	XmmsCtrlOutputSelect select;
	gboolean ok = FALSE;

	if (backend && backend->select_output &&
	    read_fixed(data, length, &select, sizeof (select)))
		ok = backend->select_output(backend->user_data, select.index);
	return status_payload(ok);
}

static GByteArray *handle_vis_frame(const XmmsCtrlBackend *backend,
				    gconstpointer data, guint32 length)
{
	XmmsCtrlVisRequest request;
	XmmsCtrlVisTitleFrame reply = { 0 };
	GByteArray *payload = g_byte_array_new();

	if (!read_fixed(data, length, &request, sizeof (request)))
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

static XmmsCtrlServeResult handle_registration(XmmsCtrlRegistry *registry,
					       gint fd,
					       gconstpointer data,
					       guint32 length,
					       gboolean register_client,
					       GByteArray **reply)
{
	const gchar *identity;
	guint32 offset = 0;
	gboolean accepted = FALSE;

	identity = next_string(data, length, &offset);
	if (identity && offset == length)
	{
		if (register_client)
			accepted = xmms_ctrl_registry_register(registry, fd, identity);
		else
			accepted = xmms_ctrl_registry_unregister(registry, fd, identity);
	}
	*reply = status_payload(accepted);
	if (register_client && accepted)
		return XMMS_CTRL_SERVE_KEEP_OPEN;
	return XMMS_CTRL_SERVE_CLOSE;
}

XmmsCtrlServeResult xmms_ctrl_process_packet(const XmmsCtrlBackend *backend,
					     XmmsCtrlRegistry *registry,
					     gint fd, guint16 command,
					     gconstpointer data,
					     guint32 length,
					     GByteArray **reply)
{
	*reply = NULL;
	switch (command)
	{
	case CMD_PLUGIN_LIST:
		*reply = handle_plugin_list(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_SET_ENABLED:
		*reply = handle_plugin_state(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_CONFIGURE:
		*reply = handle_plugin_ref(backend, data, length, TRUE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_ABOUT:
		*reply = handle_plugin_ref(backend, data, length, FALSE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_OUTPUT_SELECT:
		*reply = handle_output_select(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CONFIG_GET:
		*reply = handle_config_get(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CONFIG_SET:
		*reply = handle_config_set(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_VIS_FRAME:
		*reply = handle_vis_frame(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CLIENT_REGISTER:
		return handle_registration(registry, fd, data, length, TRUE, reply);
	case CMD_CLIENT_UNREGISTER:
		return handle_registration(registry, fd, data, length, FALSE, reply);
	default:
		return XMMS_CTRL_SERVE_ERROR;
	}
}

XmmsCtrlServeResult xmms_ctrl_handle_packet(const XmmsCtrlBackend *backend,
					    XmmsCtrlRegistry *registry,
					    gint fd, guint16 command,
					    gconstpointer data,
					    guint32 length)
{
	GByteArray *reply = NULL;
	XmmsCtrlServeResult result;

	result = xmms_ctrl_process_packet(backend, registry, fd, command, data,
					  length, &reply);
	if (reply)
	{
		gboolean sent = xmms_ctrl_send_reply(fd, reply->data, reply->len);

		g_byte_array_free(reply, TRUE);
		if (!sent && !xmms_ctrl_registration_command(command))
			result = XMMS_CTRL_SERVE_ERROR;
	}
	return result;
}

XmmsCtrlServeResult xmms_ctrl_serve_one_timeout(const XmmsCtrlBackend *backend,
						XmmsCtrlRegistry *registry,
						gint fd, gint timeout_ms)
{
	ClientPktHeader hdr;
	gpointer data = NULL;
	XmmsCtrlServeResult result;

	if (!xmms_ctrl_recv_request_timeout(fd, &hdr, &data, timeout_ms))
		return XMMS_CTRL_SERVE_ERROR;
	result = xmms_ctrl_handle_packet(backend, registry, fd, hdr.command,
					 data, hdr.data_length);
	g_free(data);
	return result;
}
