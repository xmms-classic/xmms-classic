/*  XMMS - Cross-platform multimedia player
 *
 *  Backend for the control-client protocol (main thread only).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "xmms.h"
#include "control_backend.h"
#include "vis_frame.h"
#include "vis_host_plugins.h"
#include "vis_host_lifecycle.h"
#include "vis_host_control.h"
#include "prefs_config.h"
#include "libxmms/configfile.h"
#include "libxmms/trace.h"

G_STATIC_ASSERT(XMMS_CTRL_VIS_PCM_SAMPLES == VIS_FRAME_PCM_SAMPLES);
G_STATIC_ASSERT(XMMS_CTRL_VIS_FREQ_BINS == VIS_FRAME_FREQ_BINS);

static const gchar *module_basename(const gchar *path)
{
	const gchar *slash;

	if (!path)
		return "";
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static gchar *plugin_label(const gchar *description, const gchar *filename)
{
	return g_strdup_printf("%s   [%s]",
			       description ? description : "",
			       module_basename(filename));
}

static guint16 plugin_flags(gboolean enabled, gboolean selected,
			    gboolean configurable, gboolean aboutable)
{
	guint16 flags = 0;

	if (enabled)
		flags |= XMMS_CTRL_PLUGIN_ENABLED;
	if (selected)
		flags |= XMMS_CTRL_PLUGIN_SELECTED;
	if (configurable)
		flags |= XMMS_CTRL_PLUGIN_CONFIGURABLE;
	if (aboutable)
		flags |= XMMS_CTRL_PLUGIN_ABOUTABLE;
	return flags;
}

static void append_plugin(GPtrArray *result, guint16 index, guint16 category,
			  guint16 flags, const gchar *description,
			  const gchar *filename)
{
	g_ptr_array_add(result,
			xmms_ctrl_plugin_info_new(index, category, flags,
						  plugin_label(description,
							       filename)));
}

static GPtrArray *core_list_plugins(gpointer data, guint16 category)
{
	GPtrArray *result;
	GList *node;
	guint16 index = 0;

	(void) data;
	result = g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		for (node = get_input_list(); node; node = node->next)
		{
			InputPlugin *ip = node->data;

			append_plugin(result, index++, category,
				      plugin_flags(!g_list_find(disabled_iplugins,
								ip),
						   FALSE,
						   ip->configure != NULL,
						   ip->about != NULL),
				      ip->description, ip->filename);
		}
		break;
	case XMMS_CTRL_PLUGIN_OUTPUT:
		for (node = get_output_list(); node; node = node->next)
		{
			OutputPlugin *op = node->data;

			append_plugin(result, index++, category,
				      plugin_flags(FALSE,
						   op == get_current_output_plugin(),
						   op->configure != NULL,
						   op->about != NULL),
				      op->description, op->filename);
		}
		break;
	case XMMS_CTRL_PLUGIN_GENERAL:
		for (node = get_general_list(); node; node = node->next)
		{
			GeneralPlugin *gp = node->data;

			append_plugin(result, index, category,
				      plugin_flags(general_enabled(index),
						   FALSE,
						   gp->configure != NULL,
						   gp->about != NULL),
				      gp->description, gp->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_VIS:
		for (node = get_vis_list(); node; node = node->next)
		{
			VisPlugin *vp = node->data;

			append_plugin(result, index, category,
				      plugin_flags(vis_enabled(index),
						   FALSE,
						   vp->configure != NULL,
						   vp->about != NULL),
				      vp->description, vp->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_EFFECT:
		for (node = get_effect_list(); node; node = node->next)
		{
			EffectPlugin *ep = node->data;

			append_plugin(result, index, category,
				      plugin_flags(effect_enabled(index),
						   FALSE,
						   ep->configure != NULL,
						   ep->about != NULL),
				      ep->description, ep->filename);
			index++;
		}
		break;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		for (node = vis_host_plugins_list(); node; node = node->next)
		{
			VisHostPluginEntry *entry = node->data;
			append_plugin(result, index++, category,
				      plugin_flags(vis_host_lifecycle_enabled(entry->path),
						   FALSE, entry->configurable,
						   entry->aboutable),
				      entry->description, entry->path);
		}
		break;
	default:
		break;
	}
	return result;
}

static gboolean core_set_plugin_enabled(gpointer data, guint16 category,
					guint16 index, gboolean enabled)
{
	gboolean was_enabled;

	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		{
			InputPlugin *ip = g_list_nth_data(get_input_list(),
							  index);

			if (!ip)
				return FALSE;
			was_enabled = !g_list_find(disabled_iplugins, ip);
			if (was_enabled == enabled)
				return TRUE;
			if (enabled)
				disabled_iplugins =
					g_list_remove(disabled_iplugins, ip);
			else
				disabled_iplugins =
					g_list_append(disabled_iplugins, ip);
			break;
		}
	case XMMS_CTRL_PLUGIN_GENERAL:
		if (!g_list_nth_data(get_general_list(), index))
			return FALSE;
		if (general_enabled(index) == enabled)
			return TRUE;
		enable_general_plugin(index, enabled);
		break;
	case XMMS_CTRL_PLUGIN_VIS:
		if (!g_list_nth_data(get_vis_list(), index))
			return FALSE;
		if (vis_enabled(index) == enabled)
			return TRUE;
		enable_vis_plugin(index, enabled);
		break;
	case XMMS_CTRL_PLUGIN_EFFECT:
		if (!g_list_nth_data(get_effect_list(), index))
			return FALSE;
		if (effect_enabled(index) == enabled)
			return TRUE;
		enable_effect_plugin(index, enabled);
		break;
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_set_enabled(index, enabled);
	default:
		return FALSE;
	}
	save_config();
	return TRUE;
}

static gboolean core_plugin_configure(gpointer data, guint16 category,
				      guint16 index)
{
	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		{
			InputPlugin *ip = g_list_nth_data(get_input_list(),
							  index);

			if (!ip || !ip->configure)
				return FALSE;
			input_configure(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_OUTPUT:
		{
			OutputPlugin *op = g_list_nth_data(get_output_list(),
							   index);

			if (!op || !op->configure)
				return FALSE;
			output_configure(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_GENERAL:
		{
			GeneralPlugin *gp = g_list_nth_data(get_general_list(),
							    index);

			if (!gp || !gp->configure)
				return FALSE;
			general_configure(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_VIS:
		{
			VisPlugin *vp = g_list_nth_data(get_vis_list(), index);

			if (!vp || !vp->configure)
				return FALSE;
			vis_configure(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_EFFECT:
		{
			EffectPlugin *ep = g_list_nth_data(get_effect_list(),
							   index);

			if (!ep || !ep->configure)
				return FALSE;
			effect_configure(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_configure(index);
	default:
		return FALSE;
	}
}

static gboolean core_plugin_about(gpointer data, guint16 category,
				  guint16 index)
{
	(void) data;
	switch (category)
	{
	case XMMS_CTRL_PLUGIN_INPUT:
		{
			InputPlugin *ip = g_list_nth_data(get_input_list(),
							  index);

			if (!ip || !ip->about)
				return FALSE;
			input_about(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_OUTPUT:
		{
			OutputPlugin *op = g_list_nth_data(get_output_list(),
							   index);

			if (!op || !op->about)
				return FALSE;
			output_about(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_GENERAL:
		{
			GeneralPlugin *gp = g_list_nth_data(get_general_list(),
							    index);

			if (!gp || !gp->about)
				return FALSE;
			general_about(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_VIS:
		{
			VisPlugin *vp = g_list_nth_data(get_vis_list(), index);

			if (!vp || !vp->about)
				return FALSE;
			vis_about(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_EFFECT:
		{
			EffectPlugin *ep = g_list_nth_data(get_effect_list(),
							   index);

			if (!ep || !ep->about)
				return FALSE;
			effect_about(index);
			return TRUE;
		}
	case XMMS_CTRL_PLUGIN_VIS_CLIENT:
		return vis_host_control_about(index);
	default:
		return FALSE;
	}
}

static gboolean core_select_output(gpointer data, guint16 index)
{
	OutputPlugin *op = g_list_nth_data(get_output_list(), index);

	(void) data;
	if (!op)
		return FALSE;
	if (op != get_current_output_plugin())
	{
		set_current_output_plugin(index);
		save_config();
	}
	return TRUE;
}

static gboolean core_config_get(gpointer data, const gchar *section,
				const gchar *key, gchar **value)
{
	ConfigFile *cfgfile;
	gboolean found;

	(void) data;
	if (prefs_config_get(section, key, value))
		return TRUE;
	cfgfile = xmms_cfg_open_default_file();
	found = xmms_cfg_read_string(cfgfile, (gchar *) section,
				     (gchar *) key, value);
	xmms_cfg_free(cfgfile);
	return found;
}

static gboolean core_config_set(gpointer data, const gchar *section,
				const gchar *key, const gchar *value)
{
	ConfigFile *cfgfile;
	gboolean written;

	(void) data;
	if (prefs_config_known(section, key))
		return prefs_config_set(section, key, value);
	cfgfile = xmms_cfg_open_default_file();
	xmms_cfg_write_string(cfgfile, (gchar *) section, (gchar *) key,
			      (gchar *) value);
	written = xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);
	return written;
}

static gboolean core_vis_frame(gpointer data,
			       const XmmsCtrlVisRequest *request,
			       XmmsCtrlVisFrame *frame)
{
	gboolean want_pcm = (request->wants & XMMS_CTRL_VIS_WANT_PCM) != 0;
	gboolean want_freq = (request->wants & XMMS_CTRL_VIS_WANT_FREQ) != 0;
	gint pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	gint freq_channels = CLAMP(request->freq_channels, 1, 2);
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;

	(void) data;
	if (!want_pcm && !want_freq)
	{
		frame->pcm_channels = 0;
		frame->freq_channels = 0;
		frame->flags = 0;
		return FALSE;
	}
	frame->pcm_channels = want_pcm ? pcm_channels : 0;
	frame->freq_channels = want_freq ? freq_channels : 0;
	if (!get_input_playing() || !vis_frame_available())
	{
		frame->flags = 0;
		return FALSE;
	}
	vis_frame_compute(want_pcm, pcm_channels, want_freq, freq_channels,
			  frame->pcm, frame->freq);
	frame->flags = XMMS_CTRL_VIS_FRAME_VALID;
	/* The served frame is the socket delivery half of the hosted
	 * vis path; the client's own wait is traced on its side. */
	xmms_trace_stage_waited("vis.socket-serve", started);
	return TRUE;
}

