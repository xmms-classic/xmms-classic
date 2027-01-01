#include "notify.h"

#include <gmodule.h>

#define FFAUDIO_LEGACY_WAIT_US 10000

static GMutex notify_lock;
static GCond notify_cond;
static guint64 notify_sequence;
static gboolean notify_active;
static OutputPlugin *notify_plugin;
static const XmmsOutputNotifyV1 *notify_extension;

static void notify_callback(gpointer data)
{
	(void) data;
	g_mutex_lock(&notify_lock);
	notify_sequence++;
	g_cond_broadcast(&notify_cond);
	g_mutex_unlock(&notify_lock);
}

static const XmmsOutputNotifyV1 *notify_lookup(OutputPlugin *out)
{
	gpointer symbol = NULL;
	XmmsGetOutputNotifyV1Func get_extension;
	const XmmsOutputNotifyV1 *ext;

	if (!out || !out->handle)
		return NULL;
	if (!g_module_symbol(out->handle, "get_oplugin_notify_v1", &symbol) ||
	    !symbol)
		return NULL;
	get_extension = (XmmsGetOutputNotifyV1Func) symbol;
	ext = get_extension(out);
	if (!ext || ext->magic != XMMS_OUTPUT_NOTIFY_V1_MAGIC ||
	    ext->version != XMMS_OUTPUT_NOTIFY_V1_VERSION ||
	    ext->struct_size != sizeof (*ext) || ext->plugin != out ||
	    !ext->register_wait || !ext->unregister_wait)
		return NULL;
	return ext;
}

void ffaudio_notify_register(OutputPlugin *out)
{
	const XmmsOutputNotifyV1 *ext = notify_lookup(out);
	gboolean registered = FALSE;

	if (ext)
		registered = ext->register_wait(out, notify_callback, NULL);
	g_mutex_lock(&notify_lock);
	notify_extension = registered ? ext : NULL;
	notify_plugin = registered ? out : NULL;
	notify_active = registered;
	notify_sequence++;
	g_cond_broadcast(&notify_cond);
	g_mutex_unlock(&notify_lock);
}

void ffaudio_notify_unregister(OutputPlugin *out)
{
	const XmmsOutputNotifyV1 *ext;
	gboolean active;

	g_mutex_lock(&notify_lock);
	ext = notify_extension;
	active = notify_active && notify_plugin == out;
	notify_extension = NULL;
	notify_plugin = NULL;
	notify_active = FALSE;
	notify_sequence++;
	g_cond_broadcast(&notify_cond);
	g_mutex_unlock(&notify_lock);
	if (active && ext && ext->unregister_wait)
		ext->unregister_wait(out, notify_callback, NULL);
}

void ffaudio_notify_signal(void)
{
	g_mutex_lock(&notify_lock);
	notify_sequence++;
	g_cond_broadcast(&notify_cond);
	g_mutex_unlock(&notify_lock);
}

int ffaudio_notify_wait_space(OutputPlugin *out, int stride, GMutex *lock,
			      GCond *changed)
{
	gboolean notify;
	guint64 sequence;
	int space;

	g_mutex_lock(&notify_lock);
	notify = notify_active;
	sequence = notify_sequence;
	g_mutex_unlock(&notify_lock);
	space = out->buffer_free();
	if (space >= stride)
		return space;
	if (!notify)
	{
		g_cond_wait_until(changed, lock,
				  g_get_monotonic_time() +
				  FFAUDIO_LEGACY_WAIT_US);
		return -1;
	}
	g_mutex_unlock(lock);
	g_mutex_lock(&notify_lock);
	if (notify_active && notify_sequence == sequence)
		g_cond_wait(&notify_cond, &notify_lock);
	g_mutex_unlock(&notify_lock);
	g_mutex_lock(lock);
	return -1;
}
