#include "vis_host.h"

#include <gmodule.h>
#include <stddef.h>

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

static gboolean valid_wants(guint16 wants)
{
	return wants != 0 &&
	       (wants & ~(XMMS_VIS_CLIENT_WANT_PCM |
			  XMMS_VIS_CLIENT_WANT_FREQ)) == 0;
}

static gboolean valid_channels(guint16 wants, guint16 want,
			       guint16 channels)
{
	if (!(wants & want))
		return channels <= 2;
	return channels >= 1 && channels <= 2;
}

static gboolean valid_info(const XmmsVisClient *info)
{
	if (!info || info->abi_version != XMMS_VIS_CLIENT_ABI_VERSION)
		return FALSE;
	if (info->size < G_STRUCT_OFFSET(XmmsVisClient, render) +
			 sizeof(info->render))
		return FALSE;
	if (!info->name || !info->description)
		return FALSE;
	if (!valid_wants(info->wants))
		return FALSE;
	if (!valid_channels(info->wants, XMMS_VIS_CLIENT_WANT_PCM,
			    info->pcm_channels))
		return FALSE;
	if (!valid_channels(info->wants, XMMS_VIS_CLIENT_WANT_FREQ,
			    info->freq_channels))
		return FALSE;
	return info->init && info->cleanup && info->render;
}

VisHostPlugin *vis_host_plugin_open(const gchar *path, GError **error)
{
	typedef const XmmsVisClient *(*InfoFunc)(void);
	VisHostPlugin *plugin;
	InfoFunc info_func;
	gpointer symbol = NULL;

	if (!g_module_supported())
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "modules are not supported on this platform");
		return NULL;
	}
	plugin = g_new0(VisHostPlugin, 1);
	plugin->module = g_module_open(path, G_MODULE_BIND_LOCAL);
	if (!plugin->module)
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s", g_module_error());
		g_free(plugin);
		return NULL;
	}
	if (!g_module_symbol(plugin->module, XMMS_VIS_CLIENT_INFO_SYMBOL,
			     &symbol) || !symbol)
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s does not export %s", path,
			    XMMS_VIS_CLIENT_INFO_SYMBOL);
		vis_host_plugin_close(plugin);
		return NULL;
	}
	info_func = (InfoFunc) symbol;
	plugin->info = info_func();
	if (!valid_info(plugin->info))
	{
		g_set_error(error, G_MODULE_ERROR, G_MODULE_ERROR_FAILED,
			    "%s has an incompatible visualizer ABI", path);
		vis_host_plugin_close(plugin);
		return NULL;
	}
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
