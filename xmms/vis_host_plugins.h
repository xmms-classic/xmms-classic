/*  XMMS - Cross-platform multimedia player
 *
 *  One installed vis host plugin: a vis client module the core found
 *  in the plugin directories and accepted through the shared
 *  descriptor rules. The core never runs the module; the vis client
 *  host does. The registry scans the plugin directories in the
 *  established order (user home, development root, legacy build tree,
 *  install prefix) and lists them sorted by description, skipping
 *  invalid modules without stopping the scan.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_VIS_HOST_PLUGINS_H
#define XMMS_VIS_HOST_PLUGINS_H

#include <glib.h>

typedef struct
{
	gchar *path;
	gchar *description;
	gboolean configurable;
	gboolean aboutable;
}
VisHostPluginEntry;

void vis_host_plugins_scan(void);

/* The registry, sorted by description. Owned by the registry. */
GList *vis_host_plugins_list(void);
VisHostPluginEntry *vis_host_plugins_find_identity(const gchar *identity);

#endif
