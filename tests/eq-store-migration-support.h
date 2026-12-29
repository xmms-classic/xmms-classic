/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef TEST_EQ_STORE_MIGRATION_SUPPORT_H
#define TEST_EQ_STORE_MIGRATION_SUPPORT_H

#include <glib.h>

#include "xmms/main.h"
#include "xmms/skin.h"

extern Config cfg;
extern Skin *skin;
extern gchar *runtime_root;

void remove_tree(const gchar *path);
gchar *setup_profile(const gchar *name);
void teardown_profile(gchar *dir);
gchar *profile_path(const gchar *dir, const gchar *name);
void write_text(const gchar *path, const gchar *text);
gchar *read_text(const gchar *path);
gchar *backup_path(const gchar *path);

void test_preset_migration_restart_and_backup(void);
void test_preset_concurrent_migration_preserves_newer(void);
void test_preset_interrupted_save_recovers(void);
void test_external_preset_changes_only_on_save(void);
void test_preset_gap_recovers_and_blocks_auto_migration(void);
void test_preset_shutdown_replacement(void);
void test_preset_shutdown_failure_keeps_valid_file(void);

#endif
