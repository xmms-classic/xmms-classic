/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMMS_TEST_WINDOW_RECOVERY_E2E_SUPPORT_H
#define XMMS_TEST_WINDOW_RECOVERY_E2E_SUPPORT_H

#include <X11/Xlib.h>
#include <glib.h>

#include "test-spawn-common.h"

typedef struct
{
	gint x, y, width, height;
}
Box;

gboolean wr_e2e_measure(Display *display, Window window, Box *box);
void wr_e2e_write_config(const gchar *home, const gchar *content);
GPid wr_e2e_spawn_player(const gchar *home);
void wr_e2e_quit_cleanly(GPid child, const gchar *phase);
void wr_e2e_trigger_bring_into_view(Display *display, Window main_window);
void wr_e2e_wait_settled_boxes(Display *display, const Window wins[4],
			       Box out[4]);

#endif
