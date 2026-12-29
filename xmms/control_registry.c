#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include "control_registry.h"

typedef struct
{
	gint fd;
	guint32 capabilities;
}
RegistryClient;

typedef struct
{
	gint fd;
	guint32 capabilities;
	gchar *identity;
}
PendingClient;

static void pending_client_free(gpointer data)
{
	PendingClient *client = data;

	if (!client)
		return;
	g_free(client->identity);
	g_free(client);
}

struct XmmsCtrlRegistry
{
	GHashTable *by_identity;
	GHashTable *pending;
	GMutex lock;
	XmmsCtrlOutbox *outbox;
};

XmmsCtrlRegistry *xmms_ctrl_registry_new(void)
{
	XmmsCtrlRegistry *registry = g_new0(XmmsCtrlRegistry, 1);

	registry->by_identity = g_hash_table_new_full(g_str_hash, g_str_equal,
						      g_free, g_free);
	registry->pending = g_hash_table_new_full(g_direct_hash,
						  g_direct_equal, NULL,
						  pending_client_free);
	g_mutex_init(&registry->lock);
	return registry;
}

static void registry_discard_outbox(XmmsCtrlRegistry *registry, gint fd)
{
	if (registry->outbox)
		xmms_ctrl_outbox_discard_fd(registry->outbox, fd);
}

void xmms_ctrl_registry_set_outbox(XmmsCtrlRegistry *registry,
				   XmmsCtrlOutbox *outbox)
{
	if (!registry)
		return;
	g_mutex_lock(&registry->lock);
	registry->outbox = outbox;
	g_mutex_unlock(&registry->lock);
}

static void registry_close_all(gpointer key, gpointer value, gpointer data)
{
	XmmsCtrlRegistry *registry = data;
	RegistryClient *client = value;

	(void) key;
	registry_discard_outbox(registry, client->fd);
	close(client->fd);
}

static void registry_close_pending(gpointer key, gpointer value, gpointer data)
{
	XmmsCtrlRegistry *registry = data;
	PendingClient *client = value;

	(void) key;
	registry_discard_outbox(registry, client->fd);
	close(client->fd);
}

void xmms_ctrl_registry_free(XmmsCtrlRegistry *registry)
{
	if (!registry)
		return;
	g_mutex_lock(&registry->lock);
	g_hash_table_foreach(registry->by_identity, registry_close_all,
			     registry);
	g_hash_table_foreach(registry->pending, registry_close_pending,
			     registry);
	g_hash_table_destroy(registry->by_identity);
	g_hash_table_destroy(registry->pending);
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

gboolean xmms_ctrl_registry_capabilities(XmmsCtrlRegistry *registry,
					 const gchar *identity,
					 guint32 *capabilities)
{
	RegistryClient *client;

	if (!registry || !identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	client = g_hash_table_lookup(registry->by_identity, identity);
	if (client && capabilities)
		*capabilities = client->capabilities;
	g_mutex_unlock(&registry->lock);
	return client != NULL;
}

gboolean xmms_ctrl_registry_signal(XmmsCtrlRegistry *registry,
				   const gchar *identity, gint signo)
{
	RegistryClient *client;
	struct ucred cred;
	socklen_t len = sizeof (cred);
	gboolean sent;

	if (!registry || !identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	client = g_hash_table_lookup(registry->by_identity, identity);
	sent = client &&
	       getsockopt(client->fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) == 0 &&
	       cred.pid > 0 && kill(cred.pid, signo) == 0;
	g_mutex_unlock(&registry->lock);
	return sent;
}

static gboolean registry_deliver_locked(XmmsCtrlRegistry *registry,
					RegistryClient *client,
					const void *frame, gsize length)
{
	if (registry->outbox)
		return xmms_ctrl_outbox_queue_frame(registry->outbox, client->fd,
						    frame, length, TRUE);
	{
		ssize_t sent = send(client->fd, frame, length,
				    MSG_DONTWAIT | MSG_NOSIGNAL);

		return sent == (ssize_t) length;
	}
}

gboolean xmms_ctrl_registry_send(XmmsCtrlRegistry *registry,
				 const gchar *identity,
				 guint32 required_capabilities,
				 const void *frame, gsize length)
{
	RegistryClient *client;
	gboolean sent = FALSE;

	if (!registry || !identity || !frame || length == 0)
		return FALSE;
	g_mutex_lock(&registry->lock);
	client = g_hash_table_lookup(registry->by_identity, identity);
	if (client &&
	    (client->capabilities & required_capabilities) ==
		    required_capabilities)
		sent = registry_deliver_locked(registry, client, frame, length);
	g_mutex_unlock(&registry->lock);
	return sent;
}

gboolean xmms_ctrl_registry_send_event(XmmsCtrlRegistry *registry,
				       const gchar *identity, guint32 command,
				       const void *payload, guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, command, length
	};
	GByteArray *frame = NULL;
	gboolean sent;

	if (!xmms_ctrl_v2_frame_encode(&header, payload, length, &frame))
		return FALSE;
	sent = xmms_ctrl_registry_send(registry, identity,
				       XMMS_CTRL_CLIENT_CAP_INBAND,
				       frame->data, frame->len);
	g_byte_array_free(frame, TRUE);
	return sent;
}

gboolean xmms_ctrl_registry_show_client(XmmsCtrlRegistry *registry,
					gconstpointer data, guint32 length)
{
	guint32 offset = 0;
	const gchar *identity = xmms_ctrl_next_string(data, length, &offset);
	const gchar *page = identity ?
		xmms_ctrl_next_string(data, length, &offset) : NULL;

	return identity && page && offset == length &&
	       xmms_ctrl_registry_send_event(registry, identity,
			CMD_CLIENT_PRESENT, page, (guint32) strlen(page) + 1);
}

guint xmms_ctrl_registry_broadcast(XmmsCtrlRegistry *registry,
				   guint32 required_capabilities,
				   const void *frame, gsize length)
{
	GHashTableIter iter;
	gpointer value;
	guint sent = 0;

	if (!registry || !frame || length == 0)
		return 0;
	g_mutex_lock(&registry->lock);
	g_hash_table_iter_init(&iter, registry->by_identity);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		RegistryClient *client = value;

		if ((client->capabilities & required_capabilities) ==
			    required_capabilities &&
		    registry_deliver_locked(registry, client, frame, length))
			sent++;
	}
	g_mutex_unlock(&registry->lock);
	return sent;
}

static gboolean identity_pending_locked(XmmsCtrlRegistry *registry,
					const gchar *identity)
{
	GHashTableIter iter;
	gpointer value;

	g_hash_table_iter_init(&iter, registry->pending);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		PendingClient *client = value;

		if (!strcmp(client->identity, identity))
			return TRUE;
	}
	return FALSE;
}

