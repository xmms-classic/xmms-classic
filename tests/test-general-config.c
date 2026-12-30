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
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

#include "xmms/main.h"
#include "xmms/instance_identity.h"
#include "General/coverviewerxp/cvr_config.h"
#include "General/song_change/song_change_config.h"
#include "General/ir/ir.h"
#include "General/joystick/joy_config.h"

Config cfg;

typedef struct
{
	gchar *dir;
	gchar *path;
}
Fixture;

static Fixture fixture_new(const gchar *contents)
{
	Fixture fixture;
	gboolean written;

	fixture.dir = g_dir_make_tmp("xmms-general-config-XXXXXX", NULL);
	g_assert_nonnull(fixture.dir);
	g_setenv("XMMS_USER_DIR", fixture.dir, TRUE);
	fixture.path = g_build_filename(fixture.dir, "config", NULL);
	written = g_file_set_contents(fixture.path, contents, -1, NULL);
	g_assert_true(written);
	return fixture;
}

static void fixture_free(Fixture *fixture)
{
	g_remove(fixture->path);
	g_rmdir(fixture->dir);
	g_free(fixture->path);
	g_free(fixture->dir);
	g_unsetenv("XMMS_USER_DIR");
}

static ConfigFile *fixture_open(const Fixture *fixture)
{
	ConfigFile *file = xmms_cfg_open_file(fixture->path);

	g_assert_nonnull(file);
	return file;
}

static void fixture_write(const Fixture *fixture, ConfigFile *file)
{
	g_assert_true(xmms_cfg_write_file(file, fixture->path));
	xmms_cfg_free(file);
}

