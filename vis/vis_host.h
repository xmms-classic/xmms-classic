#ifndef VIS_HOST_H
#define VIS_HOST_H

#include <glib.h>

#include "libxmms/visclient.h"

typedef struct VisHostPlugin VisHostPlugin;

VisHostPlugin *vis_host_plugin_open(const gchar *path, GError **error);
void vis_host_plugin_close(VisHostPlugin *plugin);
const XmmsVisClient *vis_host_plugin_info(VisHostPlugin *plugin);

gboolean vis_host_plugin_init(VisHostPlugin *plugin, XmmsVisClientHost *host);
void vis_host_plugin_cleanup(VisHostPlugin *plugin);
void vis_host_plugin_render(VisHostPlugin *plugin,
			    const XmmsVisClientFrame *frame);
gboolean vis_host_plugin_has_gl_render(VisHostPlugin *plugin);
void vis_host_plugin_render_gl(VisHostPlugin *plugin,
			       const XmmsVisClientFrame *frame);

#endif
