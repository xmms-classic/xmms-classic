/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#ifndef TEST_CVR_UPGRADE_E2E_H
#define TEST_CVR_UPGRADE_E2E_H

#include <glib.h>
#include <X11/Xlib.h>

#include "test-spawn-common.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"
#include "../xmms/cvr_default.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

typedef struct
{
	gint x, y, w, h;
	gboolean visible;
} WinRect;

typedef struct
{
	WinRect main_r;
	WinRect eq_r;
	WinRect pl_r;
	WinRect cvr_r;
	gboolean cvr_present;
} WinSet;


Display *open_test_display(void);
gboolean rects_equal(const WinRect *a, const WinRect *b);
gboolean sets_equal(const WinSet *a, const WinSet *b);
void sample_windows(Display *d, WinSet *out);
gboolean wait_stable_set(Display *d, gboolean want_eq, gboolean want_pl,
			 gboolean want_cvr, WinSet *out);
gboolean wait_stable_set_vis(Display *d, gboolean want_main, gboolean want_eq,
			     gboolean want_pl, gboolean want_cvr, WinSet *out);
gboolean wait_cvr_size(Display *d, gint w, gint h);
void write_user_config(const gchar *user_dir, const gchar *contents);
ConfigFile *open_config(const gchar *user_dir);
void save_config_file(ConfigFile *file, const gchar *user_dir);
GPid spawn_player(const gchar *root, const gchar *user_dir);
void quit_cleanly(GPid child);
CvrUpgradeRect to_upgrade_rect(const WinRect *r);
void check_cvr_saved_geometry(const gchar *user_dir, gint x, gint y,
			      gint w, gint h);
void cvr_test_add_scale_cases(void);

#endif
