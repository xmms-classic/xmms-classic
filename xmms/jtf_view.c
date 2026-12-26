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

#include "main_internal.h"
#include "jtf_view.h"
#include "jtf_prepare.h"
#include "jtf_result_model.h"
#include "playlist_internal.h"
#include "libxmms/trace.h"

struct _JtfSearchView
{
	GtkWidget *list_view;
	GtkSingleSelection *selection;
	JtfResultModel *model;
	JtfPrepare *prepare;
	GtkWidget *entry;
	gboolean destroyed;
	guint64 next_generation;
	gboolean prefer_current;
	gboolean keep_scroll;
	gdouble scroll_value;
	gint64 submitted_us;
	JtfSearchViewCallback selection_changed;
	JtfSearchViewCallback activated;
	gpointer user_data;
};

static JtfResultItem *selected_item(JtfSearchView *view)
{
	gpointer item;

	if (!view || !view->selection)
		return NULL;
	item = gtk_single_selection_get_selected_item(view->selection);
	return item && JTF_IS_RESULT_ITEM(item) ? JTF_RESULT_ITEM(item) : NULL;
}

static GtkAdjustment *view_adjustment(JtfSearchView *view)
{
	GtkWidget *ancestor;

	if (!view || !view->list_view)
		return NULL;
	ancestor = gtk_widget_get_ancestor(view->list_view,
					   GTK_TYPE_SCROLLED_WINDOW);
	if (!ancestor)
		return NULL;
	return gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(ancestor));
}

static void view_scroll_restore(JtfSearchView *view, gdouble value)
{
	GtkAdjustment *adjustment = view_adjustment(view);

	if (adjustment)
		gtk_adjustment_set_value(adjustment, value);
}

void jtf_search_view_scroll_into_view(JtfSearchView *view)
{
	guint selected;
	guint length;

	if (!view || !view->list_view)
		return;
	length = jtf_result_model_length(view->model);
	if (!length)
		return;
	selected = gtk_single_selection_get_selected(view->selection);
	if (selected >= length)
		selected = 0;
	gtk_list_view_scroll_to(GTK_LIST_VIEW(view->list_view), selected,
				GTK_LIST_SCROLL_SELECT, NULL);
}

static void selection_changed_cb(GtkSelectionModel *selection,
				 guint position, guint n_items,
				 gpointer user_data)
{
	JtfSearchView *view = user_data;

	(void) selection;
	(void) position;
	(void) n_items;
	if (view->selection_changed)
		view->selection_changed(view, view->user_data);
}

static void activate_cb(GtkListView *list_view, guint position,
			gpointer user_data)
{
	JtfSearchView *view = user_data;
	guint length = jtf_result_model_length(view->model);

	(void) list_view;
	if (position >= length)
		return;
	gtk_single_selection_set_selected(view->selection, position);
	if (view->activated)
		view->activated(view, view->user_data);
}

static void row_setup(GtkSignalListItemFactory *factory,
		      GtkListItem *list_item, gpointer user_data)
{
	GtkWidget *box, *queue_label, *title_label;

	(void) factory;
	(void) user_data;
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	queue_label = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(queue_label), 1.0);
	gtk_widget_set_size_request(queue_label, 40, -1);
	title_label = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(title_label), 0.0);
	gtk_widget_set_hexpand(title_label, TRUE);
	gtk_label_set_ellipsize(GTK_LABEL(title_label), PANGO_ELLIPSIZE_END);
	gtk_box_append(GTK_BOX(box), queue_label);
	gtk_box_append(GTK_BOX(box), title_label);
	gtk_list_item_set_child(list_item, box);
	g_object_set_data(G_OBJECT(box), "queue-label", queue_label);
	g_object_set_data(G_OBJECT(box), "title-label", title_label);
}

static void row_bind(GtkSignalListItemFactory *factory, GtkListItem *list_item,
		     gpointer user_data)
{
	JtfResultItem *item = gtk_list_item_get_item(list_item);
	GtkWidget *box = gtk_list_item_get_child(list_item);
	GtkWidget *queue_label, *title_label;

	(void) factory;
	(void) user_data;
	if (!item || !box)
		return;
	queue_label = g_object_get_data(G_OBJECT(box), "queue-label");
	title_label = g_object_get_data(G_OBJECT(box), "title-label");
	if (queue_label)
		gtk_label_set_text(GTK_LABEL(queue_label),
				   jtf_result_item_get_queue(item));
	if (title_label)
		gtk_label_set_text(GTK_LABEL(title_label),
				   jtf_result_item_get_title(item));
}

static GPtrArray *view_snapshot(gpointer user_data, GCancellable *cancellable)
{
	(void) user_data;
	return playlist_snapshot_rows_cancellable(cancellable);
}

static void apply_selection_id(JtfSearchView *view, guint64 wanted_id)
{
	gint target = -1;
	guint length = jtf_result_model_length(view->model);

	if (wanted_id)
		target = jtf_result_model_find_id(view->model, wanted_id);
	if (target < 0 && length > 0)
		target = 0;
	if (target >= 0)
		gtk_single_selection_set_selected(view->selection, (guint) target);
	else
		gtk_single_selection_set_selected(view->selection,
						  GTK_INVALID_LIST_POSITION);
	if (view->selection_changed)
		view->selection_changed(view, view->user_data);
}

