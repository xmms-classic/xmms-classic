#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include "control_registry.h"

struct XmmsCtrlRegistry
{
	GHashTable *by_identity;
	GMutex lock;
};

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
gboolean xmms_ctrl_registry_register(XmmsCtrlRegistry *registry, gint fd,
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

gboolean xmms_ctrl_registry_unregister(XmmsCtrlRegistry *registry, gint fd,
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

