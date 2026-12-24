/* Shared CoverViewerXP resize-sequence benchmark driver.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef CVR_RESIZE_BENCH_H
#define CVR_RESIZE_BENCH_H

#include <glib.h>

void cvr_bench_run_resize_sequence(gint steps, gint cover_px, gdouble *elapsed_ms);

#endif
