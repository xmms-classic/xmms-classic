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

#ifndef XMMS_WINDOW_POSITIONS_H
#define XMMS_WINDOW_POSITIONS_H

#include "window_geometry.h"
#include "window_recovery.h"
#include "libxmms/configfile.h"
#include <gtk/gtk.h>

#define WINDOW_POSITION_ROLE_COUNT 4

typedef struct
{
	gboolean recovery_present;
	gint recovery_x, recovery_y;
	gchar *monitor;
	gboolean relative;
	gint rel_x, rel_y;
	gint hint_x, hint_y;
	gboolean hint_valid;
	gchar *recovery_monitor;
	gboolean recovery_relative;
	gint recovery_rel_x, recovery_rel_y;
	gint recovery_hint_x, recovery_hint_y;
	gboolean recovery_hint_valid;
}
WindowPositionMeta;

struct Config;

void window_positions_read_config(ConfigFile *file, struct Config *cfg);
void window_positions_write_config(ConfigFile *file, const struct Config *cfg);
void window_positions_write_config_tracked(ConfigFile *file,
					   const struct Config *cfg,
					   WindowConfigRemoveFunc remove,
					   gpointer data);
void window_positions_meta_clear(WindowPositionMeta *meta);
void window_positions_set_display(struct Config *cfg,
				  WindowRecoveryRole role, gint x, gint y);
void window_positions_get_display(const struct Config *cfg,
				  WindowRecoveryRole role,
				  gint *x, gint *y);
void window_positions_record_configure(struct Config *cfg,
				       WindowRecoveryRole role,
				       gint x, gint y, gboolean moving);
void window_positions_record_move(struct Config *cfg,
				  WindowRecoveryRole role, gint x, gint y);
void window_positions_record_recovery(struct Config *cfg,
				      WindowRecoveryRole role,
				      gint x, gint y);
void window_positions_clear_recovery(struct Config *cfg,
				     WindowRecoveryRole role);
void window_positions_resolve_intended(struct Config *cfg);
void window_positions_remember_intended(struct Config *cfg,
					WindowRecoveryRole role);
void window_positions_remember_intended_scaled(struct Config *cfg,
					       WindowRecoveryRole role,
					       gint dx, gint dy);
void window_positions_resolve_recoveries(struct Config *cfg);
void window_positions_register_hooks(void);
gboolean window_positions_record_skinned(struct Config *cfg,
					 gint skinned_role,
					 GtkWidget *window,
					 gint x, gint y);

#endif
