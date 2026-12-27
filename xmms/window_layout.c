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

static gboolean layout_rects_touch(const WindowRect *a, const WindowRect *b)
{
	gboolean touch_x = a->x + a->width == b->x ||
		b->x + b->width == a->x;
	gboolean touch_y = a->y + a->height == b->y ||
		b->y + b->height == a->y;
	gboolean overlap_x = a->x <= b->x + b->width &&
		b->x <= a->x + a->width;
	gboolean overlap_y = a->y <= b->y + b->height &&
		b->y <= a->y + a->height;

	return (touch_x && overlap_y) || (touch_y && overlap_x);
}

static gint axis_shift(gint start, gint extent, gint wa_start, gint wa_extent)
{
	gint wa_end = wa_start + wa_extent;

	if (wa_extent <= 0 || extent <= 0)
		return 0;
	if (extent <= wa_extent)
	{
		if (start < wa_start)
			return wa_start - start;
		if (start + extent > wa_end)
			return wa_end - (start + extent);
		return 0;
	}
	if (start < wa_start)
		return wa_start - start;
	if (start >= wa_end)
		return (wa_end - 1) - start;
	return 0;
}

void window_layout_fit_workarea(WindowRect *rects, const gboolean *present,
				gint count, const WindowRect *group_rects,
				const WindowRect *workarea)
{
	gint parent[8];
	gint i, j;

	g_return_if_fail(rects != NULL && present != NULL);
	g_return_if_fail(count > 0 && count <= 8);
	if (!workarea || workarea->width <= 0 || workarea->height <= 0)
		return;
	if (!group_rects)
		group_rects = rects;
	for (i = 0; i < count; i++)
		parent[i] = i;
	for (i = 0; i < count; i++)
	{
		if (!present[i])
			continue;
		for (j = i + 1; j < count; j++)
		{
			gint k;

			if (!present[j] ||
			    !layout_rects_touch(&group_rects[i],
						&group_rects[j]))
				continue;
			{
				gint root = parent[i];

				parent[j] = root;
				for (k = j + 1; k < count; k++)
					if (parent[k] == j)
						parent[k] = root;
			}
		}
	}
	for (i = 0; i < count; i++)
	{
		gint min_x = G_MAXINT, min_y = G_MAXINT;
		gint max_x = G_MININT, max_y = G_MININT;
		gint dx, dy, root;

		if (!present[i])
			continue;
		root = parent[i];
		for (j = 0; j < count; j++)
		{
			if (!present[j] || parent[j] != root)
				continue;
			min_x = MIN(min_x, rects[j].x);
			min_y = MIN(min_y, rects[j].y);
			max_x = MAX(max_x, rects[j].x + rects[j].width);
			max_y = MAX(max_y, rects[j].y + rects[j].height);
		}
		if (min_x > max_x)
			continue;
		dx = axis_shift(min_x, max_x - min_x, workarea->x,
				workarea->width);
		dy = axis_shift(min_y, max_y - min_y, workarea->y,
				workarea->height);
		if (dx == 0 && dy == 0)
			continue;
		for (j = 0; j < count; j++)
		{
			if (!present[j] || parent[j] != root)
				continue;
			rects[j].x += dx;
			rects[j].y += dy;
		}
	}
}
static void layout_clear_other_scales(gint keep_scale)
{
	gint s;

	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
		if (s != keep_scale)
			memset(&layout_states[s], 0,
			       sizeof (layout_states[s]));
}

static gboolean layout_sync_edit(gint scale, const WindowRect *actual,
				 const gboolean *present)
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
static gchar *layout_key(const gchar *role, gint scale, const gchar *kind)
{
	return g_strdup_printf("layout_%s_%d_%s", role, scale, kind);
}

static void read_pair_named(ConfigFile *file, const gchar *role, gint scale,
			    const gchar *xkind, const gchar *ykind,
			    gint *x, gint *y, gboolean *ok)
{
	gchar *kx = layout_key(role, scale, xkind);
	gchar *ky = layout_key(role, scale, ykind);

	*ok = xmms_cfg_read_int(file, "xmms", kx, x) &&
		xmms_cfg_read_int(file, "xmms", ky, y);
	g_free(kx);
	g_free(ky);
}
void window_layout_read_config(ConfigFile *file)
{
	gint s, i;

	window_layout_reset();
	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
	{
		gchar *valid_key = g_strdup_printf("layout_valid_%d", s);
		gboolean valid = FALSE;

		if (!xmms_cfg_read_boolean(file, "xmms", valid_key, &valid) ||
		    !valid)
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
	gchar *kx = layout_key(role, scale, xkind);
	gchar *ky = layout_key(role, scale, ykind);

	xmms_cfg_write_int(file, "xmms", kx, x);
	xmms_cfg_write_int(file, "xmms", ky, y);
	g_free(kx);
	g_free(ky);
}

static void remove_role(ConfigFile *file, const gchar *role, gint scale)
{
	static const gchar *kinds[4] = {
		"x", "y", "display_x", "display_y"
	};
	gint i;

	for (i = 0; i < 4; i++)
	{
		gchar *key = layout_key(role, scale, kinds[i]);

		xmms_cfg_remove_key(file, "xmms", key);
		g_free(key);
	}
}
void window_layout_write_config(ConfigFile *file)
{
	gint s, i;

	for (s = 1; s <= XMMS_SKIN_MAX_SCALE; s++)
	{
		gchar *valid_key = g_strdup_printf("layout_valid_%d", s);
		WindowLayoutScaleState *state = &layout_states[s];

		if (!state->valid)
		{
			xmms_cfg_remove_key(file, "xmms", valid_key);
			g_free(valid_key);
			for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
				remove_role(file, role_names[i], s);
			continue;
		}
		xmms_cfg_write_boolean(file, "xmms", valid_key, TRUE);
		g_free(valid_key);
		for (i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++)
		{
			const gchar *role = role_names[i];
			WindowLayoutSlot *slot = &state->slots[i];

			if (!slot->present)
			{
				remove_role(file, role, s);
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
void window_layout_plan_scale(gint old_scale, gint new_scale,
			      const WindowRect *actual,
			      const gboolean *present,
			      const gint *new_width, const gint *new_height,
			      const WindowRect *workarea,
			      WindowRect *out_rects, gboolean *out_present)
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
	edited = layout_sync_edit(old_scale, actual, present);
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
	window_layout_fit_workarea(shown, out_present,
				   WINDOW_LAYOUT_ROLE_COUNT,
				   group_source, workarea);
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

void window_layout_sync(gint scale, const WindowRect *actual,
			const gboolean *present)
{
	layout_sync_edit(scale, actual, present);
}