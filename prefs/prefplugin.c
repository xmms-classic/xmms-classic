#include "prefplugin_private.h"
#include "i18n.h"

#include <gdk/gdkkeysyms.h>

#define DEFAULT_POLL_INTERVAL_MS 2000
#define DEFAULT_LIST_HEIGHT 160

static void pack_start(GtkWidget *box, GtkWidget *child, gboolean expand)
{
	gtk_box_append(GTK_BOX(box), child);
	if (expand)
	{
		gtk_widget_set_hexpand(child, TRUE);
		gtk_widget_set_vexpand(child, TRUE);
	}
}
static gint source_count(const PrefPluginOps *ops)
{
	GList *list;

	if (!ops || !ops->list)
		return 0;
	list = ops->list();
	return list ? (gint) g_list_length(list) : 0;
}
const PrefPluginOps *prefplugin_page_source_for_index(PrefPluginPage *page,
						      gint index,
						      gint *local_index)
{
	guint i;

	if (!page || index < 0)
		return NULL;
	for (i = 0; i < page->n_sources; i++)
	{
		const PrefPluginOps *ops = page->sources[i];
		gint count = source_count(ops);

		if (index < count)
		{
			if (local_index)
				*local_index = index;
			return ops;
		}
		index -= count;
	}
	return NULL;
}
static gpointer selected_plugin(PrefPluginPage *page,
				const PrefPluginOps **ops_out,
				gint *local_out)
{
	const PrefPluginOps *ops;
	gpointer plugin;
	gint local;

	if (page->selected < 0)
		return NULL;
	ops = prefplugin_page_source_for_index(page, page->selected, &local);
	if (!ops)
		return NULL;
	plugin = g_list_nth_data(ops->list(), local);
	if (plugin)
	{
		if (ops_out)
			*ops_out = ops;
		if (local_out)
			*local_out = local;
	}
	return plugin;
}
static void update_sensitivity(PrefPluginPage *page)
{
	const PrefPluginOps *ops = NULL;
	gpointer plugin = selected_plugin(page, &ops, NULL);
	const PrefPluginOps *primary = page->ops;

	if (page->configure)
		gtk_widget_set_sensitive(page->configure,
					 plugin && ops->has_configure &&
					 ops->has_configure(plugin));
	if (page->about)
		gtk_widget_set_sensitive(page->about,
					 plugin && ops->has_about &&
					 ops->has_about(plugin));
	if (page->dropdown)
		gtk_widget_set_sensitive(page->dropdown,
					 primary->list && primary->list() != NULL);
	if (page->hint)
		gtk_widget_set_visible(page->hint, plugin == NULL);
	if (page->selection_changed)
		page->selection_changed(page, page->selection_data);
}
static void configure_clicked(GtkButton *button, gpointer data)
{
	PrefPluginPage *page = data;
	(void) button;
	prefplugin_page_configure_selected(page);
}
static void about_clicked(GtkButton *button, gpointer data)
{
	PrefPluginPage *page = data;
	(void) button;
	prefplugin_page_about_selected(page);
}
static void row_activated(GtkListBox *list, GtkListBoxRow *row, gpointer data)
{
	PrefPluginPage *page = data;
	(void) list;
	(void) row;
	prefplugin_page_configure_selected(page);
}
static void list_row_selected(GtkListBox *list, gpointer data)
{
	PrefPluginPage *page = data;
	GtkListBoxRow *row = gtk_list_box_get_selected_row(list);
	if (row)
		page->selected = gtk_list_box_row_get_index(row);
	else
		page->selected = -1;
	update_sensitivity(page);
}
static gboolean picked_check_button(GtkWidget *widget)
{
	while (widget && !GTK_IS_LIST_BOX_ROW(widget))
	{
		if (GTK_IS_CHECK_BUTTON(widget))
			return TRUE;
		widget = gtk_widget_get_parent(widget);
	}
	return FALSE;
}
static void list_click_pressed(GtkGestureClick *gesture, gint n_press,
			       gdouble x, gdouble y, gpointer data)
{

	PrefPluginPage *page = data;
	GtkListBox *list = GTK_LIST_BOX(page->list);
	GtkListBoxRow *row;
	GtkWidget *picked;
	if (n_press != 1)
		return;
	row = gtk_list_box_get_row_at_y(list, (gint) y);
	if (!row)
	{
		if (page->selected >= 0)
			gtk_list_box_unselect_all(list);
		gtk_gesture_set_state(GTK_GESTURE(gesture),
				      GTK_EVENT_SEQUENCE_CLAIMED);
		return;
	}
	if (!gtk_list_box_row_is_selected(row))
		return;
	picked = gtk_widget_pick(GTK_WIDGET(list), x, y, GTK_PICK_DEFAULT);
	if (picked_check_button(picked))
		return;
	gtk_list_box_unselect_all(list);
	gtk_gesture_set_state(GTK_GESTURE(gesture),
			      GTK_EVENT_SEQUENCE_CLAIMED);
}
static gboolean list_key_pressed(GtkEventControllerKey *controller,
				 guint keyval, guint keycode,
				 GdkModifierType state, gpointer data)
{

	PrefPluginPage *page = data;
	(void) controller;
	(void) keycode;
	(void) state;
	if (keyval != GDK_KEY_Escape || page->selected < 0)
		return FALSE;
	gtk_list_box_unselect_all(GTK_LIST_BOX(page->list));
	return TRUE;
}
static void dropdown_changed(GObject *object, GParamSpec *pspec, gpointer data)
{
	PrefPluginPage *page = data;
	guint selected;
	(void) pspec;
	if (page->updating)
		return;
	selected = gtk_drop_down_get_selected(GTK_DROP_DOWN(object));
	if (selected != GTK_INVALID_LIST_POSITION)
		page->selected = (gint) selected;
	update_sensitivity(page);
}
void prefplugin_page_update_status(PrefPluginPage *page)
{
	gchar *text;

	if (!page || !page->status)
		return;
	text = page->ops->status ? page->ops->status() : NULL;
	gtk_label_set_text(GTK_LABEL(page->status), text ? text : "");
	gtk_widget_set_visible(page->status, text && text[0]);
	g_free(text);
}

