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

#ifndef XMMS_TEST_SCALE_SEAMS_SUPPORT_H
#define XMMS_TEST_SCALE_SEAMS_SUPPORT_H

#include <X11/Xlib.h>
#include <glib.h>

enum { MAIN_BOX, EQ_BOX, CVR_BOX, PL_BOX };

typedef struct
{
	gint x, y, width, height;
	gboolean viewable;
} Box;

typedef struct
{
	gint scale, ox, oy;
	gboolean main_top, cover_right, snap, eq_linked;
	gboolean cover_enabled, auto_hide, player_shaded;
	gint cover_w, cover_h, cover_gap;
	gint playlist_skin_w;
} Layout;

typedef struct
{
	GPid child;
	gchar *display_name, *runtime_dir, *log_path;
	Display *display;
	Window wins[4];
} Fixture;

void measure_window(Display *display, Window window, Box *box);
void assert_boxes(Fixture *f, const Box want[4]);
void wait_boxes(Fixture *f, const Box want[4]);
void expected_layout(const Layout *l, gint scale, Box out[4]);
void expected_enlarged_default(gint scale, gboolean eq_linked,
			       gboolean pl_shaded, Box out[4]);
gchar *layout_config(const Layout *l);
gchar *shaded_config(void);
gchar *unlinked_config(void);
void start_fixture(Fixture *f, const gchar *config, gboolean cover);
void start_fresh_fixture(Fixture *f, gboolean cover);
void restart_fixture(Fixture *f, gboolean cover);
void quit_fixture(Fixture *f);
void stop_fixture(Fixture *f);
void toggle_scale(Fixture *f, const Box want[4]);
void send_scale_toggle_key(Fixture *f);
void click_main_button(Fixture *f, const Box *main_box,
		       gint logical_x, gint logical_y);
void write_track_with_cover(Fixture *f, gchar **wav_out);
void run_control_helper(Fixture *f, const gchar *wav_path);

#endif
