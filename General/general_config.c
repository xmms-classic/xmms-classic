/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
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
#include "general_config.h"

#include <string.h>

#include "libxmms/xmms_paths.h"

ConfigFile *general_config_open_default(void)
{
	gchar *path = xmms_user_path("config");
	ConfigFile *file = xmms_cfg_open_file(path);

	g_free(path);
	if (!file)
		file = xmms_cfg_new();
	return file;
}

typedef struct
{
	gchar *section;
	gchar *key;
}
GeneralConfigRemoval;

static gchar *config_identity(const gchar *section, const gchar *key)
{
	return g_strdup_printf("%s\x1f%s", section, key);
}

static void removal_free(gpointer data)
{
	GeneralConfigRemoval *removal = data;

	if (!removal)
		return;
	g_free(removal->section);
	g_free(removal->key);
	g_free(removal);
}

static GHashTable *state_values(GeneralConfigState *state)
{
	if (!state->values)
		state->values = g_hash_table_new_full(g_str_hash, g_str_equal,
						      g_free, g_free);
	return state->values;
}

void general_config_state_reset(GeneralConfigState *state)
{
	if (!state)
		return;
	g_hash_table_remove_all(state_values(state));
}

void general_config_state_note_file(GeneralConfigState *state,
				    ConfigFile *file)
{
	GList *section_node;

	if (!state)
		return;
	general_config_state_reset(state);
	if (!file)
		return;
	for (section_node = file->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			gchar *identity = config_identity(section->name,
							  line->key);

			g_hash_table_replace(state->values, identity,
					     g_strdup(line->value));
		}
	}
}

void general_config_state_note_defaults(GeneralConfigState *state,
					ConfigFile *file)
{
	GList *section_node;

	if (!state || !file)
		return;
	for (section_node = file->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			gchar *identity = config_identity(section->name,
							  line->key);
			gpointer old_value;

			if (!g_hash_table_lookup_extended(state_values(state),
							  identity, NULL,
							  &old_value))
				g_hash_table_replace(state->values, identity,
						     g_strdup(line->value));
			else
				g_free(identity);
		}
	}
}

void general_config_update_init(GeneralConfigUpdate *update)
{
	update->file = xmms_cfg_new();
	update->removals = g_ptr_array_new_with_free_func(removal_free);
}

void general_config_update_clear(GeneralConfigUpdate *update)
{
	if (!update)
		return;
	xmms_cfg_free(update->file);
	g_ptr_array_free(update->removals, TRUE);
	update->file = NULL;
	update->removals = NULL;
}

void general_config_update_remove(GeneralConfigUpdate *update,
				  const gchar *section, const gchar *key)
{
	GeneralConfigRemoval *removal;

	if (!update || !section || !key)
		return;
	removal = g_new0(GeneralConfigRemoval, 1);
	removal->section = g_strdup(section);
	removal->key = g_strdup(key);
	g_ptr_array_add(update->removals, removal);
}

static gboolean desired_has_key(ConfigFile *file, const gchar *section,
				const gchar *key)
{
	GList *section_node;

	for (section_node = file->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *entry = section_node->data;
		GList *line_node;

		if (strcmp(entry->name, section) != 0)
			continue;
		for (line_node = entry->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;

			if (strcmp(line->key, key) == 0)
				return TRUE;
		}
	}
	return FALSE;
}

gboolean general_config_state_apply(GeneralConfigState *state,
				    GeneralConfigUpdate *update)
{
	GHashTable *values;
	GArray *changes;
	GList *section_node;
	guint i;
	gboolean ok;

	if (!state || !update || !update->file)
		return FALSE;
	values = state_values(state);
	changes = g_array_new(FALSE, FALSE, sizeof (XmmsCfgChange));
	for (section_node = update->file->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			gchar *identity = config_identity(section->name,
							  line->key);
			gpointer old_value;
			gboolean found;

			found = g_hash_table_lookup_extended(values, identity,
							     NULL,
							     &old_value);
			if (!found ||
			    g_strcmp0((const gchar *) old_value,
				      line->value) != 0)
			{
				XmmsCfgChange change = {
					section->name, line->key, line->value
				};

				g_array_append_val(changes, change);
			}
			g_free(identity);
		}
	}
	for (i = 0; i < update->removals->len; i++)
	{
		GeneralConfigRemoval *removal =
			g_ptr_array_index(update->removals, i);
		gchar *identity = config_identity(removal->section,
						  removal->key);

		if (g_hash_table_contains(values, identity) &&
		    !desired_has_key(update->file, removal->section,
				     removal->key))
		{
			XmmsCfgChange change = {
				removal->section, removal->key, NULL
			};

			g_array_append_val(changes, change);
		}
		g_free(identity);
	}
	ok = changes->len == 0 ||
		xmms_cfg_apply_default_changes(
			(const XmmsCfgChange *) changes->data, changes->len);
	if (ok)
	{
		for (i = 0; i < changes->len; i++)
		{
			XmmsCfgChange *change = &g_array_index(changes,
							       XmmsCfgChange, i);
			gchar *identity = config_identity(change->section,
							  change->key);

			if (change->value)
				g_hash_table_replace(values, identity,
						     g_strdup(change->value));
			else
			{
				g_hash_table_remove(values, identity);
				g_free(identity);
			}
		}
	}
	g_array_free(changes, TRUE);
	return ok;
}