void prefplugin_page_refresh(PrefPluginPage *page)
{
	if (page->list)
		prefplugin_page_refresh_list(page);
	else
		prefplugin_page_refresh_dropdown(page);
	update_sensitivity(page);
	prefplugin_page_update_status(page);
}
static void page_destroyed(GtkWidget *widget, gpointer data)
{
	PrefPluginPage *page = data;
	(void) widget;
	prefplugin_page_poll_stop(page);
	if (page->life_cancel)
		g_cancellable_cancel(page->life_cancel);
	g_clear_object(&page->life_cancel);
	g_clear_object(&page->type_group);
	g_clear_object(&page->enable_group);
	g_free(page->sources);
	g_free(page);
}
static const gchar *page_hint(const PrefPluginOps *ops)
{
	if (ops->configure && ops->about)
		return _("Select a plugin to configure it or view details.");
	if (ops->configure)
		return _("Select a plugin to configure it.");
	return _("Select a plugin to view details.");
}
static GtkWidget *action_button(const gchar *label, GCallback callback,
				gpointer data)
{

	GtkWidget *button = gtk_button_new_with_label(label);
	g_signal_connect(button, "clicked", callback, data);
	return button;
}
PrefPluginPage *prefplugin_page_new_sources(
	const PrefPluginOps *const *sources, guint n_sources)
{
	PrefPluginPage *page;
	const PrefPluginOps *ops;
	GtkWidget *vbox, *row, *buttons;
	gint list_height = 0;
	guint i;

	if (!sources || n_sources == 0)
		return NULL;
	page = g_new0(PrefPluginPage, 1);
	page->sources = g_new0(const PrefPluginOps *, n_sources);
	for (i = 0; i < n_sources; i++)
		page->sources[i] = sources[i];
	page->n_sources = n_sources;
	ops = page->ops = page->sources[0];
	page->selected = -1;
	page->baseline = -2;
	page->poll_interval_ms = DEFAULT_POLL_INTERVAL_MS;
	page->poll_enabled = TRUE;
	page->life_cancel = g_cancellable_new();
	page->frame = gtk_frame_new(_(ops->frame_title));
	g_signal_connect(page->frame, "destroy", G_CALLBACK(page_destroyed), page);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_frame_set_child(GTK_FRAME(page->frame), vbox);
	if (ops->container == PREF_CONTAINER_LIST)
	{
		GtkGesture *click;
		GtkEventController *key;
		page->list = gtk_list_box_new();
		gtk_list_box_set_selection_mode(GTK_LIST_BOX(page->list),
						GTK_SELECTION_SINGLE);
		gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(page->list),
							  FALSE);
		gtk_list_box_set_show_separators(GTK_LIST_BOX(page->list), TRUE);
		g_signal_connect(page->list, "selected-rows-changed",
				 G_CALLBACK(list_row_selected), page);
		g_signal_connect(page->list, "row-activated",
				 G_CALLBACK(row_activated), page);
		click = gtk_gesture_click_new();
		gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click),
					      GDK_BUTTON_PRIMARY);
		gtk_event_controller_set_propagation_phase(
			GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
		g_signal_connect(click, "pressed", G_CALLBACK(list_click_pressed),
				 page);
		gtk_widget_add_controller(page->list, GTK_EVENT_CONTROLLER(click));
		key = gtk_event_controller_key_new();
		g_signal_connect(key, "key-pressed",
				 G_CALLBACK(list_key_pressed), page);
		gtk_widget_add_controller(page->list, key);
		if (prefplugin_page_has_type_column(page))
		{
			page->type_group =
				gtk_size_group_new(GTK_SIZE_GROUP_HORIZONTAL);
			page->enable_group =
				gtk_size_group_new(GTK_SIZE_GROUP_HORIZONTAL);
		}
		prefplugin_page_add_type_header(page, vbox);
		page->scroller = gtk_scrolled_window_new();
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(page->scroller),
					       GTK_POLICY_AUTOMATIC,
					       GTK_POLICY_AUTOMATIC);
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(page->scroller),
					      page->list);
		if (n_sources > 1)
		{
			for (i = 0; i < n_sources; i++)
				list_height +=
					page->sources[i]->list_height > 0 ?
					page->sources[i]->list_height :
					DEFAULT_LIST_HEIGHT;
		}
		else
			list_height = ops->list_height > 0 ? ops->list_height :
				      DEFAULT_LIST_HEIGHT;
		gtk_widget_set_size_request(page->scroller, -1, list_height);
		pack_start(vbox, page->scroller, TRUE);
	}
	else
	{
		page->dropdown = gtk_drop_down_new(NULL, NULL);
		g_signal_connect(page->dropdown, "notify::selected",
				 G_CALLBACK(dropdown_changed), page);
		gtk_widget_set_hexpand(page->dropdown, TRUE);
		gtk_box_append(GTK_BOX(vbox), page->dropdown);
	}
	if (ops->status)
	{
		page->status = gtk_label_new("");
		gtk_widget_set_name(page->status, "prefplugin-status");
		gtk_label_set_xalign(GTK_LABEL(page->status), 0.0);
		gtk_label_set_wrap(GTK_LABEL(page->status), TRUE);
		gtk_widget_add_css_class(page->status, "dim-label");
		gtk_box_append(GTK_BOX(vbox), page->status);
	}
	if (!ops->external_actions && (ops->configure || ops->about))
	{
		row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		page->hint = gtk_label_new(page_hint(ops));
		gtk_label_set_xalign(GTK_LABEL(page->hint), 0.0);
		gtk_label_set_ellipsize(GTK_LABEL(page->hint),
					PANGO_ELLIPSIZE_END);
		gtk_widget_set_hexpand(page->hint, TRUE);
		gtk_widget_add_css_class(page->hint, "dim-label");
		gtk_box_append(GTK_BOX(row), page->hint);
		buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_widget_set_hexpand(buttons, TRUE);
		gtk_widget_set_halign(buttons, GTK_ALIGN_END);
		if (ops->configure)
		{
			page->configure = action_button(_("Configure"),
				G_CALLBACK(configure_clicked), page);
			gtk_box_append(GTK_BOX(buttons), page->configure);
		}
		if (ops->about)
		{
			page->about = action_button(_("About"),
				G_CALLBACK(about_clicked), page);
			gtk_box_append(GTK_BOX(buttons), page->about);
		}
		gtk_box_append(GTK_BOX(row), buttons);
		gtk_box_append(GTK_BOX(vbox), row);
	}
	prefplugin_page_refresh(page);
	return page;
}
PrefPluginPage *prefplugin_page_new(const PrefPluginOps *ops)
{
	return prefplugin_page_new_sources(&ops, 1);
}
GtkWidget *prefplugin_page_widget(PrefPluginPage *page)
{
	return page->frame;
}
gboolean prefplugin_page_commit(PrefPluginPage *page)
{
	gboolean ok;

	if (!page->ops->deferred_commit || page->selected < 0)
		return TRUE;
	if (page->selected == page->baseline)
		return TRUE;
	if (!page->ops->commit)
		return TRUE;
	ok = page->ops->commit(page->selected);
	if (ok)
		page->baseline = page->selected;
	return ok;
}

