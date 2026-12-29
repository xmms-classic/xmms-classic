/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "test-two-core-launch-support.h"
#include "../libxmms/xmmsctrl.h"
#include "../libxmms/configfile.h"
#include <signal.h>
#include <sys/wait.h>

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define WAIT_ATTEMPTS 500
#define WAIT_DELAY_US 20000

static void append_le16(GByteArray *wav, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static void append_le32(GByteArray *wav, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static gchar *write_wav_bytes(TwoCoreHarness *harness, const gchar *name,
			      guint data_bytes)
{
	GByteArray *wav = g_byte_array_new();
	gchar *path = g_build_filename(harness->runtime_root, name, NULL);
	guint8 *silence = g_malloc0(data_bytes);
	gboolean written;

	g_byte_array_append(wav, (const guint8 *) "RIFF", 4);
	append_le32(wav, 36u + data_bytes);
	g_byte_array_append(wav, (const guint8 *) "WAVEfmt ", 8);
	append_le32(wav, 16);
	append_le16(wav, 1);
	append_le16(wav, 1);
	append_le32(wav, 8000);
	append_le32(wav, 8000);
	append_le16(wav, 1);
	append_le16(wav, 8);
	g_byte_array_append(wav, (const guint8 *) "data", 4);
	append_le32(wav, data_bytes);
	g_byte_array_append(wav, silence, data_bytes);
	g_free(silence);
	written = g_file_set_contents(path, (const gchar *) wav->data,
				      wav->len, NULL);
	g_assert_true(written);
	g_byte_array_free(wav, TRUE);
	return path;
}

gchar *two_core_write_wav(TwoCoreHarness *harness, const gchar *name)
{
	return write_wav_bytes(harness, name, 8000u);
}

gchar *two_core_write_long_wav(TwoCoreHarness *harness, const gchar *name)
{
	return write_wav_bytes(harness, name, 80000u);
}

gchar *two_core_new_settings(TwoCoreHarness *harness)
{
	gchar *name = g_strdup_printf("scenario-%u", ++harness->scenario_number);
	gchar *path = g_build_filename(harness->runtime_root, name, NULL);

	g_free(name);
	g_assert_cmpint(g_mkdir_with_parents(path, 0700), ==, 0);
	return path;
}

void two_core_write_config(const gchar *settings, const gchar *content)
{
	gchar *path = g_build_filename(settings, "config", NULL);
	gboolean written = g_file_set_contents(path, content, -1, NULL);

	g_assert_true(written);
	g_free(path);
}

void two_core_write_playlist(const gchar *settings, const gchar *name,
			   const gchar *entry)
{
	gchar *path = g_build_filename(settings, name, NULL);
	gchar *line = g_strconcat(entry, "\n", NULL);
	gboolean written = g_file_set_contents(path, line, -1, NULL);

	g_assert_true(written);
	g_free(line);
	g_free(path);
}

gchar *two_core_read_playlist(const gchar *settings, const gchar *name)
{
	gchar *path = g_build_filename(settings, name, NULL);
	gchar *contents = NULL;
	gboolean read_ok = g_file_get_contents(path, &contents, NULL, NULL);

	g_assert_true(read_ok);
	g_free(path);
	return contents;
}

void two_core_wait_file_contains(const gchar *settings, const gchar *name,
			       const gchar *expected)
{
	gchar *path = g_build_filename(settings, name, NULL);
	gboolean found = FALSE;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			found = contents && strstr(contents, expected);
			g_free(contents);
			if (found)
				break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_true(found);
	g_free(path);
}

GPid two_core_spawn(TwoCoreHarness *harness, const gchar *settings)
{
	const gchar *argv[] = { XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", harness->runtime_root, TRUE);
	environment = g_environ_setenv(environment, "XMMS_USER_DIR",
				       settings, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR",
				       harness->runtime_root, TRUE);
	environment = g_environ_setenv(environment, "DISPLAY",
				       harness->display_name, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_setenv(environment, "GTK_USE_PORTAL", "0",
				       TRUE);
	environment = g_environ_setenv(environment, "ALSA_CONFIG_PATH",
				       harness->alsa_config, TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "LD_PRELOAD");
	test_spawn_with_env(argv, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

void two_core_wait_session(gint session, gboolean expected)
{
	gboolean actual = !expected;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		actual = xmms_remote_is_running(session);
		if (actual == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(actual, ==, expected);
}

void two_core_wait_playlist(gint session, const gchar *const *entries,
			      guint count)
{
	gint length = -1;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		length = xmms_remote_get_playlist_length(session);
		if (length == (gint) count)
			break;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(length, ==, (gint) count);
	for (guint i = 0; i < count; i++)
	{
		gchar *actual = xmms_remote_get_playlist_file(session, i);

		g_assert_cmpstr(actual, ==, entries[i]);
		g_free(actual);
	}
}

void two_core_assert_playlist_files(const gchar *settings,
				  const gchar *const *primary,
				  guint primary_count,
				  const gchar *const *secondary,
				  guint secondary_count)
{
	gchar *text = two_core_read_playlist(settings, "xmms.m3u");
	gchar *other = two_core_read_playlist(settings, "xmms.1.m3u");

	for (guint i = 0; i < primary_count; i++)
		g_assert_nonnull(strstr(text, primary[i]));
	for (guint i = 0; i < secondary_count; i++)
	{
		g_assert_nonnull(strstr(other, secondary[i]));
		g_assert_null(strstr(text, secondary[i]));
		g_assert_null(strstr(other, primary[i]));
	}
	g_free(text);
	g_free(other);
}

void two_core_quit_player(gint session, GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;

	g_assert_true(xmms_remote_is_running(session));
	xmms_remote_quit(session);
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	if (!exited)
		test_terminate_child(child);
	else
		g_spawn_close_pid(child);
	g_assert_true(exited);
	{
		gboolean normal = WIFEXITED(status);
		gint code = normal ? WEXITSTATUS(status) : -1;

		g_assert_true(normal);
		g_assert_cmpint(code, ==, 0);
	}
}

void two_core_set_playlist(gint session, const gchar *const *entries,
			 guint count)
{
	gchar **list = g_new(char *, count);

	for (guint i = 0; i < count; i++)
		list[i] = (gchar *) entries[i];
	xmms_remote_playlist_clear(session);
	xmms_remote_playlist(session, list, (int) count, TRUE);
	g_free(list);
}

static gboolean find_named_windows(Display *display, Window window,
				   const gchar *title, gint *xs, gint *ys,
				   guint *count, guint limit)
{
	Window root, parent, *children = NULL;
	guint nchildren = 0;
	gboolean found = FALSE;

	if (!XQueryTree(display, window, &root, &parent, &children,
			&nchildren))
		return FALSE;
	for (guint i = 0; i < nchildren; i++)
	{
		gchar *name = NULL;
		XWindowAttributes attrs;

		if (XFetchName(display, children[i], &name) && name)
		{
			XGetWindowAttributes(display, children[i], &attrs);
			if (attrs.map_state == IsViewable &&
			    g_strcmp0(name, title) == 0 &&
			    *count < limit)
			{
				Window child;
				int x = 0, y = 0;

				if (XTranslateCoordinates(display, children[i],
							  DefaultRootWindow(
								  display),
							  0, 0, &x, &y,
							  &child))
				{
					xs[*count] = x;
					ys[*count] = y;
					(*count)++;
					found = TRUE;
				}
			}
			XFree(name);
		}
		find_named_windows(display, children[i], title, xs, ys,
				   count, limit);
	}
	if (children)
		XFree(children);
	return found;
}

gboolean two_core_wait_windows(TwoCoreHarness *harness,
			       const gchar *title,
			       const gint *expected_x,
			       const gint *expected_y,
			       guint expected_count)
{
	Display *display = XOpenDisplay(harness->display_name);
	gboolean ok = FALSE;

	if (!display)
		return FALSE;
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		gint xs[8], ys[8];
		guint count = 0;
		gboolean matched = TRUE;

		find_named_windows(display, DefaultRootWindow(display), title,
				   xs, ys, &count, G_N_ELEMENTS(xs));
		if (count < expected_count)
			matched = FALSE;
		for (guint e = 0; e < expected_count && matched; e++)
		{
			gboolean seen = FALSE;

			for (guint i = 0; i < count; i++)
				if (xs[i] == expected_x[e] &&
				    ys[i] == expected_y[e])
					seen = TRUE;
			if (!seen)
				matched = FALSE;
		}
		if (matched)
		{
			ok = TRUE;
			break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	XCloseDisplay(display);
	return ok;
}

void two_core_assert_config_int(const gchar *settings, const gchar *section,
			      const gchar *key, gint expected)
{
	gchar *path = g_build_filename(settings, "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);
	gint value = G_MININT;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_int(file, (gchar *) section,
					(gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
	g_free(path);
}


void two_core_init(TwoCoreHarness *harness, int argc, char **argv)
{
	const gchar *tmp = g_getenv("TMPDIR");
	gchar *template = g_build_filename(
		tmp && *tmp ? tmp : "/tmp", "xmms-two-core-XXXXXX", NULL);
	gboolean written;

	signal(SIGPIPE, SIG_IGN);
	memset(harness, 0, sizeof (*harness));
	g_assert_nonnull(g_mkdtemp(template));
	harness->runtime_root = g_strdup(template);
	g_free(template);
	g_setenv("TMPDIR", harness->runtime_root, TRUE);
	g_setenv("HOME", harness->runtime_root, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("XMMS_USER_DIR");
	harness->alsa_config = g_build_filename(harness->runtime_root,
						"alsa-null.conf", NULL);
	written = g_file_set_contents(
		harness->alsa_config,
		"pcm.!default {\n\ttype null\n}\n"
		"ctl.!default {\n\ttype null\n}\n", -1, NULL);
	g_assert_true(written);
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR | G_LOG_LEVEL_CRITICAL);
	g_assert_true(test_start_xvfb("1280x1024x24", &harness->xvfb_pid,
				      &harness->display_name));
}

gint two_core_cleanup(TwoCoreHarness *harness, gint result)
{
	test_terminate_child(harness->xvfb_pid);
	test_remove_tree(harness->runtime_root);
	g_free(harness->alsa_config);
	g_free(harness->display_name);
	g_free(harness->runtime_root);
	return result;
}