gboolean xmms_ctrl_registry_register_capabilities(XmmsCtrlRegistry *registry,
						  gint fd,
						  const gchar *identity,
						  guint32 capabilities)
{
	gboolean accepted = FALSE;

	if (!registry || !identity || !*identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	if (!g_hash_table_contains(registry->by_identity, identity) &&
	    !identity_pending_locked(registry, identity))
	{
		RegistryClient *client = g_new0(RegistryClient, 1);

		client->fd = fd;
		client->capabilities = capabilities;
		g_hash_table_insert(registry->by_identity, g_strdup(identity),
				    client);
		accepted = TRUE;
	}
	g_mutex_unlock(&registry->lock);
	return accepted;
}

gboolean xmms_ctrl_registry_register_deferred(XmmsCtrlRegistry *registry,
					      gint fd,
					      const gchar *identity,
					      guint32 capabilities)
{
	gboolean accepted = FALSE;

	if (!registry || !identity || !*identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	if (!g_hash_table_contains(registry->by_identity, identity) &&
	    !identity_pending_locked(registry, identity))
	{
		PendingClient *client = g_new0(PendingClient, 1);

		client->fd = fd;
		client->capabilities = capabilities;
		client->identity = g_strdup(identity);
		g_hash_table_replace(registry->pending,
				     GINT_TO_POINTER(fd), client);
		accepted = TRUE;
	}
	g_mutex_unlock(&registry->lock);
	return accepted;
}

static void publish_locked(XmmsCtrlRegistry *registry, gint fd)
{
	PendingClient *pending = g_hash_table_lookup(registry->pending,
						     GINT_TO_POINTER(fd));

	if (!pending)
		return;
	if (!g_hash_table_contains(registry->by_identity, pending->identity))
	{
		RegistryClient *client = g_new0(RegistryClient, 1);

		client->fd = pending->fd;
		client->capabilities = pending->capabilities;
		g_hash_table_insert(registry->by_identity, pending->identity,
				    client);
		pending->identity = NULL;
	}
	g_hash_table_remove(registry->pending, GINT_TO_POINTER(fd));
}

void xmms_ctrl_registry_publish(XmmsCtrlRegistry *registry, gint fd)
{
	if (!registry)
		return;
	g_mutex_lock(&registry->lock);
	publish_locked(registry, fd);
	g_mutex_unlock(&registry->lock);
}

gboolean xmms_ctrl_registry_publish_and_reply(XmmsCtrlRegistry *registry,
					      gint fd, const void *data,
					      guint32 length)
{
	gboolean sent;

	if (!registry)
		return xmms_ctrl_send_reply(fd, data, length);
	g_mutex_lock(&registry->lock);
	publish_locked(registry, fd);
	sent = xmms_ctrl_send_reply(fd, data, length);
	g_mutex_unlock(&registry->lock);
	return sent;
}

gboolean xmms_ctrl_registry_register(XmmsCtrlRegistry *registry, gint fd,
				     const gchar *identity)
{
	return xmms_ctrl_registry_register_capabilities(registry, fd, identity,
							 0);
}

gboolean xmms_ctrl_registry_unregister(XmmsCtrlRegistry *registry, gint fd,
				       const gchar *identity)
{
	RegistryClient *client;
	gboolean removed = FALSE;
	gint client_fd = -1;

	if (!registry || !identity)
		return FALSE;
	g_mutex_lock(&registry->lock);
	client = g_hash_table_lookup(registry->by_identity, identity);
	if (client)
	{
		client_fd = client->fd;
		g_hash_table_remove(registry->by_identity, identity);
		removed = TRUE;
	}
	g_mutex_unlock(&registry->lock);
	if (removed && client_fd != fd)
	{
		registry_discard_outbox(registry, client_fd);
		close(client_fd);
	}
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
		RegistryClient *client = value;

		if (!registry_fd_alive(client->fd))
		{
			registry_discard_outbox(registry, client->fd);
			close(client->fd);
			g_hash_table_iter_remove(&iter);
		}
	}
	g_hash_table_iter_init(&iter, registry->pending);
	while (g_hash_table_iter_next(&iter, &key, &value))
	{
		PendingClient *client = value;

		if (!registry_fd_alive(client->fd))
		{
			registry_discard_outbox(registry, client->fd);
			close(client->fd);
			g_hash_table_iter_remove(&iter);
		}
	}
	g_mutex_unlock(&registry->lock);
}
