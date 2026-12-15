#include "vis_host.h"

#include <gmodule.h>

#include "libxmms/ctrlproto.h"

/* The wire frame and the client ABI describe the same data model. */
G_STATIC_ASSERT(XMMS_CTRL_VIS_PCM_SAMPLES == XMMS_VIS_CLIENT_PCM_SAMPLES);
G_STATIC_ASSERT(XMMS_CTRL_VIS_FREQ_BINS == XMMS_VIS_CLIENT_FREQ_BINS);
G_STATIC_ASSERT(XMMS_CTRL_VIS_WANT_PCM == XMMS_VIS_CLIENT_WANT_PCM);
G_STATIC_ASSERT(XMMS_CTRL_VIS_WANT_FREQ == XMMS_VIS_CLIENT_WANT_FREQ);
G_STATIC_ASSERT(XMMS_CTRL_VIS_FRAME_VALID == XMMS_VIS_CLIENT_FRAME_VALID);

struct VisHostPlugin
{
	GModule *module;
	const XmmsVisClient *info;
	gboolean initialized;
};

VisHostPlugin *vis_host_plugin_open(const gchar *path, GError **error)
{
	VisHostPlugin *plugin;
	GModule *module = NULL;
	const XmmsVisClient *info;

	info = xmms_vis_client_module_open(path, &module, error);
	if (!info)
		return NULL;
	plugin = g_new0(VisHostPlugin, 1);
	plugin->module = module;
	plugin->info = info;
	return plugin;
}

void vis_host_plugin_close(VisHostPlugin *plugin)
{
	if (!plugin)
		return;
	if (plugin->initialized)
		vis_host_plugin_cleanup(plugin);
	if (plugin->module)
		g_module_close(plugin->module);
	g_free(plugin);
}

const XmmsVisClient *vis_host_plugin_info(VisHostPlugin *plugin)
{
	return plugin ? plugin->info : NULL;
}

gboolean vis_host_plugin_init(VisHostPlugin *plugin, XmmsVisClientHost *host)
{
	if (!plugin || !host || plugin->initialized)
		return FALSE;
	plugin->initialized = plugin->info->init(host);
	return plugin->initialized;
}

void vis_host_plugin_cleanup(VisHostPlugin *plugin)
{
	if (!plugin || !plugin->initialized)
		return;
	plugin->info->cleanup();
	plugin->initialized = FALSE;
}

void vis_host_plugin_render(VisHostPlugin *plugin,
			    const XmmsVisClientFrame *frame)
{
	if (plugin && plugin->initialized && frame)
		plugin->info->render(frame);
}

gboolean vis_host_plugin_has_gl_render(VisHostPlugin *plugin)
{
	return plugin && plugin->info &&
	       plugin->info->size >=
		       G_STRUCT_OFFSET(XmmsVisClient, render_gl) +
			       sizeof (plugin->info->render_gl) &&
	       plugin->info->render_gl != NULL;
}

void vis_host_plugin_render_gl(VisHostPlugin *plugin,
			       const XmmsVisClientFrame *frame)
{
	if (plugin && plugin->initialized && frame &&
	    vis_host_plugin_has_gl_render(plugin))
		plugin->info->render_gl(frame);
}
