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
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "config_persist.h"
#include "eq_gain.h"
#include "eq_presets.h"
#include "eq_presets_internal.h"
#include "eq_presets_store_internal.h"
#include "eq_store_format.h"

typedef struct
{
	const gchar *rel;
	gboolean manual;
	ConfigPersistWriter *writer;
	gboolean blocked_unknown;
	gboolean damaged;
	gboolean failed_notified;
}
EqPresetFile;

struct EqPresetStore
{
	GList *presets;
	GList *auto_presets;
	EqPresetFile manual_file;
	EqPresetFile automatic_file;
};


static gchar *store_error_detail(gpointer data)
{
	EqStoreSnapshot *snapshot = data;

	return g_strdup(snapshot->serialize_error);
}

static void store_writer_complete(gpointer data, gpointer snapshot,
				  gboolean ok, const gchar * error)
{
	EqPresetFile *file = data;

	(void) snapshot;
	if (!ok && !file->failed_notified)
	{
		file->failed_notified = TRUE;
		g_warning("Failed to save equalizer preset store %s: %s",
			  file->rel, error ? error : "write failed");
	}
	if (ok)
		file->failed_notified = FALSE;
}

static void ensure_writer(EqPresetFile * file)
{
	if (file->writer)
		return;
	file->writer = config_persist_writer_new(
		config_persist_default_file_ops(), NULL,
		eqp_store_snapshot_serialize, eqp_store_snapshot_free);
	config_persist_writer_set_complete(file->writer,
					   store_writer_complete, file);
	config_persist_writer_set_error_detail(file->writer,
					       store_error_detail);
}

static EqPresetFile *store_file(EqPresetStore * store, gboolean automatic)
{
	return automatic ? &store->automatic_file : &store->manual_file;
}

static GList **store_list_ptr(EqPresetStore * store, gboolean automatic)
{
	return automatic ? &store->auto_presets : &store->presets;
}

static void store_submit(EqPresetStore * store, gboolean automatic,
			 gboolean migration)
{
	EqPresetFile *file = store_file(store, automatic);
	EqStoreSnapshot *snapshot;

	if (file->blocked_unknown)
	{
		g_warning("Preserving equalizer preset store %s with "
			  "unsupported gain format", file->rel);
		return;
	}
	ensure_writer(file);
	snapshot = g_new0(EqStoreSnapshot, 1);
	snapshot->presets = eqp_copy_presets(*store_list_ptr(store,
							    automatic));
	snapshot->filename = xmms_user_path(file->rel);
	snapshot->migration = migration;
	snapshot->manual = file->manual;
	config_persist_writer_submit(file->writer, snapshot->filename,
				      snapshot);
}

static void load_store_file(EqPresetStore * store, gboolean automatic)
{
	EqPresetFile *file = store_file(store, automatic);
	GList **target = store_list_ptr(store, automatic);
	gchar *filename = xmms_user_path(file->rel);
	gboolean exists = g_file_test(filename, G_FILE_TEST_IS_REGULAR) ||
		g_file_test(filename, G_FILE_TEST_IS_SYMLINK);
	ConfigFile *cfgfile = xmms_cfg_open_file(filename);
	EqPresetParsed parsed;
	gboolean migrate = FALSE;

	memset(&parsed, 0, sizeof (parsed));
	parsed.format = EQ_GAIN_FORMAT_ABSENT;
	file->blocked_unknown = FALSE;
	file->damaged = FALSE;
	if (cfgfile)
	{
		eqp_store_parse_config(cfgfile, !automatic, &parsed);
		xmms_cfg_free(cfgfile);
	}
	else if (exists)
	{
		g_warning("Unable to read equalizer preset store %s",
			  filename);
		file->damaged = TRUE;
	}
	eqp_free_presets(*target);
	*target = parsed.presets;
	parsed.presets = NULL;
	if (parsed.format == EQ_GAIN_FORMAT_UNKNOWN)
	{
		g_warning("Ignoring equalizer preset store %s with "
			  "unsupported gain format '%s'", filename,
			  parsed.unknown ? parsed.unknown : "");
		file->blocked_unknown = TRUE;
	}
	else
	{
		file->damaged = parsed.damaged;
		if (automatic == FALSE && !*target && !exists)
			*target = eqp_winamp_presets();
		if (parsed.format == EQ_GAIN_FORMAT_ABSENT && exists &&
		    !file->damaged)
			migrate = TRUE;
	}
	g_free(parsed.unknown);
	g_free(filename);
	if (migrate)
		store_submit(store, automatic, TRUE);
}

gboolean eqp_store_flush(EqPresetStore * store)
{
	gboolean manual;
	gboolean automatic;

	if (!store)
		return TRUE;
	manual = store->manual_file.writer ?
		config_persist_writer_flush(store->manual_file.writer) : TRUE;
	automatic = store->automatic_file.writer ?
		config_persist_writer_flush(store->automatic_file.writer) :
		TRUE;
	return manual && automatic;
}

void eqp_store_shutdown_begin(EqPresetStore * store)
{
	if (!store)
		return;
	if (store->manual_file.writer)
		config_persist_writer_shutdown_begin(store->manual_file.writer);
	if (store->automatic_file.writer)
		config_persist_writer_shutdown_begin(
			store->automatic_file.writer);
}