static void assert_string(ConfigFile *file, const gchar *section,
			  const gchar *key, const gchar *expected)
{
	gchar *value = NULL;

	g_assert_true(xmms_cfg_read_string(file, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void assert_int(ConfigFile *file, const gchar *section,
		       const gchar *key, gint expected)
{
	gint value = G_MININT;

	g_assert_true(xmms_cfg_read_int(file, (gchar *) section,
					(gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
}

static void assert_missing(ConfigFile *file, const gchar *section,
			   const gchar *key)
{
	gchar *value = NULL;

	g_assert_false(xmms_cfg_read_string(file, (gchar *) section,
					    (gchar *) key, &value));
	g_assert_null(value);
}

static const gchar coverviewerxp_config[] =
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
	"[coverviewerxp.session.7]\n"
	"window_width=360\n"
	"window_height=360\n"
	"window_x=20\n"
	"window_y=30\n"
	"window_recovery_x=40\n"
	"window_recovery_y=50\n"
	"unknown_session=keep\n"
	"[unrelated]\n"
	"keep=1\n";

static void test_coverviewerxp_roundtrip_and_removal(void)
{
	Fixture fixture = fixture_new(coverviewerxp_config);
	CvrConfig config = { 0 };
	ConfigFile *file;

	cfg.save_window_position = TRUE;
	cfg.enlarge_view_active = FALSE;
	instance_identity_set_session(7);
	cvr_config_load(&config);
	g_assert_cmpint(config.window_x, ==, 20);
	g_assert_cmpint(config.window_y, ==, 30);
	g_assert_true(config.has_recovery);
	config.window_x = 111;
	config.window_y = 222;
	config.has_recovery = FALSE;
	cvr_config_save(&config);

	file = fixture_open(&fixture);
	assert_int(file, "coverviewerxp.session.7", "window_x", 111);
	assert_int(file, "coverviewerxp.session.7", "window_y", 222);
	assert_missing(file, "coverviewerxp.session.7", "window_recovery_x");
	assert_missing(file, "coverviewerxp.session.7", "window_recovery_y");
	assert_string(file, "coverviewerxp", "slideshow", "FALSE");
	assert_string(file, "coverviewerxp", "unknown_shared", "keep");
	assert_string(file, "coverviewerxp.session.7", "unknown_session",
		      "keep");
	assert_string(file, "unrelated", "keep", "1");
	xmms_cfg_free(file);
	cvr_config_clear(&config);
	instance_identity_set_session(0);
	cfg.save_window_position = FALSE;
	fixture_free(&fixture);
}

static void test_coverviewerxp_unchanged_save_keeps_newer_profile(void)
{
	Fixture fixture = fixture_new(coverviewerxp_config);
	CvrConfig config = { 0 };
	ConfigFile *file;

	cfg.save_window_position = TRUE;
	cfg.enlarge_view_active = FALSE;
	instance_identity_set_session(7);
	cvr_config_load(&config);
	file = fixture_open(&fixture);
	xmms_cfg_write_boolean(file, "coverviewerxp", "slideshow", TRUE);
	xmms_cfg_write_string(file, "future", "added", "yes");
	fixture_write(&fixture, file);
	cvr_config_save(&config);

	file = fixture_open(&fixture);
	assert_string(file, "coverviewerxp", "slideshow", "TRUE");
	assert_string(file, "future", "added", "yes");
	assert_string(file, "coverviewerxp", "unknown_shared", "keep");
	xmms_cfg_free(file);
	cvr_config_clear(&config);
	instance_identity_set_session(0);
	cfg.save_window_position = FALSE;
	fixture_free(&fixture);
}

static const gchar song_change_config_text[] =
	"[song_change]\n"
	"cmd_line=first\n"
	"cmd_line_after=second\n"
	"cmd_line_end=third\n"
	"unknown=keep\n"
	"[unrelated]\n"
	"keep=1\n";

static void test_song_change_roundtrip_and_unchanged_removal(void)
{
	Fixture fixture = fixture_new(song_change_config_text);
	ConfigFile *file;
	gchar *start = NULL, *after = NULL, *end = NULL;

	song_change_config_load(&start, &after, &end);
	g_assert_cmpstr(start, ==, "first");
	g_assert_cmpstr(after, ==, "second");
	g_assert_cmpstr(end, ==, "third");
	g_free(after);
	after = g_strdup("changed");
	g_assert_true(song_change_config_save(start, after, end));

	file = fixture_open(&fixture);
	assert_string(file, "song_change", "cmd_line", "first");
	assert_string(file, "song_change", "cmd_line_after", "changed");
	assert_string(file, "song_change", "cmd_line_end", "third");
	assert_string(file, "song_change", "unknown", "keep");
	xmms_cfg_free(file);

	file = fixture_open(&fixture);
	xmms_cfg_remove_key(file, "song_change", "cmd_line_end");
	fixture_write(&fixture, file);
	g_assert_true(song_change_config_save(start, after, end));
	file = fixture_open(&fixture);
	assert_missing(file, "song_change", "cmd_line_end");
	assert_string(file, "song_change", "cmd_line_after", "changed");
	assert_string(file, "unrelated", "keep", "1");
	xmms_cfg_free(file);
	g_free(start);
	g_free(after);
	g_free(end);
	fixture_free(&fixture);
}

static const gchar ir_config_text[] =
	"[irman]\n"
	"device=/dev/generated0\n"
	"codelen=4\n"
	"button0=A\n"
	"playlist0=1\n"
	"button_play=PLAY\n"
	"button_stop=STOP\n"
	"unknown=keep\n"
	"[unrelated]\n"
	"keep=1\n";

static void test_infrared_roundtrip_and_unchanged_value(void)
{
	Fixture fixture = fixture_new(ir_config_text);
	ConfigFile *file;

	irapp_read_config();
	g_assert_cmpstr(ircfg.device, ==, "/dev/generated0");
	g_assert_cmpint(ircfg.codelen, ==, 4);
	g_assert_cmpstr(ircfg.button[0], ==, "A");
	g_assert_cmpstr(ircfg.button_play, ==, "PLAY");
	file = fixture_open(&fixture);
	xmms_cfg_write_string(file, "irman", "button_stop", "EXTERNAL");
	fixture_write(&fixture, file);
	ircfg.device = g_strdup("/dev/generated1");
	irapp_save_config();

	file = fixture_open(&fixture);
	assert_string(file, "irman", "device", "/dev/generated1");
	assert_string(file, "irman", "codelen", "4");
	assert_string(file, "irman", "button0", "A");
	assert_string(file, "irman", "button_stop", "EXTERNAL");
	assert_string(file, "irman", "unknown", "keep");
	assert_string(file, "unrelated", "keep", "1");
	xmms_cfg_free(file);
	fixture_free(&fixture);
}

static const gchar joystick_config_text[] =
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

static void test_joystick_roundtrip_and_unchanged_value(void)
{
	Fixture fixture = fixture_new(joystick_config_text);
	ConfigFile *file;

	joy_cfg.num_buttons = 2;
	joy_cfg.button_cmd = g_new0(int, 2);
	joyapp_read_config();
	joyapp_read_buttoncmd();
	g_assert_cmpstr(joy_cfg.device_1, ==, "/dev/input/js9");
	g_assert_cmpint(joy_cfg.sens, ==, 1234);
	g_assert_cmpint(joy_cfg.button_cmd[1], ==, 10);
	file = fixture_open(&fixture);
	xmms_cfg_write_string(file, "joystick", "device2",
			      "/dev/input/external");
	fixture_write(&fixture, file);
	joy_cfg.sens = 4321;
	joy_cfg.button_cmd[1] = 12;
	joyapp_save_config();

	file = fixture_open(&fixture);
	assert_string(file, "joystick", "device1", "/dev/input/js9");
	assert_string(file, "joystick", "device2", "/dev/input/external");
	assert_string(file, "joystick", "sensitivity", "4321");
	assert_string(file, "joystick", "button1", "9");
	assert_string(file, "joystick", "button2", "12");
	assert_string(file, "joystick", "unknown", "keep");
	assert_string(file, "unrelated", "keep", "1");
	xmms_cfg_free(file);
	g_free(joy_cfg.button_cmd);
	joy_cfg.button_cmd = NULL;
	joy_cfg.num_buttons = 0;
	fixture_free(&fixture);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/general-config/coverviewerxp-roundtrip",
			test_coverviewerxp_roundtrip_and_removal);
	g_test_add_func("/general-config/coverviewerxp-unchanged-save",
			test_coverviewerxp_unchanged_save_keeps_newer_profile);
	g_test_add_func("/general-config/song-change-roundtrip",
			test_song_change_roundtrip_and_unchanged_removal);
	g_test_add_func("/general-config/infrared-roundtrip",
			test_infrared_roundtrip_and_unchanged_value);
	g_test_add_func("/general-config/joystick-roundtrip",
			test_joystick_roundtrip_and_unchanged_value);
	return g_test_run();
}
