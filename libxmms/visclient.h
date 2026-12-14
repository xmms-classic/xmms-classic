/*  XMMS - Cross-platform multimedia player
 *
 *  Thin client-side visualization ABI. A visualizer built against this
 *  header is loaded by xmms-vis, which owns the window and polls ready
 *  frames from the player core. No toolkit types appear here.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_VISCLIENT_H
#define XMMS_VISCLIENT_H

#include <glib.h>
#include <gmodule.h>

G_BEGIN_DECLS

#define XMMS_VIS_CLIENT_ABI_VERSION	1
#define XMMS_VIS_CLIENT_INFO_SYMBOL	"xmms_vis_client_info"

#define XMMS_VIS_CLIENT_PCM_SAMPLES	512
#define XMMS_VIS_CLIENT_FREQ_BINS	256

#define XMMS_VIS_CLIENT_WANT_PCM	(1 << 0)
#define XMMS_VIS_CLIENT_WANT_FREQ	(1 << 1)
#define XMMS_VIS_CLIENT_FRAME_VALID	(1 << 0)

typedef struct
{
	guint size;
	guint abi_version;
	guint width;
	guint height;
	gpointer user_data;
	gboolean (*present_rgba)(gpointer user_data, const guint8 *pixels,
				 guint width, guint height, guint stride);
	void (*get_size)(gpointer user_data, guint *width, guint *height);
}
XmmsVisClientHost;

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	guint16 flags;
	const gint16 *pcm[2];
	const gint16 *freq[2];
	guint pcm_samples;
	guint freq_bins;
}
XmmsVisClientFrame;

typedef struct
{
	guint abi_version;
	guint size;
	const gchar *name;
	const gchar *description;
	guint width;
	guint height;
	guint refresh_ms;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	gboolean (*init)(XmmsVisClientHost *host);
	void (*cleanup)(void);
	void (*render)(const XmmsVisClientFrame *frame);
}
XmmsVisClient;

/* Every client visualizer exports exactly this symbol. */
const XmmsVisClient *xmms_vis_client_info(void);

/* Shared descriptor rules: TRUE when the host and the player core
 * registry both accept the module behind this descriptor. */
gboolean xmms_vis_client_descriptor_valid(const XmmsVisClient *info);

/* Open a vis client module, validate its descriptor, and return it.
 * On success *module (if requested) holds a handle the caller keeps
 * open; on failure NULL is returned, *module stays NULL, and error is
 * set. */
const XmmsVisClient *xmms_vis_client_module_open(const gchar *path,
						 GModule **module,
						 GError **error);

G_END_DECLS

#endif
