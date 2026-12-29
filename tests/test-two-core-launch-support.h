/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef TEST_TWO_CORE_LAUNCH_SUPPORT_H
#define TEST_TWO_CORE_LAUNCH_SUPPORT_H

#include "test-spawn-common.h"

typedef struct
{
	gchar *runtime_root;
	gchar *display_name;
	gchar *alsa_config;
	GPid xvfb_pid;
	guint scenario_number;
} TwoCoreHarness;

void two_core_init(TwoCoreHarness *harness, int argc, char **argv);
gint two_core_cleanup(TwoCoreHarness *harness, gint result);
gchar *two_core_write_wav(TwoCoreHarness *harness, const gchar *name);
gchar *two_core_new_settings(TwoCoreHarness *harness);
void two_core_write_config(const gchar *settings, const gchar *content);
void two_core_write_playlist(const gchar *settings, const gchar *name,
			     const gchar *entry);
gchar *two_core_read_playlist(const gchar *settings, const gchar *name);
void two_core_wait_file_contains(const gchar *settings, const gchar *name,
				 const gchar *expected);
GPid two_core_spawn(TwoCoreHarness *harness, const gchar *settings);
void two_core_wait_session(gint session, gboolean expected);
void two_core_wait_playlist(gint session, const gchar *const *entries,
			    guint count);
void two_core_assert_playlist_files(const gchar *settings,
				    const gchar *const *primary,
				    guint primary_count,
				    const gchar *const *secondary,
				    guint secondary_count);
void two_core_quit_player(gint session, GPid child);
void two_core_set_playlist(gint session, const gchar *const *entries,
			   guint count);
gboolean two_core_wait_windows(TwoCoreHarness *harness,
			       const gchar *title,
			       const gint *expected_x,
			       const gint *expected_y,
			       guint expected_count);
void two_core_assert_config_int(const gchar *settings, const gchar *section,
				const gchar *key, gint expected);
void two_core_config_set(gint session, const gchar *section, const gchar *key,
			 const gchar *value);
gchar *two_core_config_get(gint session, const gchar *section,
			   const gchar *key);
guint32 two_core_config_apply(gint session, const gchar *section,
			      const gchar *key, const gchar *baseline,
			      const gchar *value, gchar **current_out);
void two_core_wait_config(gint session, const gchar *key,
			  const gchar *expected);
gchar *two_core_write_long_wav(TwoCoreHarness *harness, const gchar *name);

#endif
