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

#include "window_layout.h"
#include "instance_identity.h"
#include "util_scale.h"
#include <string.h>

typedef struct
{
	gboolean present;
	WindowRect desired;
	WindowRect shown;
}
WindowLayoutSlot;

typedef struct
{
	gboolean valid;
	WindowLayoutSlot slots[WINDOW_LAYOUT_ROLE_COUNT];
}
WindowLayoutScaleState;

static WindowLayoutScaleState layout_states[XMMS_SKIN_MAX_SCALE + 1];

static const gchar *role_names[WINDOW_LAYOUT_ROLE_COUNT] = {
	"player", "equalizer", "playlist", "cover"
};

static void layout_clear_other_scales(gint keep_scale)
{
	gint s;

	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
		if (s != keep_scale)
			memset(&layout_states[s], 0,
			       sizeof (layout_states[s]));
}

static gboolean layout_sync_edit(gint scale, const WindowRect *actual,
				 const gboolean *present,
				 const gboolean *recovered)
{
	WindowLayoutScaleState *state;
	gboolean size_changed = FALSE, pos_changed = FALSE;
	gboolean presence_changed = FALSE, edited;
	gint i;

	if (scale < 1 || scale > XMMS_SKIN_MAX_SCALE)
		return FALSE;
	state = &layout_states[scale];
	if (!state->valid)
	{
		state->valid = TRUE;
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		{
			state->slots[i].present = present[i];
			if (present[i])
			{
				state->slots[i].desired = actual[i];
				state->slots[i].shown = actual[i];
			}
			else
			{
				memset(&state->slots[i].desired, 0,
				       sizeof (WindowRect));
				memset(&state->slots[i].shown, 0,
				       sizeof (WindowRect));
			}
		}
		return FALSE;
	}
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		WindowLayoutSlot *slot = &state->slots[i];

		if (present[i] != slot->present)
		{
			presence_changed = TRUE;
			continue;
		}
		if (!present[i])
			continue;
		if (actual[i].width != slot->shown.width ||
		    actual[i].height != slot->shown.height)
			size_changed = TRUE;
		if (actual[i].x != slot->shown.x ||
		    actual[i].y != slot->shown.y)
			if (!recovered || !recovered[i])
				pos_changed = TRUE;
	}
	edited = size_changed || pos_changed || presence_changed;
	if (!edited)
		return FALSE;
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		WindowLayoutSlot *slot = &state->slots[i];

		if (!present[i])
		{
			slot->present = FALSE;
			continue;
		}
		if (!slot->present)
		{
			slot->desired = actual[i];
		}
		else if (recovered && recovered[i])
		{
			slot->desired.width = actual[i].width;
			slot->desired.height = actual[i].height;
		}
		else if (size_changed)
		{
			slot->desired.x += actual[i].x - slot->shown.x;
			slot->desired.y += actual[i].y - slot->shown.y;
			slot->desired.width = actual[i].width;
			slot->desired.height = actual[i].height;
		}
		else if (pos_changed &&
			 (actual[i].x != slot->shown.x ||
			  actual[i].y != slot->shown.y))
		{
			slot->desired = actual[i];
		}
		else
		{
			slot->desired.width = actual[i].width;
			slot->desired.height = actual[i].height;
		}
		slot->present = TRUE;
		slot->shown = actual[i];
	}
	layout_clear_other_scales(scale);
	return TRUE;
}
void window_layout_reset(void)
{
	memset(layout_states, 0, sizeof (layout_states));
}

void window_layout_forget_scale(gint scale)
{
	if (scale < 1 || scale > XMMS_SKIN_MAX_SCALE)
		return;
	memset(&layout_states[scale], 0, sizeof (layout_states[scale]));
}

void window_layout_default_slots(gint scale, const WindowRect *workarea,
				 const gboolean *visible,
				 WindowRect out_rects[4])
{
	gboolean all_visible[WINDOW_LAYOUT_ROLE_COUNT];
	WindowRect fallback;
	const WindowRect *wa = workarea;
	gint s = MAX(scale, 1);
	gint block_w = 550 * s, block_h = 464 * s;
	gint x, y, i;

	if (!wa)
	{
		fallback = (WindowRect) { 0, 0, block_w, block_h };
		wa = &fallback;
	}
	if (!visible)
	{
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
			all_visible[i] = TRUE;
		visible = all_visible;
	}
	x = CLAMP(wa->x + (wa->width - block_w) / 2, wa->x,
		  MAX(wa->x, wa->x + wa->width - block_w));
	y = CLAMP(wa->y + (wa->height - block_h) / 2, wa->y,
		  MAX(wa->y, wa->y + wa->height - block_h));
	out_rects[WINDOW_LAYOUT_ROLE_PLAYER] =
		(WindowRect) { x, y, 275 * s, 116 * s };
	out_rects[WINDOW_LAYOUT_ROLE_EQUALIZER] =
		(WindowRect) { x, y + 116 * s, 275 * s, 116 * s };
	out_rects[WINDOW_LAYOUT_ROLE_PLAYLIST] =
		(WindowRect) { x, y + 232 * s, 550 * s, 232 * s };
	out_rects[WINDOW_LAYOUT_ROLE_COVER] =
		(WindowRect) { x + 275 * s, y, 275 * s, 232 * s };
	window_layout_fit_workarea(out_rects, visible,
				   WINDOW_LAYOUT_ROLE_COUNT, out_rects, wa);
}
static gchar *layout_key(const gchar *role, gint scale, const gchar *kind)
{
	return g_strdup_printf("layout_%s_%d_%s", role, scale, kind);
}

