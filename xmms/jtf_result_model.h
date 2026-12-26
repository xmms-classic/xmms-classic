/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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

#ifndef XMMS_JTF_RESULT_MODEL_H
#define XMMS_JTF_RESULT_MODEL_H

#include <gio/gio.h>
#include "jtf_prepare.h"

#define JTF_TYPE_RESULT_ITEM (jtf_result_item_get_type())
G_DECLARE_FINAL_TYPE(JtfResultItem, jtf_result_item, JTF, RESULT_ITEM, GObject)

const gchar *jtf_result_item_get_title(JtfResultItem *item);
const gchar *jtf_result_item_get_queue(JtfResultItem *item);
gint jtf_result_item_get_position(JtfResultItem *item);
guint64 jtf_result_item_get_id(JtfResultItem *item);

#define JTF_TYPE_RESULT_MODEL (jtf_result_model_get_type())
G_DECLARE_FINAL_TYPE(JtfResultModel, jtf_result_model, JTF, RESULT_MODEL,
		     GObject)

JtfResultModel *jtf_result_model_new(void);
guint jtf_result_model_length(JtfResultModel *model);
void jtf_result_model_take_result(JtfResultModel *model,
				  JtfPreparedResult *result);
gint jtf_result_model_find_id(JtfResultModel *model, guint64 id);

#endif
