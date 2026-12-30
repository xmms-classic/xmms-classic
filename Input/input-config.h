/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_INPUT_CONFIG_H
#define XMMS_INPUT_CONFIG_H

#include <glib.h>
#include <libxmms/configfile.h>

typedef struct
{
	GArray *changes;
	GPtrArray *owned;
}
InputConfigUpdate;

static inline void input_config_update_init(InputConfigUpdate *update)
{
	update->changes = g_array_new(FALSE, FALSE, sizeof (XmmsCfgChange));
	update->owned = g_ptr_array_new_with_free_func(g_free);
}

static inline void input_config_update_add(InputConfigUpdate *update,
					   const gchar *section,
					   const gchar *key, gchar *value)
{
	gchar *section_copy = g_strdup(section);
	gchar *key_copy = g_strdup(key);
	XmmsCfgChange change = { section_copy, key_copy, value };

	g_ptr_array_add(update->owned, section_copy);
	g_ptr_array_add(update->owned, key_copy);
	if (value)
		g_ptr_array_add(update->owned, value);
	g_array_append_val(update->changes, change);
}

static inline void input_config_update_set_string(InputConfigUpdate *update,
						  const gchar *section,
						  const gchar *key,
						  const gchar *value)
{
	if (!value)
		return;
	input_config_update_add(update, section, key, g_strdup(value));
}

static inline void input_config_update_set_bool(InputConfigUpdate *update,
						const gchar *section,
						const gchar *key,
						gboolean value)
{
	input_config_update_set_string(update, section, key,
				       value ? "TRUE" : "FALSE");
}

static inline void input_config_update_set_int(InputConfigUpdate *update,
					       const gchar *section,
					       const gchar *key,
					       gint value)
{
	input_config_update_add(update, section, key,
				g_strdup_printf("%d", value));
}

static inline void input_config_update_remove(InputConfigUpdate *update,
					      const gchar *section,
					      const gchar *key)
{
	input_config_update_add(update, section, key, NULL);
}

static inline gboolean input_config_update_apply(InputConfigUpdate *update)
{
	gboolean ok = xmms_cfg_apply_default_changes(
		(const XmmsCfgChange *) update->changes->data,
		update->changes->len);

	g_array_free(update->changes, TRUE);
	g_ptr_array_free(update->owned, TRUE);
	return ok;
}

#endif
