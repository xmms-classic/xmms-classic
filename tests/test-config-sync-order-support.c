/*
 * Support for shared configuration edit ordering tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "test-config-sync-order-support.h"
#include "xmms/config_persist.h"
#include "xmms/config_save.h"
#include "xmms/instance_identity.h"
#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "libxmms/configfile.h"

const gchar order_initial_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"dim_titlebar=FALSE\n"
	"snap_distance=10\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"player_x=40\nplayer_y=50\nplaylist_x=40\nplaylist_y=180\n"
	"equalizer_x=330\nequalizer_y=50\n"
	"[xmms.session.1]\n"
	"player_x=650\nplayer_y=420\nplaylist_x=650\nplaylist_y=550\n"
	"equalizer_x=950\nequalizer_y=420\n"
	"[unrelated]\n"
	"keep=1\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

enum
{
	CHILD_READY = 1,
	CHILD_ACK,
	CHILD_SAVED,
	CHILD_BLOCKED,
	CHILD_FLUSHED,
	CMD_EDIT_SNAP = 10,
	CMD_EDIT_DIM,
	CMD_EDIT_CURVE,
	CMD_EDIT_FONT_SCALE,
	CMD_EDIT_ENLARGE,
	CMD_SYNC_ENLARGE,
	CMD_SAVE_FLUSH,
	CMD_FLUSH,
	CMD_RETRY_FLUSH,
	CMD_EXIT
};

typedef struct
{
	gint tag;
	gint value;
}
ChildMsg;

static gint child_fail_remaining;
static gboolean child_block_pending;
static gint child_block_out;
static gint child_block_in;

static void write_msg(gint fd, gint tag, gint value);
void equalizerwin_set_values(gfloat preamp, const gfloat bands[10]);

static gboolean child_order_hook(const gchar *phase, const gchar *filename)
{
	gchar *base;
	gboolean is_config;

	if (g_str_equal(phase, "before-lock") && child_block_pending)
	{
		base = g_path_get_basename(filename);
		is_config = g_strcmp0(base, "config") == 0;
		g_free(base);
		if (is_config)
		{
			gchar byte;
			gssize got;

			child_block_pending = FALSE;
			write_msg(child_block_out, CHILD_BLOCKED, 0);
			do
				got = read(child_block_in, &byte, 1);
			while (got < 0 && errno == EINTR);
			return TRUE;
		}
	}
	if (g_str_equal(phase, "rename") && child_fail_remaining > 0)
	{
		base = g_path_get_basename(filename);
		is_config = g_strcmp0(base, "config") == 0;
		g_free(base);
		if (is_config)
		{
			child_fail_remaining--;
			return FALSE;
		}
	}
	return TRUE;
}

static void write_msg(gint fd, gint tag, gint value)
{
	ChildMsg msg = { tag, value };
	gssize written = write(fd, &msg, sizeof (msg));

	g_assert_cmpint(written, ==, sizeof (msg));
}

static gboolean read_msg(gint fd, ChildMsg *msg)
{
	gsize done = 0;

	while (done < sizeof (*msg))
	{
		gssize got = read(fd, (gchar *) msg + done, sizeof (*msg) - done);

		if (got <= 0)
			return FALSE;
		done += (gsize) got;
	}
	return TRUE;
}

static void child_loop(gint slot, gint in_fd, gint out_fd)
{
	ChildMsg msg;

	signal(SIGPIPE, SIG_IGN);
	g_log_set_always_fatal((GLogLevelFlags) 0);
	instance_identity_set_session(slot);
	read_config();
	write_msg(out_fd, CHILD_READY, 0);
	while (read_msg(in_fd, &msg))
	{
		gint ok = 1;

		switch (msg.tag)
		{
		case CMD_EDIT_SNAP:
			cfg.snap_distance = (guint) msg.value;
			config_save_note_local("xmms", "snap_distance");
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		case CMD_EDIT_DIM:
			cfg.dim_titlebar = msg.value != 0;
			config_save_note_local("xmms", "dim_titlebar");
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		case CMD_EDIT_CURVE:
		{
			gfloat preamp;
			gfloat bands[10];
			gint i;

			if (msg.value == 1)
			{
				preamp = 1.5f;
				for (i = 0; i < 10; i++)
					bands[i] = 0.5f * (i + 1);
			}
			else
			{
				preamp = -2.25f;
				for (i = 0; i < 10; i++)
					bands[i] = -0.25f * (i + 1);
			}
			equalizerwin_set_values(preamp, bands);
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		}
		case CMD_EDIT_FONT_SCALE:
			if (msg.value < 0)
				playlist_font_scale_from_config = FALSE;
			else
			{
				playlist_font_scale_from_config = TRUE;
				cfg.playlist_font_scale = msg.value;
			}
			config_save_note_local("xmms", "playlist_font_scale");
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		case CMD_EDIT_ENLARGE:
			cfg.skin_enlarge = msg.value != 0;
			config_save_note_local("xmms", "skin_enlarge");
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		case CMD_SYNC_ENLARGE:
			cfg.skin_enlarge = msg.value != 0;
			config_save_note_external("xmms", "skin_enlarge",
						  msg.value ? "TRUE" : "FALSE");
			write_msg(out_fd, CHILD_ACK, 0);
			break;
		case CMD_SAVE_FLUSH:
			save_config();
			write_msg(out_fd, CHILD_SAVED, 0);
			ok = config_save_flush() ? 1 : 0;
			write_msg(out_fd, CHILD_FLUSHED, ok);
			break;
		case CMD_FLUSH:
			ok = config_save_flush() ? 1 : 0;
			write_msg(out_fd, CHILD_FLUSHED, ok);
			break;
		case CMD_RETRY_FLUSH:
			config_save_retry();
			ok = config_save_flush() ? 1 : 0;
			write_msg(out_fd, CHILD_FLUSHED, ok);
			break;
		case CMD_EXIT:
			config_save_shutdown_cleanup();
			_exit(0);
		}
	}
	_exit(0);
}

SyncChild order_spawn_child(gint slot, gboolean fail_once,
			    gboolean block_first_save)
{
	SyncChild child;
	gint to_child[2];
	gint from_child[2];
	gint release_pipe[2] = { -1, -1 };
	ChildMsg msg;

	gint made_to_child;
	gint made_from_child;
	gint made_release = 0;

	config_save_shutdown_cleanup();
	made_to_child = pipe(to_child);
	made_from_child = pipe(from_child);
	if (block_first_save)
		made_release = pipe(release_pipe);
	g_assert_cmpint(made_to_child, ==, 0);
	g_assert_cmpint(made_from_child, ==, 0);
	if (block_first_save)
		g_assert_cmpint(made_release, ==, 0);
	child.pid = fork();
	g_assert_cmpint(child.pid, >=, 0);
	if (child.pid == 0)
	{
		close(to_child[1]);
		close(from_child[0]);
		if (block_first_save)
		{
			close(release_pipe[1]);
			child_block_pending = TRUE;
			child_block_out = from_child[1];
			child_block_in = release_pipe[0];
		}
		if (fail_once || block_first_save)
		{
			child_fail_remaining = fail_once ? 1 : 0;
			config_persist_test_set_hook(child_order_hook);
		}
		child_loop(slot, to_child[0], from_child[1]);
	}
	close(to_child[0]);
	close(from_child[1]);
	child.to_child = to_child[1];
	child.from_child = from_child[0];
	child.release_fd = -1;
	if (block_first_save)
	{
		close(release_pipe[0]);
		child.release_fd = release_pipe[1];
	}
	g_assert_true(read_msg(child.from_child, &msg));
	g_assert_cmpint(msg.tag, ==, CHILD_READY);
	return child;
}

static void expect_tag(SyncChild *child, gint tag, gint *value)
{
	ChildMsg msg;

	g_assert_true(read_msg(child->from_child, &msg));
	g_assert_cmpint(msg.tag, ==, tag);
	if (value)
		*value = msg.value;
}

static void child_send(SyncChild *child, gint tag, gint value)
{
	write_msg(child->to_child, tag, value);
}

void order_child_edit_snap(SyncChild *child, gint value)
{
	child_send(child, CMD_EDIT_SNAP, value);
	expect_tag(child, CHILD_ACK, NULL);
}

void order_child_edit_dim(SyncChild *child, gboolean value)
{
	child_send(child, CMD_EDIT_DIM, value ? 1 : 0);
	expect_tag(child, CHILD_ACK, NULL);
}

void order_child_edit_curve(SyncChild *child, gint variant)
{
	child_send(child, CMD_EDIT_CURVE, variant);
	expect_tag(child, CHILD_ACK, NULL);
}

void order_child_edit_enlarge(SyncChild *child, gboolean value)
{
	child_send(child, CMD_EDIT_ENLARGE, value ? 1 : 0);
	expect_tag(child, CHILD_ACK, NULL);
}

void order_child_sync_enlarge(SyncChild *child, gboolean value)
{
	child_send(child, CMD_SYNC_ENLARGE, value ? 1 : 0);
	expect_tag(child, CHILD_ACK, NULL);
}

void order_child_save_start(SyncChild *child)
{
	child_send(child, CMD_SAVE_FLUSH, 0);
	expect_tag(child, CHILD_SAVED, NULL);
}

gint order_child_flush_result(SyncChild *child)
{
	gint ok = 0;

	expect_tag(child, CHILD_FLUSHED, &ok);
	return ok;
}

void order_child_save_blocked_start(SyncChild *child)
{
	gboolean saw_saved = FALSE;
	gboolean saw_blocked = FALSE;
	ChildMsg msg;

	child_send(child, CMD_SAVE_FLUSH, 0);
	while (!saw_saved || !saw_blocked)
	{
		g_assert_true(read_msg(child->from_child, &msg));
		if (msg.tag == CHILD_SAVED)
			saw_saved = TRUE;
		else if (msg.tag == CHILD_BLOCKED)
			saw_blocked = TRUE;
		else
			g_assert_cmpint(msg.tag, ==, CHILD_BLOCKED);
	}
}

void order_child_release_blocked(SyncChild *child)
{
	gchar byte = 'r';
	gssize written;

	g_assert_cmpint(child->release_fd, >=, 0);
	written = write(child->release_fd, &byte, 1);
	g_assert_cmpint(written, ==, 1);
	close(child->release_fd);
	child->release_fd = -1;
}

gint order_child_save_flush(SyncChild *child)
{
	order_child_save_start(child);
	return order_child_flush_result(child);
}

gint order_child_retry_flush(SyncChild *child)
{
	gint ok = 0;

	child_send(child, CMD_RETRY_FLUSH, 0);
	expect_tag(child, CHILD_FLUSHED, &ok);
	return ok;
}

void order_child_stop(SyncChild *child)
{
	gint killed = kill(child->pid, SIGSTOP);

	g_assert_cmpint(killed, ==, 0);
}

void order_child_continue(SyncChild *child)
{
	gint killed = kill(child->pid, SIGCONT);

	g_assert_cmpint(killed, ==, 0);
}

void order_child_close(SyncChild *child)
{
	if (child->release_fd >= 0)
	{
		close(child->release_fd);
		child->release_fd = -1;
	}
	child_send(child, CMD_EXIT, 0);
	close(child->to_child);
	close(child->from_child);
	{
		pid_t reaped = waitpid(child->pid, NULL, 0);

		g_assert_cmpint(reaped, ==, child->pid);
	}
}

gint order_lock_dir(const gchar *dir)
{
	gint fd = open(dir, O_RDONLY | O_CLOEXEC);
	gint locked;

	g_assert_cmpint(fd, >=, 0);
	locked = flock(fd, LOCK_EX);
	g_assert_cmpint(locked, ==, 0);
	return fd;
}

void order_assert_config_int(const gchar *path, const gchar *key,
			     gint expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gint value = G_MININT;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_int(file, "xmms", (gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
}

ConfigEditOrder *order_journal_order(const gchar *path, const gchar *section,
				     const gchar *key)
{
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	ConfigFile *journal = xmms_cfg_open_file(journal_path);
	GHashTable *orders = config_edit_order_journal_read(journal);
	const ConfigEditOrder *order = config_edit_order_table_get(
		orders, section, key);
	ConfigEditOrder *copy = config_edit_order_copy(order);

	if (journal)
		xmms_cfg_free(journal);
	g_hash_table_destroy(orders);
	g_free(journal_path);
	return copy;
}

void order_write_peer_state(const gchar *path, gint value,
			    const ConfigEditOrder *order)
{
	ConfigFile *config = xmms_cfg_open_file((gchar *) path);
	ConfigFile *journal = xmms_cfg_open_file((gchar *) path);
	GHashTable *orders = config_edit_order_table_new();
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	gchar *text = g_strdup_printf("%d", value);

	g_assert_nonnull(config);
	xmms_cfg_write_string(config, "xmms", "snap_distance", text);
	g_assert_true(xmms_cfg_write_file(config, (gchar *) path));
	xmms_cfg_free(config);
	g_assert_nonnull(journal);
	xmms_cfg_write_string(journal, "xmms", "snap_distance", text);
	config_edit_order_table_put_max(orders, "xmms", "snap_distance",
					order);
	config_edit_order_journal_write(journal, orders);
	g_assert_true(xmms_cfg_write_file(journal, journal_path));
	g_hash_table_destroy(orders);
	xmms_cfg_free(journal);
	g_free(text);
	g_free(journal_path);
}