static void read_pair_named(ConfigFile *file, const gchar *role, gint scale,
			    const gchar *xkind, const gchar *ykind,
			    gint *x, gint *y, gboolean *ok)
{
	const gchar *section = instance_identity_config_section();
	gchar *kx = layout_key(role, scale, xkind);
	gchar *ky = layout_key(role, scale, ykind);

	*ok = xmms_cfg_read_int(file, (gchar *) section, kx, x) &&
		xmms_cfg_read_int(file, (gchar *) section, ky, y);
	g_free(kx);
	g_free(ky);
}
void window_layout_read_config(ConfigFile *file)
{
	const gchar *section = instance_identity_config_section();
	gint s, i;

	window_layout_reset();
	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
	{
		gchar *valid_key = g_strdup_printf("layout_valid_%d", s);
		gboolean valid = FALSE;

		if (!xmms_cfg_read_boolean(file, (gchar *) section,
					   valid_key, &valid) || !valid)
		{
			g_free(valid_key);
			continue;
		}
		g_free(valid_key);
		layout_states[s].valid = TRUE;
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		{
			const gchar *role = role_names[i];
			WindowLayoutSlot *slot = &layout_states[s].slots[i];
			gboolean ok = FALSE;

			read_pair_named(file, role, s, "x", "y",
					&slot->desired.x,
					&slot->desired.y, &ok);
			if (!ok)
				continue;
			slot->present = TRUE;
			slot->shown = slot->desired;
			read_pair_named(file, role, s, "display_x",
					"display_y",
					&slot->shown.x, &slot->shown.y,
					&ok);
			if (!ok)
				slot->shown.x = slot->desired.x,
					slot->shown.y = slot->desired.y;
		}
	}
}

static void write_pair_named(ConfigFile *file, const gchar *role, gint scale,
			     const gchar *xkind, const gchar *ykind,
			     gint x, gint y)
{
	const gchar *section = instance_identity_config_section();
	gchar *kx = layout_key(role, scale, xkind);
	gchar *ky = layout_key(role, scale, ykind);

	xmms_cfg_write_int(file, (gchar *) section, kx, x);
	xmms_cfg_write_int(file, (gchar *) section, ky, y);
	g_free(kx);
	g_free(ky);
}

static void remove_layout_key(ConfigFile *file, const gchar *key,
			      WindowConfigRemoveFunc remove, gpointer data)
{
	const gchar *section = instance_identity_config_section();

	if (remove)
		remove(section, key, data);
	xmms_cfg_remove_key(file, (gchar *) section, key);
}

static void remove_role(ConfigFile *file, const gchar *role, gint scale,
			WindowConfigRemoveFunc remove, gpointer data)
{
	static const gchar *kinds[4] = {
		"x", "y", "display_x", "display_y"
	};
	gint i;

	for (i = 0; i < 4; i++)
	{
		gchar *key = layout_key(role, scale, kinds[i]);

		remove_layout_key(file, key, remove, data);
		g_free(key);
	}
}

void window_layout_write_config_tracked(ConfigFile *file,
					WindowConfigRemoveFunc remove,
					gpointer data)
{
	const gchar *section = instance_identity_config_section();
	gint s, i;

	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
	{
		gchar *valid_key = g_strdup_printf("layout_valid_%d", s);
		WindowLayoutScaleState *state = &layout_states[s];

		if (!state->valid)
		{
			remove_layout_key(file, valid_key, remove, data);
			g_free(valid_key);
			for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
				remove_role(file, role_names[i], s, remove, data);
			continue;
		}
		xmms_cfg_write_boolean(file, (gchar *) section, valid_key, TRUE);
		g_free(valid_key);
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		{
			const gchar *role = role_names[i];
			WindowLayoutSlot *slot = &state->slots[i];

			if (!slot->present)
			{
				remove_role(file, role, s, remove, data);
				continue;
			}
			write_pair_named(file, role, s, "x", "y",
					 slot->desired.x, slot->desired.y);
			write_pair_named(file, role, s, "display_x",
					 "display_y",
					 slot->shown.x, slot->shown.y);
		}
	}
}

