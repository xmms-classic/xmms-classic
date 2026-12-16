/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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

#include "config.h"

#include <gtk/gtk.h>

#include "xmms/plugin.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "opengl_spectrum.h"
#include "runtime.h"
#include "xmms/i18n.h"
#include "xmms/vis_frame.h"

/* Weak: the standalone plugin test loads this module without the core. */
extern void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
			      gboolean want_freq, gint freq_channels,
			      gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			      gint16 freq[2][VIS_FRAME_FREQ_BINS])
	__attribute__((weak));

void oglspectrum_pull_freq(void)
{
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];

	if (!vis_frame_compute)
		return;
	vis_frame_compute(FALSE, 0, TRUE, 1, pcm, freq);
	oglspectrum_render_freq(freq);
}

OGLSpectrumConfig oglspectrum_cfg;

static void oglspectrum_init(void);
static void oglspectrum_cleanup(void);
static void oglspectrum_playback_start(void);
static void oglspectrum_playback_stop(void);

VisPlugin oglspectrum_vp =
{
	NULL,
	NULL,
	0,
	NULL,
	0,
	1,
	oglspectrum_init,
	oglspectrum_cleanup,
	NULL,
	oglspectrum_configure,
	NULL,
	oglspectrum_playback_start,
	oglspectrum_playback_stop,
	NULL,
	oglspectrum_render_freq
};

VisPlugin *get_vplugin_info(void)
{
	oglspectrum_vp.description =
		g_strdup_printf(_("OpenGL Spectrum analyzer %s"), VERSION);
	return &oglspectrum_vp;
}

void oglspectrum_read_config(void)
{
	ConfigFile *cfg;
	gchar *filename;

	oglspectrum_cfg.tdfx_mode = FALSE;

	filename = xmms_user_path("config");
	cfg = xmms_cfg_open_file(filename);

	if (cfg)
	{
		xmms_cfg_read_boolean(cfg, "OpenGL Spectrum", "tdfx_fullscreen", &oglspectrum_cfg.tdfx_mode);
		xmms_cfg_free(cfg);
	}
	g_free(filename);
}

static void oglspectrum_init(void)
{
	oglspectrum_read_config();

	/* A current core can be pulled from the draw thread; an older one pushes. */
	oglspectrum_vp.num_freq_chs_wanted = vis_frame_compute ? 0 : 1;

	if(!oglspectrum_cfg.tdfx_mode)
		oglspectrum_start_display();
}

static void oglspectrum_cleanup(void)
{
	oglspectrum_stop_display();
}

static void oglspectrum_playback_start(void)
{
	if(oglspectrum_cfg.tdfx_mode)
	{
		oglspectrum_stop_display();
		oglspectrum_start_display();
	}
}

static void oglspectrum_playback_stop(void)
{
	if(oglspectrum_cfg.tdfx_mode)
	{
		oglspectrum_stop_display();
	}
}
