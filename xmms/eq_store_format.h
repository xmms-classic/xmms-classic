/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef EQ_STORE_FORMAT_H
#define EQ_STORE_FORMAT_H

#include <glib.h>

#include "libxmms/configfile.h"

#define EQ_GAIN_FORMAT_DB_V1_VALUE "db-v1"
#define EQ_GAIN_FORMAT_CONFIG_KEY "equalizer_gain_format"
#define EQ_GAIN_FORMAT_PRESET_KEY "GainFormat"
#define EQ_STORE_BACKUP_SUFFIX ".pre-db-v1.bak"

typedef enum
{
	EQ_GAIN_FORMAT_ABSENT,
	EQ_GAIN_FORMAT_DB_V1,
	EQ_GAIN_FORMAT_UNKNOWN
}
EqGainFormat;

typedef enum
{
	EQ_GAIN_VALUE_MISSING,
	EQ_GAIN_VALUE_VALID,
	EQ_GAIN_VALUE_INVALID
}
EqGainValueResult;

EqGainFormat eq_store_format_read(ConfigFile * cfg, const gchar * section,
				  const gchar * key,
				  gchar ** unknown_value);
EqGainValueResult eq_store_read_number(ConfigFile * cfg,
				       const gchar * section,
				       const gchar * key, gdouble * out);
EqGainValueResult eq_store_read_gain(ConfigFile * cfg, const gchar * section,
				     const gchar * key, gboolean legacy,
				     gfloat * out);
void eq_store_write_gain(ConfigFile * cfg, const gchar * section,
			 const gchar * key, gfloat db);
gchar *eq_store_backup_path(const gchar * filename);
gboolean eq_store_ensure_backup(const gchar * filename, gchar ** error);
#ifdef XMMS_EQ_STORE_TEST_HOOK
typedef gboolean (*EqStoreBackupHook)(const gchar * filename);
void eq_store_test_set_backup_hook(EqStoreBackupHook hook);
#endif
gboolean eq_store_write_file_atomic(const gchar * filename,
				    const gchar * contents, gsize length,
				    gchar ** error);
gchar *eq_store_config_serialize(ConfigFile * cfg, gsize * length);
gboolean eq_store_write_config_atomic(ConfigFile * cfg,
				      const gchar * filename,
				      gchar ** error);

#endif