void window_layout_write_config(ConfigFile *file)
{
	window_layout_write_config_tracked(file, NULL, NULL);
}

gboolean window_layout_state_valid(gint scale)
{
	return scale >= 1 && scale <= XMMS_SKIN_MAX_SCALE &&
		layout_states[scale].valid;
}

gboolean window_layout_load_shown(gint scale, WindowRect rects[4],
				  gboolean present[4])
{
	WindowLayoutScaleState *state;
	gint i;

	if (scale < 1 || scale > XMMS_SKIN_MAX_SCALE)
		return FALSE;
	state = &layout_states[scale];
	if (!state->valid)
		return FALSE;
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		present[i] = state->slots[i].present;
		if (present[i])
			rects[i] = state->slots[i].shown;
		else
			memset(&rects[i], 0, sizeof (WindowRect));
	}
	return TRUE;
}

void window_layout_apply_sizes(gint scale, const WindowRect rects[4],
			       const gboolean present[4])
{
	WindowLayoutScaleState *state;
	gint i;

	if (scale < 1 || scale > XMMS_SKIN_MAX_SCALE)
		return;
	state = &layout_states[scale];
	if (!state->valid)
		return;
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		WindowLayoutSlot *slot = &state->slots[i];

		if (!present[i] || !slot->present)
			continue;
		slot->desired.width = rects[i].width;
		slot->desired.height = rects[i].height;
		slot->shown.width = rects[i].width;
		slot->shown.height = rects[i].height;
	}
}
void window_layout_plan_scale_areas(gint old_scale, gint new_scale,
				    const WindowRect *actual,
				    const gboolean *present,
				    const gint *new_width,
				    const gint *new_height,
				    const WindowRect *workareas,
				    WindowRect *out_rects,
				    gboolean *out_present)
{
	WindowLayoutScaleState *old_state, *target;
	WindowRect target_desired[WINDOW_LAYOUT_ROLE_COUNT];
	WindowRect group_source[WINDOW_LAYOUT_ROLE_COUNT];
	WindowRect shown[WINDOW_LAYOUT_ROLE_COUNT];
	gboolean edited, cached;
	gint i;

	if (old_scale < 1 || old_scale > XMMS_SKIN_MAX_SCALE ||
	    new_scale < 1 || new_scale > XMMS_SKIN_MAX_SCALE)
		return;
	edited = layout_sync_edit(old_scale, actual, present, NULL);
	old_state = &layout_states[old_scale];
	target = &layout_states[new_scale];
	cached = target->valid && !edited;
	if (cached)
	{
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		{
			out_present[i] = target->slots[i].present;
			if (out_present[i])
				out_rects[i] = target->slots[i].shown;
			else
				memset(&out_rects[i], 0,
				       sizeof (WindowRect));
		}
		return;
	}
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		out_present[i] = old_state->slots[i].present;
		target_desired[i] = old_state->slots[i].desired;
		group_source[i] = old_state->slots[i].desired;
	}
	window_geometry_scale_layout(target_desired, new_width, new_height,
				     out_present, WINDOW_LAYOUT_ROLE_COUNT,
				     (gdouble) new_scale / old_scale);
	memcpy(shown, target_desired, sizeof (shown));
	window_layout_fit_workareas(shown, out_present,
				    WINDOW_LAYOUT_ROLE_COUNT, group_source,
				    workareas);
	memset(target, 0, sizeof (*target));
	target->valid = TRUE;
	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
	{
		target->slots[i].present = out_present[i];
		if (!out_present[i])
		{
			memset(&out_rects[i], 0, sizeof (WindowRect));
			continue;
		}
		target->slots[i].desired = target_desired[i];
		target->slots[i].shown = shown[i];
		out_rects[i] = shown[i];
	}
}

void window_layout_plan_scale(gint old_scale, gint new_scale,
			      const WindowRect *actual,
			      const gboolean *present,
			      const gint *new_width, const gint *new_height,
			      const WindowRect *workarea,
			      WindowRect *out_rects, gboolean *out_present)
{
	WindowRect areas[WINDOW_LAYOUT_ROLE_COUNT];
	gint i;

	for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		areas[i] = *workarea;
	window_layout_plan_scale_areas(old_scale, new_scale, actual, present,
				       new_width, new_height, areas,
				       out_rects, out_present);
}

void window_layout_sync_roles(gint scale, const WindowRect *actual,
			      const gboolean *present,
			      const gboolean *recovered)
{
	layout_sync_edit(scale, actual, present, recovered);
}

void window_layout_sync(gint scale, const WindowRect *actual,
			const gboolean *present)
{
	layout_sync_edit(scale, actual, present, NULL);
}