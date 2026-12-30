/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_CONFIG_PERSIST_H
#define XMMS_CONFIG_PERSIST_H

#include <glib.h>

typedef struct ConfigPersistFileOps ConfigPersistFileOps;

struct ConfigPersistFileOps
{
	gboolean (*target_mode)(gpointer data, const gchar *filename,
				guint *mode);
	gint (*create_temp)(gpointer data, const gchar *filename,
			    gchar **temp_path);
	gboolean (*chmod_fd)(gpointer data, gint fd, guint mode);
	gssize (*write_fd)(gpointer data, gint fd, const gchar *buffer,
			   gsize length);
	gboolean (*fsync_fd)(gpointer data, gint fd);
	gboolean (*close_fd)(gpointer data, gint fd);
	gboolean (*rename_path)(gpointer data, const gchar *from,
				const gchar *to);
	gboolean (*fsync_parent)(gpointer data, const gchar *filename);
	void (*remove_path)(gpointer data, const gchar *path);
	gboolean (*resolve_target)(gpointer data, const gchar *filename,
				   gchar **resolved);
	void (*lock)(gpointer data);
	void (*unlock)(gpointer data);
	gboolean (*lock_target)(gpointer data, const gchar *filename,
				gchar **error);
	void (*unlock_target)(gpointer data, const gchar *filename);
};

const ConfigPersistFileOps *config_persist_default_file_ops(void);
#ifdef XMMS_CONFIG_PERSIST_TEST_HOOK
typedef gboolean (*ConfigPersistTestHook)(const gchar *phase,
					  const gchar *filename);
void config_persist_test_set_hook(ConfigPersistTestHook hook);
gboolean config_persist_test_run_hook(const gchar *phase,
				      const gchar *filename);
#endif
gboolean config_persist_write_atomic(const ConfigPersistFileOps *ops,
				     gpointer ops_data,
				     const gchar *filename,
				     const gchar *buffer, gsize length,
				     gchar **error);

typedef struct ConfigPersistWriter ConfigPersistWriter;
typedef gchar *(*ConfigPersistSerializeFunc)(gpointer snapshot,
					     gsize *length);
typedef void (*ConfigPersistFreeFunc)(gpointer snapshot);
typedef void (*ConfigPersistNotifyFunc)(gpointer data);
typedef void (*ConfigPersistCompleteFunc)(gpointer data, gpointer snapshot,
					  gboolean ok, const gchar *error);
typedef gchar *(*ConfigPersistErrorFunc)(gpointer snapshot);
typedef gboolean (*ConfigPersistPostWriteFunc)(gpointer data,
					       const gchar *filename,
					       gpointer snapshot, gboolean ok,
					       gchar **error);

#define CONFIG_PERSIST_RETRY_BASE_MS 250
#define CONFIG_PERSIST_RETRY_MAX_MS 4000

guint config_persist_backoff_delay_ms(guint base_ms, guint max_ms,
				      guint attempt);
ConfigPersistWriter *config_persist_writer_new(
	const ConfigPersistFileOps *ops, gpointer ops_data,
	ConfigPersistSerializeFunc serialize,
	ConfigPersistFreeFunc free_snapshot);
void config_persist_writer_free(ConfigPersistWriter *writer);
void config_persist_writer_set_retry_policy(ConfigPersistWriter *writer,
					    guint base_ms, guint max_ms);
void config_persist_writer_set_notify(ConfigPersistWriter *writer,
				      ConfigPersistNotifyFunc notify,
				      gpointer data);
void config_persist_writer_set_complete(ConfigPersistWriter *writer,
					ConfigPersistCompleteFunc complete,
					gpointer data);
void config_persist_writer_set_error_detail(ConfigPersistWriter *writer,
					    ConfigPersistErrorFunc detail);
void config_persist_writer_set_post_write(ConfigPersistWriter *writer,
					  ConfigPersistPostWriteFunc post,
					  gpointer data);
void config_persist_writer_submit(ConfigPersistWriter *writer,
				  const gchar *filename, gpointer snapshot);
void config_persist_writer_shutdown_begin(ConfigPersistWriter *writer);
gboolean config_persist_writer_retry(ConfigPersistWriter *writer);
gboolean config_persist_writer_flush(ConfigPersistWriter *writer);
gboolean config_persist_writer_pending(ConfigPersistWriter *writer);
gboolean config_persist_writer_writing(ConfigPersistWriter *writer);
gboolean config_persist_writer_last_ok(ConfigPersistWriter *writer);
gchar *config_persist_writer_dup_error(ConfigPersistWriter *writer);

#endif
