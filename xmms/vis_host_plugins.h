#ifndef XMMS_VIS_HOST_PLUGINS_H
#define XMMS_VIS_HOST_PLUGINS_H

#include <glib.h>

/* One installed vis host plugin: a vis client module the core found in
 * the plugin directories and accepted through the shared descriptor
 * rules. The core never runs the module; the vis client host does. */
typedef struct
{
	gchar *path;
	gchar *description;
}
VisHostPluginEntry;

/* Scan the vis client plugin directories in the established plugin
 * scan order (user home, build tree, install prefix) and rebuild the
 * registry. Entries are sorted by description; invalid modules are
 * skipped without stopping the scan. */
void vis_host_plugins_scan(void);

/* The registry, sorted by description. Owned by the registry. */
GList *vis_host_plugins_list(void);

void vis_host_plugins_shutdown(void);

#endif
