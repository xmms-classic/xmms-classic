/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_VORBIS_SETTINGS_H
#define XMMS_VORBIS_SETTINGS_H

#include <glib.h>

typedef struct {
	gint http_buffer_size;
	gint http_prebuffer;
	gboolean use_proxy;
	gchar *proxy_host;
	gint proxy_port;
	gboolean proxy_use_auth;
	gchar *proxy_user, *proxy_pass;
	gboolean save_http_stream;
	gchar *save_http_path;
	gboolean tag_override;
	gchar *tag_format;
	gboolean use_anticlip;
	gboolean use_replaygain;
	gint replaygain_mode;
	gboolean use_booster;
} vorbis_config_t;

enum {
	REPLAYGAIN_MODE_TRACK,
	REPLAYGAIN_MODE_ALBUM,
	REPLAYGAIN_MODE_LAST
};

void vorbis_config_save(const vorbis_config_t *config);

#endif
