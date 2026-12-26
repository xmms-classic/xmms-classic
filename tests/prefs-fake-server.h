/*  Fake control server for in-process Preferences tests. */
#ifndef PREFS_FAKE_SERVER_H
#define PREFS_FAKE_SERVER_H

#include <glib.h>

#define PREFS_FAKE_PLUGIN_ENABLED (1 << 0)
#define PREFS_FAKE_PLUGIN_SELECTED (1 << 1)
#define PREFS_FAKE_PLUGIN_CONFIGURABLE (1 << 2)
#define PREFS_FAKE_PLUGIN_ABOUTABLE (1 << 3)

typedef struct
{
	gint listen_fd;
	gint hold_fd;
	gchar *path;
	gboolean stop;
	gboolean refuse_sets;
	gint register_calls;
	gint list_calls;
	gint config_get_calls;
	gint config_set_calls;
	gint config_changed_sets;
	GHashTable *values;
	pthread_t thread;
	GMutex lock;
}
PrefsFakeServer;

void prefs_fake_server_start(PrefsFakeServer *fake, gint session);
void prefs_fake_server_stop(PrefsFakeServer *fake);
void prefs_fake_server_release_client(PrefsFakeServer *fake);
void prefs_fake_server_seed(PrefsFakeServer *fake);

#endif
