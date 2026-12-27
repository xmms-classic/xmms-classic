/* Shared Xvfb player fixture for resize snapping tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef RESIZE_SNAP_FIXTURE_H
#define RESIZE_SNAP_FIXTURE_H

#include <X11/Xlib.h>
#include <glib.h>

#include "test-x11-capture.h"

typedef struct
{
	Display *display;
	GPid child;
	gchar *runtime_dir;
	Window main_win;
	Window eq_win;
	Window playlist_win;
	Window cvr_win;
} SnapFixture;

void snap_fixture_start(SnapFixture *f, const gchar *config,
			gboolean with_cvr);
void snap_fixture_stop(SnapFixture *f);
void snap_fixture_measure(Display *display, Window window,
			  TestWindowBox *box);
void snap_fixture_wait_box(Display *display, Window window,
			   const TestWindowBox *expect, guint timeout_ms);
void snap_fixture_pointer(Display *display, gint x, gint y);
void snap_fixture_button(Display *display, gboolean press);
void snap_fixture_press(Display *display, gint x, gint y);
void snap_fixture_drag_to(Display *display, gint x, gint y);
void snap_fixture_release(Display *display);

#endif
