/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
                             Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2001  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "xmms.h"
#include "libxmms/trace.h"
#include "vis_frame.h"

struct VisPluginData *vp_data;
extern Vis *active_vis;
extern SVis *mainwin_svis;

static void trace_plugin_callback(gint index, const gchar *kind, gint64 started)
{
	gchar detail[64];

	if (!xmms_trace_enabled())
		return;
	g_snprintf(detail, sizeof (detail),
		   "plugin=%d kind=%s waited_us=%" G_GINT64_FORMAT,
		   index, kind, g_get_monotonic_time() - started);
	xmms_trace_stage("vis.plugin-callback", detail);
}

static void trace_classic_callback(const gchar *widget, gint64 started)
{
	gchar detail[64];

	if (!xmms_trace_enabled())
		return;
	g_snprintf(detail, sizeof (detail),
		   "widget=%s waited_us=%" G_GINT64_FORMAT,
		   widget, g_get_monotonic_time() - started);
	xmms_trace_stage("vis.classic-callback", detail);
}

GList *get_vis_list(void)
{
	return vp_data->vis_list;
}

GList *get_vis_enabled_list(void)
{
	return vp_data->enabled_list;
}

void vis_disable_plugin(VisPlugin *vp)
{
	gint i = g_list_index(vp_data->vis_list,vp);
	enable_vis_plugin(i, FALSE);
}

void vis_about(int i)
{
	VisPlugin *vp = g_list_nth_data(vp_data->vis_list, i);

	if (!vp || !vp->about)
		return;
	XMMS_TRACE_CALLBACK("plugin.about.visualization");
	vp->about();
}

void vis_configure(int i)
{
	VisPlugin *vp = g_list_nth_data(vp_data->vis_list, i);

	if (!vp || !vp->configure)
		return;
	XMMS_TRACE_CALLBACK("plugin.configure.visualization");
	vp->configure();
}

void vis_playback_start(void)
{
	GList *node = vp_data->enabled_list;
	VisPlugin *vp;

	if(vp_data->playback_started)
		return;
	vis_frame_clear();

	while(node)
	{
		vp = node->data;
		if(vp->playback_start)
			vp->playback_start();
		node = g_list_next(node);
	}
	vp_data->playback_started = TRUE;
}

void vis_playback_stop(void)
{
	GList *node = vp_data->enabled_list;
	VisPlugin *vp;

	if(!vp_data->playback_started)
		return;


	while(node)
	{
		vp = node->data;
		if(vp->playback_stop)
			vp->playback_stop();
		node = g_list_next(node);
	}
	vp_data->playback_started = FALSE;
}

void enable_vis_plugin(int i, gboolean enable)
{
	GList *node = g_list_nth(vp_data->vis_list, i);
	VisPlugin *vp;

	if (!node || !(node->data))
		return;
	vp = (VisPlugin *) node->data;

	if (enable && !g_list_find(vp_data->enabled_list, vp))
	{
		vp_data->enabled_list = g_list_append(vp_data->enabled_list, vp);
		if (vp->init)
			vp->init();
		if(get_input_playing() && vp->playback_start)
			vp->playback_start();
	}
	else if (!enable && g_list_find(vp_data->enabled_list, vp))
	{
		vp_data->enabled_list = g_list_remove(vp_data->enabled_list, vp);
		if(get_input_playing() && vp->playback_stop)
			vp->playback_stop();
		if (vp->cleanup)
			vp->cleanup();
	}
}

gboolean vis_enabled(int i)
{
	return (g_list_find(vp_data->enabled_list, (VisPlugin *) g_list_nth(vp_data->vis_list, i)->data) ? TRUE : FALSE);
}

gchar *vis_stringify_enabled_list(void)
{
	gchar *enalist = NULL, *temp, *temp2;
	GList *node = vp_data->enabled_list;

	if (g_list_length(node))
	{
		enalist = g_strdup(g_basename(((VisPlugin *) node->data)->filename));
		node = node->next;
		while (node)
		{
			temp = enalist;
			temp2 = g_strdup(g_basename(((VisPlugin *) node->data)->filename));
			enalist = g_strconcat(temp, ",", temp2, NULL);
			g_free(temp);
			g_free(temp2);
			node = node->next;
		}
	}
	return enalist;
}

