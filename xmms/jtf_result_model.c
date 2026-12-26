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

#include "jtf_result_model.h"

struct _JtfResultItem
{
	GObject parent_instance;
	gchar *title;
	gchar *queue;
	gint position;
	guint64 id;
};

G_DEFINE_FINAL_TYPE(JtfResultItem, jtf_result_item, G_TYPE_OBJECT)

static void jtf_result_item_finalize(GObject *object)
{
	JtfResultItem *item = JTF_RESULT_ITEM(object);

	g_free(item->title);
	g_free(item->queue);
	G_OBJECT_CLASS(jtf_result_item_parent_class)->finalize(object);
}

static void jtf_result_item_class_init(JtfResultItemClass *klass)
{
	G_OBJECT_CLASS(klass)->finalize = jtf_result_item_finalize;
}

static void jtf_result_item_init(JtfResultItem *item)
{
	(void) item;
}

static JtfResultItem *jtf_result_item_create(const PlaylistRow *row)
{
	JtfResultItem *item = g_object_new(JTF_TYPE_RESULT_ITEM, NULL);

	item->title = g_strdup(row->title ? row->title : "");
	item->queue = row->queue_position != -1 ?
		g_strdup_printf("%i", row->queue_position + 1) : g_strdup(" ");
	item->position = row->position;
	item->id = row->id;
	return item;
}

const gchar *jtf_result_item_get_title(JtfResultItem *item)
{
	return item ? item->title : NULL;
}

const gchar *jtf_result_item_get_queue(JtfResultItem *item)
{
	return item ? item->queue : NULL;
}

gint jtf_result_item_get_position(JtfResultItem *item)
{
	return item ? item->position : -1;
}

guint64 jtf_result_item_get_id(JtfResultItem *item)
{
	return item ? item->id : 0;
}

struct _JtfResultModel
{
	GObject parent_instance;
	JtfPreparedResult *result;
	guint n_items;
	GHashTable *items;
};

static void jtf_result_model_list_init(GListModelInterface *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE(JtfResultModel, jtf_result_model, G_TYPE_OBJECT,
			      G_IMPLEMENT_INTERFACE(G_TYPE_LIST_MODEL,
						    jtf_result_model_list_init))

static void jtf_result_model_finalize(GObject *object)
{
	JtfResultModel *model = JTF_RESULT_MODEL(object);

	g_clear_pointer(&model->items, g_hash_table_destroy);
	jtf_prepared_result_free(model->result);
	G_OBJECT_CLASS(jtf_result_model_parent_class)->finalize(object);
}

static void jtf_result_model_class_init(JtfResultModelClass *klass)
{
	G_OBJECT_CLASS(klass)->finalize = jtf_result_model_finalize;
}

static void jtf_result_model_init(JtfResultModel *model)
{
	model->items = g_hash_table_new_full(g_direct_hash, g_direct_equal,
					     NULL, g_object_unref);
}

static GType jtf_result_model_get_item_type(GListModel *list)
{
	(void) list;
	return JTF_TYPE_RESULT_ITEM;
}

static guint jtf_result_model_get_n_items(GListModel *list)
{
	return JTF_RESULT_MODEL(list)->n_items;
}

static gpointer jtf_result_model_get_item(GListModel *list, guint position)
{
	JtfResultModel *model = JTF_RESULT_MODEL(list);
	JtfResultItem *item;
	const PlaylistRow *row;

	if (position >= model->n_items)
		return NULL;
	item = g_hash_table_lookup(model->items,
				   GINT_TO_POINTER((gint) position + 1));
	if (item)
		return g_object_ref(item);
	row = jtf_prepared_result_row_at(model->result, position);
	if (!row)
		return NULL;
	item = jtf_result_item_create(row);
	g_hash_table_insert(model->items,
			    GINT_TO_POINTER((gint) position + 1), item);
	return g_object_ref(item);
}

static void jtf_result_model_list_init(GListModelInterface *iface)
{
	iface->get_item_type = jtf_result_model_get_item_type;
	iface->get_n_items = jtf_result_model_get_n_items;
	iface->get_item = jtf_result_model_get_item;
}

JtfResultModel *jtf_result_model_new(void)
{
	return g_object_new(JTF_TYPE_RESULT_MODEL, NULL);
}

guint jtf_result_model_length(JtfResultModel *model)
{
	return model ? model->n_items : 0;
}

void jtf_result_model_take_result(JtfResultModel *model,
				  JtfPreparedResult *result)
{
	guint old_items, new_items;

	g_return_if_fail(JTF_IS_RESULT_MODEL(model));
	old_items = model->n_items;
	g_hash_table_remove_all(model->items);
	jtf_prepared_result_free(model->result);
	model->result = result;
	model->n_items = jtf_prepared_result_length(result);
	new_items = model->n_items;
	g_list_model_items_changed(G_LIST_MODEL(model), 0, old_items,
				   new_items);
}

gint jtf_result_model_find_id(JtfResultModel *model, guint64 id)
{
	guint i;

	if (!model || !id || !model->result)
		return -1;
	for (i = 0; i < model->n_items; i++)
	{
		const PlaylistRow *row = jtf_prepared_result_row_at(model->result,
								    i);

		if (row && row->id == id)
			return (gint) i;
	}
	return -1;
}