gint prefplugin_page_selected(PrefPluginPage *page)
{
	return page->selected;
}
void prefplugin_page_set_selection_changed(PrefPluginPage *page,
	void (*callback)(PrefPluginPage *page, gpointer data), gpointer data)
{

	page->selection_changed = callback;
	page->selection_data = data;
}
void prefplugin_page_clear_selection(PrefPluginPage *page)
{
	if (page->list && page->selected >= 0)
		gtk_list_box_unselect_all(GTK_LIST_BOX(page->list));
}
gboolean prefplugin_page_can_configure(PrefPluginPage *page)
{
	const PrefPluginOps *ops = NULL;
	gpointer plugin = page ? selected_plugin(page, &ops, NULL) : NULL;

	return plugin && ops->has_configure && ops->has_configure(plugin);
}
gboolean prefplugin_page_can_about(PrefPluginPage *page)
{
	const PrefPluginOps *ops = NULL;
	gpointer plugin = page ? selected_plugin(page, &ops, NULL) : NULL;

	return plugin && ops->has_about && ops->has_about(plugin);
}
void prefplugin_page_configure_selected(PrefPluginPage *page)
{
	const PrefPluginOps *ops;
	gint local;

	if (!page || page->selected < 0)
		return;
	ops = prefplugin_page_source_for_index(page, page->selected, &local);
	if (!ops)
		return;
	if (ops->configure_async)
	{
		prefplugin_page_start_configure(page, page->selected);
		return;
	}
	if (ops->configure)
		ops->configure(local);
}
void prefplugin_page_about_selected(PrefPluginPage *page)
{
	const PrefPluginOps *ops;
	gint local;

	if (!page || page->selected < 0)
		return;
	ops = prefplugin_page_source_for_index(page, page->selected, &local);
	if (!ops)
		return;
	if (ops->about_async)
	{
		prefplugin_page_start_about(page, page->selected);
		return;
	}
	if (ops->about)
		ops->about(local);
}
void prefplugin_page_append_footer(PrefPluginPage *page, GtkWidget *footer)
{
	if (!page || !footer)
		return;
	gtk_box_append(GTK_BOX(gtk_frame_get_child(GTK_FRAME(page->frame))),
		       footer);
}
