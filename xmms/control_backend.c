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
#include "control_plugins.h"
#include "vis_host_control.h"
#include "vis_frame.h"
#include "prefs_config.h"
#include "libxmms/configfile.h"
#include "libxmms/trace.h"

G_STATIC_ASSERT(XMMS_CTRL_VIS_PCM_SAMPLES == VIS_FRAME_PCM_SAMPLES);
G_STATIC_ASSERT(XMMS_CTRL_VIS_FREQ_BINS == VIS_FRAME_FREQ_BINS);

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
	config_save_flush();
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
	.list_plugins = core_plugin_list,
	.set_plugin_enabled = core_plugin_set_enabled,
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