static const XmmsCtrlBackend core_backend = {
	.user_data = NULL,
	.list_plugins = core_list_plugins,
	.set_plugin_enabled = core_set_plugin_enabled,
	.plugin_configure = core_plugin_configure,
	.plugin_about = core_plugin_about,
	.select_output = core_select_output,
	.config_get = core_config_get,
	.config_set = core_config_set,
	.vis_frame = core_vis_frame,
	.vis_title = vis_frame_read_title,
};

static XmmsCtrlRegistry *ctrl_registry;

const XmmsCtrlBackend *ctrlsocket_backend(void)
{
	return &core_backend;
}

void ctrlsocket_backend_init(void)
{
	ctrl_registry = xmms_ctrl_registry_new();
	vis_host_control_init();
}

void ctrlsocket_backend_shutdown(void)
{
	xmms_ctrl_registry_free(ctrl_registry);
	ctrl_registry = NULL;
	vis_host_control_shutdown();
}

void ctrlsocket_backend_reap(void)
{
	xmms_ctrl_registry_reap(ctrl_registry);
}

gboolean ctrlsocket_client_registered(const gchar *identity)
{
	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	return xmms_ctrl_registry_holds(ctrl_registry, identity);
}

gboolean ctrlsocket_client_signal(const gchar *identity, gint signo)
{
	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	return xmms_ctrl_registry_signal(ctrl_registry, identity, signo);
}

static XmmsCtrlServeResult dispatch(PacketNode *pkt, GByteArray **reply)
{
	return xmms_ctrl_process_packet(ctrlsocket_backend(), ctrl_registry,
					pkt->fd, pkt->hdr.command, pkt->data,
					pkt->hdr.data_length, reply);
}

XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply)
{
	return dispatch(pkt, reply);
}

XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply)
{
	return dispatch(pkt, reply);
}