gboolean eqp_store_shutdown_pending(const EqPresetStore * store)
{
	if (!store)
		return FALSE;
	if (store->manual_file.writer &&
	    config_persist_writer_pending(store->manual_file.writer))
		return TRUE;
	return store->automatic_file.writer &&
		config_persist_writer_pending(store->automatic_file.writer);
}

static gchar *store_file_error(const EqPresetFile * file)
{
	gchar *error;

	if (!file->writer || config_persist_writer_last_ok(file->writer))
		return NULL;
	error = config_persist_writer_dup_error(file->writer);
	if (error)
	{
		gchar *text = g_strdup_printf("%s: %s", file->rel, error);

		g_free(error);
		return text;
	}
	return g_strdup_printf("%s: save failed", file->rel);
}

gchar *eqp_store_shutdown_error(const EqPresetStore * store)
{
	gchar *manual;
	gchar *automatic;
	gchar *combined;

	if (!store)
		return NULL;
	manual = store_file_error(&store->manual_file);
	automatic = store_file_error(&store->automatic_file);
	if (!manual)
		return automatic;
	if (!automatic)
		return manual;
	combined = g_strdup_printf("%s; %s", manual, automatic);
	g_free(manual);
	g_free(automatic);
	return combined;
}

void eqp_store_shutdown_retry(EqPresetStore * store)
{
	if (!store)
		return;
	if (store->manual_file.writer)
		config_persist_writer_retry(store->manual_file.writer);
	if (store->automatic_file.writer)
		config_persist_writer_retry(store->automatic_file.writer);
}

EqPresetStore *eqp_store_new(void)
{
	EqPresetStore *store = g_new0(EqPresetStore, 1);

	store->manual_file.rel = "eq.preset";
	store->manual_file.manual = TRUE;
	store->automatic_file.rel = "eq.auto_preset";
	store->automatic_file.manual = FALSE;
	return store;
}

void eqp_store_free(EqPresetStore * store)
{
	if (!store)
		return;
	eqp_store_flush(store);
	if (store->manual_file.writer)
		config_persist_writer_free(store->manual_file.writer);
	if (store->automatic_file.writer)
		config_persist_writer_free(store->automatic_file.writer);
	eqp_free_presets(store->presets);
	eqp_free_presets(store->auto_presets);
	g_free(store);
}

void eqp_store_load(EqPresetStore * store)
{
	g_return_if_fail(store != NULL);
	eqp_store_flush(store);
	load_store_file(store, FALSE);
	load_store_file(store, TRUE);
}

const GList *eqp_store_list(const EqPresetStore * store, gboolean automatic)
{
	g_return_val_if_fail(store != NULL, NULL);
	return automatic ? store->auto_presets : store->presets;
}

GList *eqp_store_presets(const EqPresetStore * store)
{
	g_return_val_if_fail(store != NULL, NULL);
	return store->presets;
}

EqPreset *eqp_store_find(const EqPresetStore * store, gboolean automatic,
			 const gchar * name)
{
	if (!store)
		return NULL;
	return eqp_find_preset(automatic ? store->auto_presets :
			       store->presets, name);
}

void eqp_store_commit(EqPresetStore * store)
{
	g_return_if_fail(store != NULL);
	store_submit(store, FALSE, FALSE);
}

void eqp_store_save(EqPresetStore * store, gboolean automatic,
		    const gchar * name, gfloat preamp,
		    const gfloat bands[EQP_BANDS])
{
	GList **listp;
	EqPreset *preset;

	g_return_if_fail(store != NULL);
	listp = store_list_ptr(store, automatic);
	preset = eqp_find_preset(*listp, name);
	if (!preset)
	{
		preset = g_new0(EqPreset, 1);
		preset->name = g_strdup(name);
		*listp = g_list_append(*listp, preset);
	}
	preset->preamp = preamp;
	memcpy(preset->bands, bands, sizeof (preset->bands));
	store_submit(store, automatic, FALSE);
}

void eqp_store_delete(EqPresetStore * store, gboolean automatic,
		      const gchar * name)
{
	GList **listp;
	EqPreset *preset;
	GList *node;

	g_return_if_fail(store != NULL);
	listp = store_list_ptr(store, automatic);
	preset = eqp_find_preset(*listp, name);
	if (!preset)
		return;
	node = g_list_find(*listp, preset);
	*listp = g_list_remove_link(*listp, node);
	g_free(preset->name);
	g_free(preset->group);
	g_free(preset);
	g_list_free_1(node);
	store_submit(store, automatic, FALSE);
}

void eqp_store_rename(EqPresetStore * store, gboolean automatic,
		      const gchar * old, const gchar * name)
{
	GList **listp;
	EqPreset *preset;

	g_return_if_fail(store != NULL);
	g_return_if_fail(old != NULL);
	g_return_if_fail(name != NULL && name[0]);
	listp = store_list_ptr(store, automatic);
	if (!(preset = eqp_find_preset(*listp, old)) ||
	    eqp_find_preset(*listp, name))
		return;
	g_free(preset->name);
	preset->name = g_strdup(name);
	store_submit(store, automatic, FALSE);
}

void eqp_store_import_winamp(EqPresetStore * store, FILE * file)
{
	GList *imported = NULL;

	g_return_if_fail(store != NULL);
	if (!eqp_parse_winamp_eqf(file, &imported))
	{
		g_warning("Ignoring invalid Winamp equalizer preset file");
		return;
	}
	if (!imported)
		return;
	store->presets = g_list_concat(store->presets, imported);
	store_submit(store, FALSE, FALSE);
}
