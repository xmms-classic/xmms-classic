/*  XMMS - Cross-platform multimedia player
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
#ifndef XMMS_INPUT_EQ_DB_H
#define XMMS_INPUT_EQ_DB_H

#include "xmms/plugin.h"

#define XMMS_INPUT_EQ_DB_BANDS 10
#define XMMS_INPUT_EQ_DB_V1_MAGIC 0x45514442u
#define XMMS_INPUT_EQ_DB_V1_VERSION 1u

typedef struct _XmmsInputEqDbV1 XmmsInputEqDbV1;
typedef gboolean (*XmmsInputEqDbSetter)(int on, gfloat preamp_db,
					const gfloat *bands_db);

struct _XmmsInputEqDbV1
{
	guint32 magic;
	guint32 version;
	guint32 struct_size;
	InputPlugin *plugin;
	XmmsInputEqDbSetter set_eq_db;
	const double *band_hz;
	guint band_count;
};

typedef const XmmsInputEqDbV1 *(*XmmsGetInputEqDbV1Func)(InputPlugin *plugin);

const XmmsInputEqDbV1 *input_eq_db_lookup(InputPlugin *plugin);
gboolean input_plugin_set_eq_db(InputPlugin *plugin, int on, gfloat preamp_db,
				const gfloat *bands_db);

#endif
