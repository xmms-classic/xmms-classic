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

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "control_server.h"

struct XmmsCtrlRegistry
{
	GHashTable *by_identity;
	GMutex lock;
};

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

static gint registry_fd(gpointer value)
{
	return GPOINTER_TO_INT(value) - 1;
}

XmmsCtrlRegistry *xmms_ctrl_registry_new(void)
{
	XmmsCtrlRegistry *registry = g_new0(XmmsCtrlRegistry, 1);

	registry->by_identity = g_hash_table_new_full(g_str_hash, g_str_equal,
						      g_free, NULL);
	g_mutex_init(&registry->lock);
	return registry;
}

static void registry_close_all(gpointer key, gpointer value, gpointer data)
{
	(void) key;
	(void) data;
	close(registry_fd(value));
}

void xmms_ctrl_registry_free(XmmsCtrlRegistry *registry)
{
	if (!registry)
		return;
	g_mutex_lock(&registry->lock);
	g_hash_table_foreach(registry->by_identity, registry_close_all, NULL);
	g_hash_table_destroy(registry->by_identity);
	g_mutex_unlock(&registry->lock);
	g_mutex_clear(&registry->lock);
	g_free(registry);
}

gboolean xmms_ctrl_registry_holds(XmmsCtrlRegistry *registry,
				  const gchar *identity)
{
	gboolean held;

	if (!registry || !identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	held = g_hash_table_contains(registry->by_identity, identity);
	g_mutex_unlock(&registry->lock);
	return held;
}

gboolean xmms_ctrl_registry_signal(XmmsCtrlRegistry *registry,
				   const gchar *identity, gint signo)
{
	gpointer value;
	struct ucred cred;
	socklen_t len = sizeof (cred);
	gboolean sent;
	if (!registry || !identity) return FALSE;
	g_mutex_lock(&registry->lock);
	value = g_hash_table_lookup(registry->by_identity, identity);
	sent = value && getsockopt(registry_fd(value), SOL_SOCKET,
				   SO_PEERCRED, &cred, &len) == 0 &&
	       cred.pid > 0 && kill(cred.pid, signo) == 0;
	g_mutex_unlock(&registry->lock);
	return sent;
}
static gboolean registry_register(XmmsCtrlRegistry *registry, gint fd,
				  const gchar *identity)
{
	gboolean accepted = FALSE;

	if (!registry || !identity || !*identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	if (!g_hash_table_contains(registry->by_identity, identity))
	{
		g_hash_table_insert(registry->by_identity, g_strdup(identity),
				    GINT_TO_POINTER(fd + 1));
		accepted = TRUE;
	}
	g_mutex_unlock(&registry->lock);
	return accepted;
}

static gboolean registry_unregister(XmmsCtrlRegistry *registry, gint fd,
				    const gchar *identity)
{
	gpointer value;
	gboolean removed = FALSE;

	if (!registry || !identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	value = g_hash_table_lookup(registry->by_identity, identity);
	if (value)
	{
		g_hash_table_remove(registry->by_identity, identity);
		removed = TRUE;
	}
	g_mutex_unlock(&registry->lock);
	if (value && registry_fd(value) != fd)
		close(registry_fd(value));
	return removed;
}

static gboolean registry_fd_alive(gint fd)
{
	gchar byte;
	ssize_t got;

	got = recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT);
	if (got == 0)
		return FALSE;
	/* Registration connections must stay idle. */
	if (got > 0)
		return FALSE;
	return !(errno == EBADF || errno == ECONNRESET || errno == ENOTCONN);
}

void xmms_ctrl_registry_reap(XmmsCtrlRegistry *registry)
{
	GHashTableIter iter;
	gpointer key, value;

	if (!registry)
		return;
	g_mutex_lock(&registry->lock);
	g_hash_table_iter_init(&iter, registry->by_identity);
	while (g_hash_table_iter_next(&iter, &key, &value))
	{
		if (!registry_fd_alive(registry_fd(value)))
		{
			close(registry_fd(value));
			g_hash_table_iter_remove(&iter);
		}
	}
	g_mutex_unlock(&registry->lock);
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

static gboolean send_status(gint fd, gboolean ok)
{
	XmmsCtrlStatus status = { ok ? 1 : 0, 0 };

	return xmms_ctrl_send_reply(fd, &status, sizeof (status));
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

static gboolean send_config_value(gint fd, gboolean found, const gchar *value)
{
	GByteArray *payload = g_byte_array_new();
	XmmsCtrlConfigReply reply = { found ? 1 : 0, 0 };
	gboolean sent;

	g_byte_array_append(payload, (const guint8 *) &reply, sizeof (reply));
	if (found && value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	sent = xmms_ctrl_send_reply(fd, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
	return sent;
}

static gboolean handle_plugin_list(const XmmsCtrlBackend *backend, gint fd,
				   gconstpointer data, guint32 length)
{
	XmmsCtrlCategoryRequest request;
	GByteArray *payload;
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

	payload = g_byte_array_new();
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
	if (!xmms_ctrl_send_reply(fd, payload->data, payload->len))
	{
		g_byte_array_free(payload, TRUE);
		return FALSE;
	}
	g_byte_array_free(payload, TRUE);
	return TRUE;
}

static gboolean handle_config_get(const XmmsCtrlBackend *backend, gint fd,
				  gconstpointer data, guint32 length)
{
	const gchar *section;
	const gchar *key;
	gchar *value = NULL;
	gboolean found = FALSE;
	guint32 offset = 0;

	if (!backend || !backend->config_get)
		return send_config_value(fd, FALSE, NULL);
	section = next_string(data, length, &offset);
	key = section ? next_string(data, length, &offset) : NULL;
	if (!section || !key || offset != length)
		return send_config_value(fd, FALSE, NULL);
	found = backend->config_get(backend->user_data, section, key, &value) &&
		value != NULL;
	if (!found)
	{
		g_free(value);
		value = NULL;
	}
	{
		gboolean sent = send_config_value(fd, found, value);

		g_free(value);
		return sent;
	}
}

static gboolean handle_config_set(const XmmsCtrlBackend *backend, gint fd,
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
	return send_status(fd, ok);
}

static gboolean handle_plugin_state(const XmmsCtrlBackend *backend, gint fd,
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
	return send_status(fd, ok);
}

static gboolean handle_plugin_ref(const XmmsCtrlBackend *backend, gint fd,
				  gconstpointer data, guint32 length,
				  gboolean configure)
{
	XmmsCtrlPluginRef ref;
	gboolean ok = FALSE;

	if (backend && read_fixed(data, length, &ref, sizeof (ref)))
	{
		if (configure && backend->plugin_configure)
			ok = backend->plugin_configure(backend->user_data,
							ref.category, ref.index);
		else if (!configure && backend->plugin_about)
			ok = backend->plugin_about(backend->user_data,
						   ref.category, ref.index);
	}
	return send_status(fd, ok);
}

static gboolean handle_output_select(const XmmsCtrlBackend *backend, gint fd,
				     gconstpointer data, guint32 length)
{
	XmmsCtrlOutputSelect select;
	gboolean ok = FALSE;

	if (backend && backend->select_output &&
	    read_fixed(data, length, &select, sizeof (select)))
		ok = backend->select_output(backend->user_data, select.index);
	return send_status(fd, ok);
}

static gboolean handle_vis_frame(const XmmsCtrlBackend *backend, gint fd,
				 gconstpointer data, guint32 length)
{
	XmmsCtrlVisRequest request;
	XmmsCtrlVisTitleFrame reply = { 0 };

	if (!read_fixed(data, length, &request, sizeof (request)))
		return xmms_ctrl_send_reply(fd, &reply.frame, sizeof (reply.frame));
	reply.frame.wants = request.wants;
	reply.frame.pcm_channels = request.pcm_channels;
	reply.frame.freq_channels = request.freq_channels;
	if (backend && backend->vis_frame)
		backend->vis_frame(backend->user_data, &request, &reply.frame);
	if (request.title_revision && backend && backend->vis_title)
		reply.title_revision = backend->vis_title(request.title_revision,
							 reply.title, sizeof (reply.title));
	if (reply.title_revision && reply.title_revision != request.title_revision)
		return xmms_ctrl_send_reply(fd, &reply, sizeof (reply));
	return xmms_ctrl_send_reply(fd, &reply.frame, sizeof (reply.frame));
}

static XmmsCtrlServeResult handle_registration(XmmsCtrlRegistry *registry,
					       gint fd,
					       gconstpointer data,
					       guint32 length,
					       gboolean register_client)
{
	const gchar *identity;
	guint32 offset = 0;
	gboolean accepted = FALSE;

	identity = next_string(data, length, &offset);
	if (identity && offset == length)
	{
		if (register_client)
			accepted = registry_register(registry, fd, identity);
		else
			accepted = registry_unregister(registry, fd, identity);
	}
	send_status(fd, accepted);
	if (register_client && accepted)
		return XMMS_CTRL_SERVE_KEEP_OPEN;
	return XMMS_CTRL_SERVE_CLOSE;
}

XmmsCtrlServeResult xmms_ctrl_handle_packet(const XmmsCtrlBackend *backend,
					    XmmsCtrlRegistry *registry,
					    gint fd, guint16 command,
					    gconstpointer data,
					    guint32 length)
{
	gboolean ok = FALSE;

	switch (command)
	{
	case CMD_PLUGIN_LIST:
		ok = handle_plugin_list(backend, fd, data, length);
		break;
	case CMD_PLUGIN_SET_ENABLED:
		ok = handle_plugin_state(backend, fd, data, length);
		break;
	case CMD_PLUGIN_CONFIGURE:
		ok = handle_plugin_ref(backend, fd, data, length, TRUE);
		break;
	case CMD_PLUGIN_ABOUT:
		ok = handle_plugin_ref(backend, fd, data, length, FALSE);
		break;
	case CMD_OUTPUT_SELECT:
		ok = handle_output_select(backend, fd, data, length);
		break;
	case CMD_CONFIG_GET:
		ok = handle_config_get(backend, fd, data, length);
		break;
	case CMD_CONFIG_SET:
		ok = handle_config_set(backend, fd, data, length);
		break;
	case CMD_VIS_FRAME:
		ok = handle_vis_frame(backend, fd, data, length);
		break;
	case CMD_CLIENT_REGISTER:
		return handle_registration(registry, fd, data, length, TRUE);
	case CMD_CLIENT_UNREGISTER:
		return handle_registration(registry, fd, data, length, FALSE);
	default:
		return XMMS_CTRL_SERVE_ERROR;
	}

	return ok ? XMMS_CTRL_SERVE_CLOSE : XMMS_CTRL_SERVE_ERROR;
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
