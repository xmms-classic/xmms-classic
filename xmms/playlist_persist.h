/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_PLAYLIST_PERSIST_H
#define XMMS_PLAYLIST_PERSIST_H

#include <glib.h>

void playlist_persist_start(void);
void playlist_persist_stop(void);
void playlist_persist_mark_dirty(void);
void playlist_persist_format_changed(void);
gboolean playlist_persist_metadata_enabled(void);
gboolean playlist_persist_flush(void);
void playlist_persist_begin_shutdown(void);
gboolean playlist_persist_shutdown_pending(void);
gchar *playlist_persist_shutdown_error(void);
void playlist_persist_shutdown_retry(void);
gboolean playlist_persist_write(const gchar *filename, gboolean is_pls);

#ifdef XMMS_PLAYLIST_PERSIST_TEST_HOOK
typedef gboolean (*PlaylistPersistTestHook)(guint64 generation);
void playlist_persist_test_set_hook(PlaylistPersistTestHook hook);
#endif

#endif