void vis_enable_from_stringified_list(gchar * list)
{
	gchar **plugins, *base;
	GList *node;
	gint i;
	VisPlugin *vp;

	if (!list || !strcmp(list, ""))
		return;
	plugins = g_strsplit(list, ",", 0);
	for(i = 0; plugins[i]; i++)
	{
		node = vp_data->vis_list;
 		while (node)
		{
			base = g_basename(((VisPlugin *) node->data)->filename);
			if (!strcmp(plugins[i], base))
			{
				vp = node->data;
				vp_data->enabled_list = g_list_append(vp_data->enabled_list, (VisPlugin *) vp);
				if(vp->init)
					vp->init();
				if(get_input_playing() && vp->playback_start)
					vp->playback_start();
			}
			node = node->next;
		}
	}
	g_strfreev(plugins);
}

static void compute_vis_formats(guint64 serial,
				gint16 raw[2][VIS_FRAME_PCM_SAMPLES],
				gint nch, gboolean want_pcm,
				gint pcm_channels, gboolean want_freq,
				gint freq_channels,
				gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	VisFormatRequest request = {
		.pcm = want_pcm,
		.pcm_channels = pcm_channels,
		.freq = want_freq,
		.freq_channels = freq_channels,
	};

	vis_frame_compute_frame(serial, raw, nch, &request, pcm, freq);
}

