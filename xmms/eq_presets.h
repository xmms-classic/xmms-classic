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
#ifndef EQ_PRESETS_H
#define EQ_PRESETS_H

#include <glib.h>
#include <stdio.h>

#include "libxmms/configfile.h"

#define EQP_BANDS 10
#define EQP_WINAMP_GROUP "Winamp"

typedef struct
{
	gchar *name;
	gchar *group;
	gfloat preamp;
	gfloat bands[EQP_BANDS];
}
EqPreset;

typedef struct EqPresetStore EqPresetStore;

EqPresetStore *eqp_store_new(void);
void eqp_store_free(EqPresetStore * store);
void eqp_store_load(EqPresetStore * store);
const GList *eqp_store_list(const EqPresetStore * store, gboolean automatic);
GList *eqp_store_presets(const EqPresetStore * store);
EqPreset *eqp_store_find(const EqPresetStore * store, gboolean automatic,
			 const gchar * name);
void eqp_store_save(EqPresetStore * store, gboolean automatic,
		    const gchar * name, gfloat preamp,
		    const gfloat bands[EQP_BANDS]);
void eqp_store_delete(EqPresetStore * store, gboolean automatic,
		      const gchar * name);
void eqp_store_commit(EqPresetStore * store);
gboolean eqp_store_flush(EqPresetStore * store);
void eqp_store_shutdown_begin(EqPresetStore * store);
gboolean eqp_store_shutdown_pending(const EqPresetStore * store);
gchar *eqp_store_shutdown_error(const EqPresetStore * store);
void eqp_store_shutdown_retry(EqPresetStore * store);
void eqp_store_rename(EqPresetStore * store, gboolean automatic,
		      const gchar * old, const gchar * name);
void eqp_store_set_group(EqPresetStore * store, const gchar * name,
			 const gchar * group);
gboolean eqp_store_rename_group(EqPresetStore * store, const gchar * old,
				const gchar * new);
void eqp_store_dissolve_group(EqPresetStore * store, const gchar * name);
GList *eqp_store_groups(const EqPresetStore * store);
gboolean eqp_group_matches(const EqPreset * preset, const gchar * group);
gboolean eqp_curve_matches(gfloat preamp_a,
			   const gfloat bands_a[EQP_BANDS], gfloat preamp_b,
			   const gfloat bands_b[EQP_BANDS]);
gchar *eqp_group_name_for_file(const gchar * path);
gchar *eqp_track_preset_path(const gchar * track, const gchar * extension);
gchar *eqp_directory_preset_path(const gchar * track,
				 const gchar * default_file);
gboolean eqp_track_is_local(const gchar * track);
void eqp_store_import_winamp(EqPresetStore * store, FILE * file);
GList *eqp_winamp_presets(void);
void eqp_apply_seed_groups(GList * presets);
gboolean eqp_store_load_auto(const EqPresetStore * store, const gchar * filename,
			     const gchar * extension, const gchar * default_file,
			     gfloat * preamp, gfloat bands[EQP_BANDS]);

GList *eqp_import_winamp_eqf(FILE * file);
gboolean eqp_read_winamp_eqf(FILE * file, gfloat * preamp,
			     gfloat bands[EQP_BANDS]);
gboolean eqp_write_winamp_eqf(const gchar * path, gfloat preamp,
			      const gfloat bands[EQP_BANDS]);
gboolean eqp_read_xmms_preset(ConfigFile * cfg, gfloat * preamp,
			      gfloat bands[EQP_BANDS]);
gboolean eqp_read_xmms_preset_file(const gchar * path, gfloat * preamp,
				   gfloat bands[EQP_BANDS]);
gboolean eqp_write_xmms_preset(const gchar * path, gfloat preamp,
			       const gfloat bands[EQP_BANDS]);
typedef void (*EqPresetExportDone)(gboolean ok, const gchar * path,
				   gpointer data);
void eqp_write_xmms_preset_async(const gchar * path, gfloat preamp,
				 const gfloat bands[EQP_BANDS],
				 EqPresetExportDone done, gpointer data);
void eqp_write_winamp_eqf_async(const gchar * path, gfloat preamp,
				const gfloat bands[EQP_BANDS],
				EqPresetExportDone done, gpointer data);

#endif
