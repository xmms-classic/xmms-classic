/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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
#include <glib.h>
#include <string.h>
#include <strings.h>

#include "eq_presets.h"
#include "eq_presets_internal.h"

static void eqp_free_preset(EqPreset * preset)
{
	g_free(preset->name);
	g_free(preset->group);
	g_free(preset);
}

gboolean eqp_group_matches(const EqPreset * preset, const gchar * group)
{
	return preset->group && !strcasecmp(preset->group, group);
}

static gint eqp_group_cmp(gconstpointer a, gconstpointer b)
{
	return strcasecmp((const gchar *) a, (const gchar *) b);
}

GList *eqp_store_groups(const EqPresetStore * store)
{
	GList *groups = NULL;
	GList *node;

	g_return_val_if_fail(store != NULL, NULL);

	for (node = eqp_store_presets(store); node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (preset->group &&
		    !g_list_find_custom(groups, preset->group, eqp_group_cmp))
			groups = g_list_prepend(groups,
						g_strdup(preset->group));
	}

	return g_list_sort(groups, eqp_group_cmp);
}

static gboolean eqp_seed_match(const EqPreset * preset, const EqPreset * seed)
{
	gint i;

	if (strcasecmp(preset->name, seed->name))
		return FALSE;
	if (preset->preamp - seed->preamp > 0.01f ||
	    seed->preamp - preset->preamp > 0.01f)
		return FALSE;
	for (i = 0; i < EQP_BANDS; i++)
	{
		if (preset->bands[i] - seed->bands[i] > 0.01f ||
		    seed->bands[i] - preset->bands[i] > 0.01f)
			return FALSE;
	}
	return TRUE;
}

/* One-time migration for profiles written before groups existed: a
 * preset with no stored group whose name and values match the Winamp
 * seed table joins the Winamp group. Only runs on files without the
 * Grouped marker, so dissolving the group sticks across restarts. */
void eqp_apply_seed_groups(GList * list)
{
	GList *seeds = NULL;
	GList *node;

	for (node = list; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;
		GList *seed;

		if (preset->group)
			continue;
		if (!seeds)
			seeds = eqp_winamp_historical_presets();
		for (seed = seeds; seed; seed = g_list_next(seed))
		{
			if (!eqp_seed_match(preset, seed->data))
				continue;
			preset->group = g_strdup(EQP_WINAMP_GROUP);
			break;
		}
	}
	g_list_free_full(seeds, (GDestroyNotify) eqp_free_preset);
}

gchar *eqp_group_name_for_file(const gchar * path)
{
	gchar *base, *cut;

	if (!path || !path[0])
		return g_strdup("");
	base = g_path_get_basename(path);
	cut = strrchr(base, '.');
	if (cut && cut != base)
		*cut = '\0';
	return base;
}

gchar *eqp_track_preset_path(const gchar * track, const gchar * extension)
{
	return g_strdup_printf("%s.%s", track ? track : "",
			       extension ? extension : "");
}

gchar *eqp_directory_preset_path(const gchar * track,
				 const gchar * default_file)
{
	gchar *directory, *path;

	directory = g_path_get_dirname(track ? track : "");
	path = g_strdup_printf("%s/%s", directory,
			       default_file ? default_file : "");
	g_free(directory);
	return path;
}

gboolean eqp_track_is_local(const gchar * track)
{
	const gchar *scheme, *slash;

	if (!track)
		return FALSE;
	scheme = strstr(track, "://");
	slash = strchr(track, '/');
	return !(scheme && (!slash || scheme < slash));
}

void eqp_store_set_group(EqPresetStore * store, const gchar * name,
			 const gchar * group)
{
	EqPreset *preset;

	g_return_if_fail(store != NULL);
	g_return_if_fail(name != NULL);

	if (!(preset = eqp_store_find(store, FALSE, name)))
		return;

	g_free(preset->group);
	preset->group = (group && group[0]) ? g_strdup(group) : NULL;
	eqp_store_commit(store);
}

gboolean eqp_store_rename_group(EqPresetStore * store, const gchar * old,
				const gchar * new)
{
	GList *node;
	gboolean found = FALSE;
	gboolean exists = FALSE;

	g_return_val_if_fail(store != NULL, FALSE);
	g_return_val_if_fail(old != NULL, FALSE);
	if (!new || !new[0])
		return FALSE;

	for (node = eqp_store_presets(store); node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (eqp_group_matches(preset, old))
			found = TRUE;
		if (eqp_group_matches(preset, new))
			exists = TRUE;
	}
	/* A case-only rename (Mine -> MINE) always reports exists via the
	 * same members that set found: relabel them to the new casing. */
	if (!found || (exists && strcasecmp(old, new)))
		return FALSE;

	for (node = eqp_store_presets(store); node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (eqp_group_matches(preset, old))
		{
			g_free(preset->group);
			preset->group = g_strdup(new);
		}
	}
	eqp_store_commit(store);

	return TRUE;
}

void eqp_store_dissolve_group(EqPresetStore * store, const gchar * name)
{
	GList *node;

	g_return_if_fail(store != NULL);
	g_return_if_fail(name != NULL);

	for (node = eqp_store_presets(store); node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (eqp_group_matches(preset, name))
		{
			g_free(preset->group);
			preset->group = NULL;
		}
	}
	eqp_store_commit(store);
}