void vis_send_data(gint16 pcm_data[2][512], int nch, int length)
{
	GList *node = vp_data->enabled_list;
	VisPlugin *vp;
	gint16 mono_freq[2][256], stereo_freq[2][256];
	gboolean mono_freq_calced = FALSE, stereo_freq_calced = FALSE;
	gint16 mono_pcm[2][512], stereo_pcm[2][512];
	gboolean mono_pcm_calced = FALSE, stereo_pcm_calced = FALSE;
	gint16 unused_pcm[2][512], unused_freq[2][256];
	gint8 intern_vis_data[512];
	gint i;
	gint plugin_index = 0;
	gint64 started;
	guint64 serial;

	gboolean stale = !pcm_data || nch < 1;
	gboolean shaded = cfg.player_shaded && cfg.player_visible;

	xmms_trace_stage("vis.dispatch", stale ? "stale=1" : "stale=0");
	if (stale)
	{
		if (cfg.vis_type != VIS_OFF)
		{
			started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
			if (shaded)
				svis_timeout_func(mainwin_svis, NULL);
			else
				vis_timeout_func(active_vis, NULL);
			trace_classic_callback(
				shaded ? "shaded" : "main",
				started);
		}
		return;
	}

	serial = vis_frame_selected_serial();
	while (node)
	{
		vp = node->data;
		if (vp->num_pcm_chs_wanted > 0 && vp->render_pcm)
		{
			if (vp->num_pcm_chs_wanted == 1)
			{
				if (!mono_pcm_calced)
				{
					compute_vis_formats(serial, pcm_data,
							    nch, TRUE, 1,
							    FALSE, 0,
							    mono_pcm,
							    unused_freq);
					mono_pcm_calced = TRUE;
				}
				started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
				vp->render_pcm(mono_pcm);
				trace_plugin_callback(plugin_index, "pcm", started);
			}
			else
			{
				if (!stereo_pcm_calced)
				{
					compute_vis_formats(serial, pcm_data,
							    nch, TRUE, 2,
							    FALSE, 0,
							    stereo_pcm,
							    unused_freq);
					stereo_pcm_calced = TRUE;
				}
				started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
				vp->render_pcm(stereo_pcm);
				trace_plugin_callback(plugin_index, "pcm", started);
			}
		}
		if (vp->num_freq_chs_wanted > 0 && vp->render_freq)
		{
			if (vp->num_freq_chs_wanted == 1)
			{
				if (!mono_freq_calced)
				{
					compute_vis_formats(serial, pcm_data,
							    nch, FALSE, 0,
							    TRUE, 1,
							    unused_pcm,
							    mono_freq);
					mono_freq_calced = TRUE;
				}
				started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
				vp->render_freq(mono_freq);
				trace_plugin_callback(plugin_index, "freq", started);
			}
			else
			{
				if (!stereo_freq_calced)
				{
					compute_vis_formats(serial, pcm_data,
							    nch, FALSE, 0,
							    TRUE, 2,
							    unused_pcm,
							    stereo_freq);
					stereo_freq_calced = TRUE;
				}
				started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
				vp->render_freq(stereo_freq);
				trace_plugin_callback(plugin_index, "freq", started);
			}
		}
		node = g_list_next(node);
		plugin_index++;
	}

	if (cfg.vis_type == VIS_OFF)
		return;

	if (cfg.vis_type == VIS_ANALYZER)
	{
		if (shaded)
		{
			gint vu ,val;

			if (!stereo_pcm_calced)
			{
				compute_vis_formats(serial, pcm_data, nch,
						    TRUE, 2, FALSE, 0,
						    stereo_pcm, unused_freq);
				stereo_pcm_calced = TRUE;
			}
			vu = 0;
			for (i = 0; i < 512; i++)
			{
				val = abs(stereo_pcm[0][i]);
				if (val > vu)
					vu = val;
			}
			intern_vis_data[0] = (vu * 37) >> 15;
			if (intern_vis_data[0] > 37)
				intern_vis_data[0] = 37;
			if (nch == 2)
			{
				vu = 0;
				for (i = 0; i < 512; i++)
				{
					val = abs(stereo_pcm[1][i]);
					if (val > vu)
						vu = val;
				}
				intern_vis_data[1] = (vu * 37) >> 15;
				if (intern_vis_data[1] > 37)
					intern_vis_data[1] = 37;
			}
			else
				intern_vis_data[1] = intern_vis_data[0];
		}
		else
		{
			const int long_xscale[] =
			{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,
			 19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,
			 35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,
			 52,53,54,55,56,57,58,61,66,71,76,81,87,93,100,107,
			 114,122,131,140,150,161,172,184,255};
			const int short_xscale[] =
			        {0,1,2,3,4,5,6,7,8,11,15,20,27,
			         36,47,62,82,107,141,184,255};
			const double y_scale = 3.60673760222;
			const int *xscale;
			gint j, y, max;

			if (!mono_freq_calced)
			{
				compute_vis_formats(serial, pcm_data, nch,
						    FALSE, 0, TRUE, 1,
						    unused_pcm, mono_freq);
				mono_freq_calced = TRUE;
			}

			memset(intern_vis_data, 0, 75);

			if (cfg.analyzer_type == ANALYZER_BARS)
			{
				max = 19;
				xscale = short_xscale;
			}
			else
			{
				max = 75;
				xscale = long_xscale;
			}

			for (i = 0; i < max; i++)
			{
				for (j = xscale[i], y = 0; j < xscale[i + 1]; j++)
				{
					if (mono_freq[0][j] > y)
						y = mono_freq[0][j];
				}
				y >>= 7;
				if (y != 0)
				{
					intern_vis_data[i] = log(y) * y_scale;
					if (intern_vis_data[i] > 15)
						intern_vis_data[i] = 15;
				}
				else
					intern_vis_data[i] = 0;
			}
		}
	}
	else
	{
		gint pos, step;

		if (!mono_pcm_calced)
		{
			compute_vis_formats(serial, pcm_data, nch, TRUE, 1,
					    FALSE, 0, mono_pcm,
					    unused_freq);
			mono_pcm_calced = TRUE;
		}

		step = (length << 8) / 74;
		for (i = 0, pos = 0; i < 75; i++, pos += step)
		{
			intern_vis_data[i] = ((mono_pcm[0][pos >> 8]) >> 11) + 6;
			if (intern_vis_data[i] > 12)
				intern_vis_data[i] = 12;
			if (intern_vis_data[i] < 0)
				intern_vis_data[i] = 0;
		}
	}
	started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	if (shaded)
		svis_timeout_func(mainwin_svis, intern_vis_data);
	else
		vis_timeout_func(active_vis, intern_vis_data);
	trace_classic_callback(shaded ? "shaded" : "main",
			       started);
}
