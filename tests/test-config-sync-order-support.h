#ifndef XMMS_TEST_CONFIG_SYNC_ORDER_SUPPORT_H
#define XMMS_TEST_CONFIG_SYNC_ORDER_SUPPORT_H

#include <sys/types.h>

#include <glib.h>

#include "xmms/config_order.h"

extern const gchar order_initial_config[];

typedef struct
{
	pid_t pid;
	gint to_child;
	gint from_child;
	gint release_fd;
}
SyncChild;

SyncChild order_spawn_child(gint slot, gboolean fail_once,
			    gboolean block_first_save);
void order_child_edit_snap(SyncChild *child, gint value);
void order_child_edit_dim(SyncChild *child, gboolean value);
void order_child_edit_curve(SyncChild *child, gint variant);
void order_child_edit_enlarge(SyncChild *child, gboolean value);
void order_child_sync_enlarge(SyncChild *child, gboolean value);
gint order_child_save_flush(SyncChild *child);
void order_child_save_start(SyncChild *child);
void order_child_save_blocked_start(SyncChild *child);
void order_child_release_blocked(SyncChild *child);
gint order_child_flush_result(SyncChild *child);
gint order_child_retry_flush(SyncChild *child);
void order_child_stop(SyncChild *child);
void order_child_continue(SyncChild *child);
void order_child_close(SyncChild *child);
gint order_lock_dir(const gchar *dir);
void order_assert_config_int(const gchar *path, const gchar *key,
			     gint expected);
ConfigEditOrder *order_journal_order(const gchar *path, const gchar *section,
				     const gchar *key);
void order_write_peer_state(const gchar *path, gint value,
			    const ConfigEditOrder *order);

#endif
