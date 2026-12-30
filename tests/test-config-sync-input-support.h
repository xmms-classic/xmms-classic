/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_TEST_CONFIG_SYNC_INPUT_SUPPORT_H
#define XMMS_TEST_CONFIG_SYNC_INPUT_SUPPORT_H

#include <unistd.h>

#include "test-config-sync-support.h"
#include "Input/ffaudio/config.h"
#include "Input/mpg123/settings.h"
#include "Input/vorbis/settings.h"
#include "Input/cdaudio/settings.h"
#include "Input/mikmod/settings.h"

static const gchar plugin_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"dim_titlebar=FALSE\n"
	"snap_distance=10\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"[unrelated]\n"
	"keep=1\n"
	"[future]\n"
	"added=yes\n"
	"[ffaudio]\n"
	"proxy_host=old-host\n"
	"proxy_user=old-user\n"
	"proxy_pass=old-pass\n"
	"unknown_key=keep\n"
	"[vorbis]\n"
	"use_replaygain=TRUE\n"
	"http_buffer_size=256\n"
	"proxy_user=old-vorbis-user\n"
	"proxy_pass=old-vorbis-pass\n"
	"unknown_key=keep\n"
	"[MPG123]\n"
	"http_buffer_size=512\n"
	"proxy_host=old-mpg-host\n"
	"proxy_user=old-mpg-user\n"
	"proxy_pass=old-mpg-pass\n"
	"unknown_key=keep\n"
	"[CDDA]\n"
	"device=/dev/old\n"
	"unknown_key=keep\n"
	"[MIKMOD]\n"
	"mixing_freq=0\n"
	"unknown_key=keep\n";

static gboolean hook_block_pending;
static gboolean hook_fail_rename;
static gint hook_rename_attempts;
static gint hook_block_ack = -1;
static gint hook_block_release = -1;

static void make_pipe(gint pipefd[2])
{
	gint made = pipe(pipefd);

	g_assert_cmpint(made, ==, 0);
}

static void write_byte(gint fd, gchar byte)
{
	gssize written = write(fd, &byte, 1);

	g_assert_cmpint(written, ==, 1);
}

static gchar read_byte(gint fd)
{
	gchar byte = 0;
	gssize got = read(fd, &byte, 1);

	g_assert_cmpint(got, ==, 1);
	return byte;
}

static gboolean input_hook(const gchar *phase, const gchar *filename)
{
	gchar *base = g_path_get_basename(filename);
	gboolean config = g_strcmp0(base, "config") == 0;

	g_free(base);
	if (config && g_strcmp0(phase, "before-lock") == 0 &&
	    hook_block_pending)
	{
		hook_block_pending = FALSE;
		write_byte(hook_block_ack, 'b');
		read_byte(hook_block_release);
	}
	if (config && g_strcmp0(phase, "rename") == 0)
	{
		hook_rename_attempts++;
		if (hook_fail_rename)
		{
			hook_fail_rename = FALSE;
			return FALSE;
		}
	}
	return TRUE;
}

static void reset_input_hook(void)
{
	hook_block_pending = FALSE;
	hook_fail_rename = FALSE;
	hook_rename_attempts = 0;
	if (hook_block_ack >= 0)
		close(hook_block_ack);
	if (hook_block_release >= 0)
		close(hook_block_release);
	hook_block_ack = -1;
	hook_block_release = -1;
	config_persist_test_set_hook(NULL);
}

static void begin_input_test(const gchar *name, gchar **dir, gchar **path)
{
	config_save_shutdown_cleanup();
	reset_input_hook();
	*dir = setup_profile(name);
	*path = profile_path(*dir, "config");
	write_text(*path, plugin_config);
	read_config();
	config_persist_test_set_hook(input_hook);
}

static void end_input_test(gchar *dir, gchar *path)
{
	reset_input_hook();
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void assert_value(const gchar *path, const gchar *section,
			 const gchar *key, const gchar *expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gchar *value = NULL;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_string(file, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
	xmms_cfg_free(file);
}

static void assert_missing(const gchar *path, const gchar *section,
			   const gchar *key)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gchar *value = NULL;

	g_assert_nonnull(file);
	g_assert_false(xmms_cfg_read_string(file, (gchar *) section,
					    (gchar *) key, &value));
	g_assert_null(value);
	xmms_cfg_free(file);
}

static void begin_blocking_save(gint ack[2], gint release[2])
{
	make_pipe(ack);
	make_pipe(release);
	hook_block_ack = ack[1];
	hook_block_release = release[0];
	hook_block_pending = TRUE;
}

static void finish_blocking_save(gint ack[2], gint release[2])
{
	g_assert_cmpint(read_byte(ack[0]), ==, 'b');
	cfg.dim_titlebar = TRUE;
	config_save_note_local("xmms", "dim_titlebar");
	save_config();
	write_byte(release[1], 'r');
	close(release[1]);
	close(ack[0]);
	g_assert_true(config_save_flush());
}

static void assert_core_edit_preserved(const gchar *path)
{
	assert_value(path, "xmms", "dim_titlebar", "TRUE");
	assert_value(path, "xmms", "snap_distance", "10");
	assert_value(path, "unrelated", "keep", "1");
	assert_value(path, "future", "added", "yes");
}

#endif
