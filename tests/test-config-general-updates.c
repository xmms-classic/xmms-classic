/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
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
#include <unistd.h>

#include "test-config-sync-support.h"
#include "xmms/instance_identity.h"
#include "General/coverviewerxp/cvr_config.h"
#include "General/song_change/song_change_config.h"
#include "General/ir/ir.h"
#include "General/joystick/joy_config.h"

static const gchar general_config_text[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"dim_titlebar=FALSE\n"
	"snap_distance=10\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"[coverviewerxp]\n"
	"cover_directory=/generated/covers\n"
	"cover_keywords=front\n"
	"empty_picture=/generated/empty.jpg\n"
	"title_format=%t\n"
	"font=Sans 10\n"
	"slideshow_interval_ms=4000\n"
	"preserve_ratio=TRUE\n"
	"slideshow=FALSE\n"
	"auto_hide=FALSE\n"
	"show_buttons=TRUE\n"
	"show_index=TRUE\n"
	"show_title=TRUE\n"
	"lyrics_enabled=TRUE\n"
	"unknown_shared=keep\n"
	"[coverviewerxp.session.9]\n"
	"window_width=360\n"
	"window_height=360\n"
	"window_x=20\n"
	"window_y=30\n"
	"window_recovery_x=40\n"
	"window_recovery_y=50\n"
	"unknown_session=keep\n"
	"[song_change]\n"
	"cmd_line=first\n"
	"cmd_line_after=second\n"
	"cmd_line_end=third\n"
	"unknown=keep\n"
	"[irman]\n"
	"device=/dev/generated0\n"
	"codelen=4\n"
	"button0=A\n"
	"playlist0=1\n"
	"button_play=PLAY\n"
	"button_stop=STOP\n"
	"unknown=keep\n"
	"[joystick]\n"
	"device1=/dev/input/js9\n"
	"device2=/dev/input/js8\n"
	"sensitivity=1234\n"
	"up=1\n"
	"down=2\n"
	"left=3\n"
	"right=4\n"
	"alt_up=5\n"
	"alt_down=6\n"
	"alt_left=7\n"
	"alt_right=8\n"
	"button1=9\n"
	"button2=10\n"
	"unknown=keep\n"
	"[unrelated]\n"
	"keep=1\n";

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

static gboolean general_updates_hook(const gchar *phase,
				     const gchar *filename)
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

static void reset_general_updates_hook(void)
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

static void begin_general_test(const gchar *name, gchar **dir,
			       gchar **path)
{
	config_save_shutdown_cleanup();
	reset_general_updates_hook();
	*dir = setup_profile(name);
	*path = profile_path(*dir, "config");
	write_text(*path, general_config_text);
	read_config();
	config_persist_test_set_hook(general_updates_hook);
}

static void end_general_test(gchar *dir, gchar *path)
{
	reset_general_updates_hook();
	config_save_shutdown_cleanup();
	instance_identity_set_session(0);
	cfg.save_window_position = FALSE;
	cfg.enlarge_view_active = FALSE;
	g_free(path);
	teardown_profile(dir);
}

static void assert_config_value(const gchar *path, const gchar *section,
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

static void assert_config_missing(const gchar *path, const gchar *section,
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

static void test_coverviewerxp_interleaves_player_preference(void)
{
	gchar *dir;
	gchar *path;
	ConfigFile *other;
	CvrConfig config = { 0 };
	gint ack_pipe[2];
	gint release_pipe[2];
	gchar *value = NULL;

	begin_general_test("general-cvr-interleave", &dir, &path);
	cfg.save_window_position = TRUE;
	cfg.enlarge_view_active = FALSE;
	instance_identity_set_session(9);
	cvr_config_load(&config);
	config.window_x = 111;
	config.window_y = 222;
	config.has_recovery = FALSE;
	make_pipe(ack_pipe);
	make_pipe(release_pipe);
	hook_block_ack = ack_pipe[1];
	hook_block_release = release_pipe[0];
	hook_block_pending = TRUE;
	cvr_config_save(&config);
	g_assert_cmpint(read_byte(ack_pipe[0]), ==, 'b');
	other = xmms_cfg_open_file(path);
	g_assert_nonnull(other);
	xmms_cfg_write_boolean(other, "xmms", "dim_titlebar", TRUE);
	xmms_cfg_write_boolean(other, "coverviewerxp", "slideshow", TRUE);
	xmms_cfg_write_string(other, "future", "added", "yes");
	g_assert_true(xmms_cfg_write_file(other, path));
	xmms_cfg_free(other);
	write_byte(release_pipe[1], 'r');
	close(release_pipe[1]);
	close(ack_pipe[0]);
	g_assert_true(config_save_flush());
	assert_config_value(path, "coverviewerxp.session.9", "window_x",
			    "111");
	assert_config_value(path, "coverviewerxp.session.9", "window_y",
			    "222");
	assert_config_missing(path, "coverviewerxp.session.9",
			      "window_recovery_x");
	assert_config_value(path, "coverviewerxp", "slideshow", "TRUE");
	assert_config_value(path, "xmms", "dim_titlebar", "TRUE");
	assert_config_value(path, "future", "added", "yes");
	assert_config_value(path, "unrelated", "keep", "1");
	assert_config_value(path, "coverviewerxp", "unknown_shared",
			    "keep");
	cvr_config_save(&config);
	g_assert_true(config_save_flush());
	assert_config_value(path, "coverviewerxp", "slideshow", "TRUE");
	assert_config_value(path, "future", "added", "yes");
	g_assert_false(config_save_get_update("coverviewerxp", "slideshow",
					      &value));
	g_assert_null(value);
	cvr_config_clear(&config);
	end_general_test(dir, path);
}

static void test_coverviewerxp_failure_keeps_valid_file(void)
{
	gchar *dir;
	gchar *path;
	gchar *original;
	gchar *contents;
	gchar *value = NULL;
	CvrConfig config = { 0 };

	begin_general_test("general-cvr-failure", &dir, &path);
	cfg.save_window_position = TRUE;
	cfg.enlarge_view_active = FALSE;
	instance_identity_set_session(9);
	cvr_config_load(&config);
	config.window_x = 333;
	config.window_y = 444;
	original = read_text(path);
	hook_fail_rename = TRUE;
	xmms_cfg_lock_file();
	cvr_config_save(&config);
	xmms_cfg_unlock_file();
	g_assert_false(config_save_flush());
	g_assert_cmpint(hook_rename_attempts, ==, 1);
	contents = read_text(path);
	g_assert_cmpstr(contents, ==, original);
	g_free(contents);
	g_assert_true(config_save_get_update("coverviewerxp.session.9",
					     "window_x", &value));
	g_assert_cmpstr(value, ==, "333");
	g_free(value);
	value = NULL;
	config_save_retry();
	g_assert_true(config_save_flush());
	assert_config_value(path, "coverviewerxp.session.9", "window_x",
			    "333");
	assert_config_value(path, "coverviewerxp.session.9", "window_y",
			    "444");
	assert_config_value(path, "coverviewerxp", "slideshow", "FALSE");
	assert_config_value(path, "unrelated", "keep", "1");
	g_free(original);
	cvr_config_clear(&config);
	end_general_test(dir, path);
}

static void test_other_general_plugins_roundtrip(void)
{
	gchar *dir;
	gchar *path;
	ConfigFile *file;
	gchar *start = NULL, *after = NULL, *end = NULL;

	begin_general_test("general-plugin-roundtrip", &dir, &path);
	song_change_config_load(&start, &after, &end);
	g_free(after);
	after = g_strdup("changed");
	g_assert_true(song_change_config_save(start, after, end));
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	xmms_cfg_remove_key(file, "irman", "button_stop");
	g_assert_true(xmms_cfg_write_file(file, path));
	xmms_cfg_free(file);
	irapp_read_config();
	ircfg.device = g_strdup("/dev/generated1");
	irapp_save_config();
	g_assert_true(config_save_flush());
	joy_cfg.num_buttons = 2;
	joy_cfg.button_cmd = g_new0(int, 2);
	joyapp_read_config();
	joyapp_read_buttoncmd();
	joy_cfg.sens = 4321;
	joy_cfg.button_cmd[1] = 12;
	joyapp_save_config();
	g_assert_true(config_save_flush());

	assert_config_value(path, "song_change", "cmd_line", "first");
	assert_config_value(path, "song_change", "cmd_line_after",
			    "changed");
	assert_config_value(path, "song_change", "cmd_line_end", "third");
	assert_config_value(path, "song_change", "unknown", "keep");
	assert_config_value(path, "irman", "device", "/dev/generated1");
	assert_config_value(path, "irman", "codelen", "4");
	assert_config_value(path, "irman", "button0", "A");
	assert_config_missing(path, "irman", "button_stop");
	assert_config_value(path, "irman", "unknown", "keep");
	assert_config_value(path, "joystick", "device1",
			    "/dev/input/js9");
	assert_config_value(path, "joystick", "sensitivity", "4321");
	assert_config_value(path, "joystick", "button1", "9");
	assert_config_value(path, "joystick", "button2", "12");
	assert_config_value(path, "joystick", "unknown", "keep");
	assert_config_value(path, "unrelated", "keep", "1");
	g_free(joy_cfg.button_cmd);
	joy_cfg.button_cmd = NULL;
	joy_cfg.num_buttons = 0;
	g_free(start);
	g_free(after);
	g_free(end);
	end_general_test(dir, path);
}

void register_config_general_update_tests(void);
void register_config_general_update_tests(void)
{
	g_test_add_func("/config-sync/general-coverviewerxp-interleave",
			test_coverviewerxp_interleaves_player_preference);
	g_test_add_func("/config-sync/general-coverviewerxp-failure",
			test_coverviewerxp_failure_keeps_valid_file);
	g_test_add_func("/config-sync/general-plugins-roundtrip",
			test_other_general_plugins_roundtrip);
}