static void view_result(JtfPreparedResult *result, gpointer user_data)
{
	JtfSearchView *view = user_data;
	JtfResultItem *selected;
	guint64 wanted_id = 0;
	guint count;
	gchar detail[64];

	if (!view || view->destroyed)
	{
		jtf_prepared_result_free(result);
		return;
	}
	XMMS_TRACE_CALLBACK("jtf.apply");
	if (view->prefer_current)
	{
		wanted_id = playlist_get_id_at_position(get_playlist_position());
		view->prefer_current = FALSE;
	}
	else
	{
		selected = selected_item(view);
		if (selected)
			wanted_id = jtf_result_item_get_id(selected);
	}
	jtf_result_model_take_result(view->model, result);
	count = jtf_result_model_length(view->model);
	apply_selection_id(view, wanted_id);
	if (view->keep_scroll)
		view_scroll_restore(view, view->scroll_value);
	else
		jtf_search_view_scroll_into_view(view);
	view->keep_scroll = FALSE;
	if (view->submitted_us)
		xmms_trace_stage_waited("jtf.search", view->submitted_us);
	g_snprintf(detail, sizeof detail, "count=%u", count);
	xmms_trace_stage("jtf.results", detail);
}

JtfSearchView *jtf_search_view_new(GtkWidget *entry)
{
	JtfSearchView *view = g_new0(JtfSearchView, 1);
	GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
	GtkSingleSelection *selection;
	JtfResultModel *model;

	view->entry = entry;
	view->model = jtf_result_model_new();
	model = view->model;
	selection = gtk_single_selection_new(G_LIST_MODEL(
		g_object_ref(model)));
	view->selection = g_object_ref(selection);
	g_signal_connect(factory, "setup", G_CALLBACK(row_setup), NULL);
	g_signal_connect(factory, "bind", G_CALLBACK(row_bind), NULL);
	view->list_view = g_object_ref_sink(gtk_list_view_new(
		GTK_SELECTION_MODEL(selection),
		GTK_LIST_ITEM_FACTORY(factory)));
	gtk_widget_set_focusable(view->list_view, TRUE);
	gtk_list_view_set_single_click_activate(
		GTK_LIST_VIEW(view->list_view), FALSE);
	g_signal_connect(view->selection, "selection-changed",
			 G_CALLBACK(selection_changed_cb), view);
	g_signal_connect(view->list_view, "activate",
			 G_CALLBACK(activate_cb), view);
	view->prepare = jtf_prepare_new(view_snapshot, NULL, NULL,
					view_result, view, NULL);
	return view;
}

GtkWidget *jtf_search_view_widget(JtfSearchView *view)
{
	return view ? view->list_view : NULL;
}

void jtf_search_view_set_callbacks(JtfSearchView *view,
				   JtfSearchViewCallback selection_changed,
				   JtfSearchViewCallback activated,
				   gpointer user_data)
{
	if (!view)
		return;
	view->selection_changed = selection_changed;
	view->activated = activated;
	view->user_data = user_data;
}

void jtf_search_view_free(JtfSearchView *view)
{
	if (!view)
		return;
	view->destroyed = TRUE;
	jtf_prepare_free(view->prepare);
	view->prepare = NULL;
	if (view->selection)
		g_signal_handlers_disconnect_by_data(view->selection, view);
	if (view->list_view)
		g_signal_handlers_disconnect_by_data(view->list_view, view);
	g_clear_object(&view->list_view);
	g_clear_object(&view->selection);
	g_clear_object(&view->model);
	g_free(view);
}

void jtf_search_view_refresh(JtfSearchView *view, gboolean keep_scroll)
{
	const gchar *query;
	GtkAdjustment *adjustment;

	if (!view || view->destroyed)
		return;
	view->next_generation++;
	view->keep_scroll = keep_scroll;
	if (keep_scroll)
	{
		adjustment = view_adjustment(view);
		view->scroll_value = adjustment ?
			gtk_adjustment_get_value(adjustment) : 0;
	}
	view->submitted_us = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	query = view->entry ?
		gtk_editable_get_text(GTK_EDITABLE(view->entry)) : "";
	jtf_prepare_submit(view->prepare, view->next_generation, query,
			   cfg.sort_jump_to_file);
}

void jtf_search_view_select_current(JtfSearchView *view)
{
	guint64 current_id;

	if (!view)
		return;
	current_id = playlist_get_id_at_position(get_playlist_position());
	if (jtf_result_model_length(view->model) > 0 && current_id)
	{
		view->prefer_current = FALSE;
		apply_selection_id(view, current_id);
	}
	else
		view->prefer_current = TRUE;
}

gint jtf_search_view_selected_position(JtfSearchView *view)
{
	JtfResultItem *item = selected_item(view);

	if (!item)
		return -1;
	return playlist_get_position_for_id(jtf_result_item_get_id(item));
}

guint64 jtf_search_view_selected_id(JtfSearchView *view)
{
	JtfResultItem *item = selected_item(view);

	return item ? jtf_result_item_get_id(item) : 0;
}

gboolean jtf_search_view_has_selection(JtfSearchView *view)
{
	return selected_item(view) != NULL;
}

void jtf_search_view_move_selection(JtfSearchView *view, gint step)
{
	guint length;
	guint selected;
	gint target;

	if (!view)
		return;
	length = jtf_result_model_length(view->model);
	if (!length)
		return;
	selected = gtk_single_selection_get_selected(view->selection);
	if (selected == GTK_INVALID_LIST_POSITION)
		selected = 0;
	target = CLAMP((gint) selected + step, 0, (gint) length - 1);
	gtk_single_selection_set_selected(view->selection, (guint) target);
	gtk_list_view_scroll_to(GTK_LIST_VIEW(view->list_view), (guint) target,
				GTK_LIST_SCROLL_SELECT, NULL);
}
