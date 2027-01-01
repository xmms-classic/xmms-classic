/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met: 1. Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer. 2.
 * Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
#ifndef PLUGIN_H
#define PLUGIN_H

#include <glib.h>

typedef enum
{
	FMT_U8, FMT_S8, FMT_U16_LE, FMT_U16_BE, FMT_U16_NE, FMT_S16_LE, FMT_S16_BE, FMT_S16_NE
}
AFormat;

typedef struct
{
	void *handle;
	char *filename;
	char *description;
	void (*init) (void);
	void (*about) (void);
	void (*configure) (void);
	void (*get_volume) (int *l, int *r);
	void (*set_volume) (int l, int r);
	int (*open_audio) (AFormat fmt, int rate, int nch);
	void (*write_audio) (void *ptr, int length);
	void (*close_audio) (void);
	void (*flush) (int time);
	void (*pause) (short paused);
	int (*buffer_free) (void);
	int (*buffer_playing) (void);
	int (*output_time) (void);
	int (*written_time) (void);
}
OutputPlugin;

#define XMMS_OUTPUT_NOTIFY_V1_MAGIC 0x584F4E31u
#define XMMS_OUTPUT_NOTIFY_V1_VERSION 1u

typedef void (*XmmsOutputNotifyCallback)(gpointer data);
typedef struct _XmmsOutputNotifyV1 XmmsOutputNotifyV1;

struct _XmmsOutputNotifyV1
{
	guint32 magic;
	guint32 version;
	guint32 struct_size;
	OutputPlugin *plugin;
	gboolean (*register_wait)(OutputPlugin *plugin,
				  XmmsOutputNotifyCallback callback,
				  gpointer data);
	void (*unregister_wait)(OutputPlugin *plugin,
				XmmsOutputNotifyCallback callback,
				gpointer data);
};

typedef const XmmsOutputNotifyV1 *(*XmmsGetOutputNotifyV1Func)(
	OutputPlugin *plugin);
const XmmsOutputNotifyV1 *get_oplugin_notify_v1(OutputPlugin *plugin);

typedef struct
{
	void *handle;
	char *filename;
	char *description;
	void (*init) (void);
	void (*cleanup) (void);
	void (*about) (void);
	void (*configure) (void);
	int (*mod_samples) (gpointer *data, gint length, AFormat fmt, gint srate, gint nch);
	void (*query_format) (AFormat *fmt,gint *rate, gint *nch);
}
EffectPlugin;

typedef enum
{
	INPUT_VIS_ANALYZER, INPUT_VIS_SCOPE, INPUT_VIS_VU, INPUT_VIS_OFF
}
InputVisType;

typedef struct
{
	void *handle;
	char *filename;
	char *description;
	void (*init) (void);
	void (*about) (void);
	void (*configure) (void);
	int (*is_our_file) (char *filename);
	GList *(*scan_dir) (char *dirname);
	void (*play_file) (char *filename);
	void (*stop) (void);
	void (*pause) (short paused);
	void (*seek) (int time);
	void (*set_eq) (int on, float preamp, float *bands);
	int (*get_time) (void);
	void (*get_volume) (int *l, int *r);
	void (*set_volume) (int l, int r);
	void (*cleanup) (void);
	InputVisType (*get_vis_type) (void);
	void (*add_vis_pcm) (int time, AFormat fmt, int nch, int length, void *ptr);
	void (*set_info) (char *title, int length, int rate, int freq, int nch);
	void (*set_info_text) (char *text);
	void (*get_song_info) (char *filename, char **title, int *length);
	void (*file_info_box) (char *filename);
	OutputPlugin *output;
}
InputPlugin;

#define XMMS_INPUT_EQ_DB_BANDS 10
#define XMMS_INPUT_EQ_DB_V1_MAGIC 0x45514442u
#define XMMS_INPUT_EQ_DB_V1_VERSION 1u

typedef struct _XmmsInputEqDbV1 XmmsInputEqDbV1;
typedef gboolean (*XmmsInputEqDbSetter)(int on, gfloat preamp_db,
					const gfloat *bands_db);
typedef gboolean (*XmmsInputEqDbBandHz)(double *out);

struct _XmmsInputEqDbV1
{
	guint32 magic;
	guint32 version;
	guint32 struct_size;
	InputPlugin *plugin;
	XmmsInputEqDbSetter set_eq_db;
	XmmsInputEqDbBandHz get_band_hz;
	guint band_count;
};

typedef const XmmsInputEqDbV1 *(*XmmsGetInputEqDbV1Func)(InputPlugin *plugin);
const XmmsInputEqDbV1 *get_iplugin_eq_db_v1(InputPlugin *plugin);

gchar *xmms_get_gentitle_format(void);

EffectPlugin *get_current_effect_plugin(void);
int effects_enabled(void);

typedef struct
{
	void *handle;
	char *filename;
	int xmms_session;
	char *description;
	void (*init) (void);
	void (*about) (void);
	void (*configure) (void);
	void (*cleanup) (void);
}
GeneralPlugin;

typedef struct _VisPlugin
{
	void *handle;
	char *filename;
	int xmms_session;
	char *description;
	int num_pcm_chs_wanted;
	int num_freq_chs_wanted;
	void (*init)(void);
	void (*cleanup)(void);
	void (*about)(void);
	void (*configure)(void);
	void (*disable_plugin)(struct _VisPlugin *);
	void (*playback_start)(void);
	void (*playback_stop)(void);
	void (*render_pcm)(gint16 pcm_data[2][512]);
	void (*render_freq)(gint16 freq_data[2][256]);
} VisPlugin;

#endif
