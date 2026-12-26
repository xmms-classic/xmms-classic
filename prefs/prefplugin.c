#include "prefplugin.h"
#include "i18n.h"

#include <gdk/gdkkeysyms.h>

#define DEFAULT_POLL_INTERVAL_MS 2000
#define DEFAULT_LIST_HEIGHT 160

typedef enum
{
	REQUEST_RELOAD,
	REQUEST_ACTION,
	REQUEST_CONFIGURE,
	REQUEST_ABOUT,
	REQUEST_COMMIT
} RequestKind;

typedef struct
{
	PrefPluginPage *page;
	GCancellable *cancel;
	RequestKind kind;
	gint index;
	PrefPluginCommitDone commit_done;
	gpointer commit_data;
} PageRequest;

struct PrefPluginPage {
	const PrefPluginOps *ops;
	GtkWidget *frame;
	GtkWidget *scroller;
	GtkWidget *list;
	GtkWidget *dropdown;
	GtkWidget *configure;
	GtkWidget *about;
	GtkWidget *hint;
	gint selected, baseline;
	gboolean updating, visible, poll_in_flight;
	guint poll_interval_ms, poll_source;
	GCancellable *life_cancel;
	GCancellable *poll_cancel;
	void (*selection_changed)(PrefPluginPage *page, gpointer data);
	gpointer selection_data;
};

static void page_request_free(PageRequest *request)
{
	g_clear_object(&request->cancel);
	g_free(request);
}

static void page_show_error(PrefPluginPage *page, const gchar *message)
{
	if (page->ops->error)
		page->ops->error(message ? message :
				 "The plugin action failed.");
}

static void commit_ready(gboolean ok, const gchar *message, gpointer data)
{
	PageRequest *request = data;
	PrefPluginCommitDone done = request->commit_done;
	gpointer done_data = request->commit_data;
	PrefPluginPage *page;
	gboolean canceled;

	canceled = g_cancellable_is_cancelled(request->cancel);
	if (!canceled && request->page)
	{
		page = request->page;
		if (ok)
			page->baseline = request->index;
	}
	(void) message;
	page_request_free(request);
	if (done)
		done(canceled ? FALSE : ok, done_data);
}

static void reload_ready(gboolean ok, const gchar *message, gpointer data)
{
	PageRequest *request = data;
	PrefPluginPage *page;
	gboolean canceled = g_cancellable_is_cancelled(request->cancel);

	if (!canceled)
	{
		page = request->page;
		page->poll_in_flight = FALSE;
		if (page->poll_cancel == request->cancel)
		{
			g_clear_object(&page->poll_cancel);
		}
		if (ok)
			prefplugin_page_refresh(page);
		else
			page_show_error(page, message);
	}
	page_request_free(request);
}

static void pack_start(GtkWidget *box, GtkWidget *child, gboolean expand)
{
	gtk_box_append(GTK_BOX(box), child);
	if (expand)
	{
		gtk_widget_set_hexpand(child, TRUE);
		gtk_widget_set_vexpand(child, TRUE);
	}
}
static gpointer selected_plugin(PrefPluginPage *page)
{
	if (page->selected < 0)
		return NULL;
	return g_list_nth_data(page->ops->list(), page->selected);
}
static void update_sensitivity(PrefPluginPage *page)
{
	gpointer plugin = selected_plugin(page);
	const PrefPluginOps *ops = page->ops;
	if (page->configure)
		gtk_widget_set_sensitive(page->configure,
					 plugin && ops->has_configure(plugin));
	if (page->about)
		gtk_widget_set_sensitive(page->about,
					 plugin && ops->has_about(plugin));
	if (page->dropdown)
		gtk_widget_set_sensitive(page->dropdown, ops->list() != NULL);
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
static void action_ready(gboolean ok, const gchar *message, gpointer data)
{
	PageRequest *request = data;
	PrefPluginPage *page;
	gboolean canceled = g_cancellable_is_cancelled(request->cancel);

	if (!canceled)
	{
		page = request->page;
		if (!ok)
			page_show_error(page, message);
		if (request->kind == REQUEST_ACTION)
			prefplugin_page_refresh(page);
	}
	page_request_free(request);
}

static void row_enable_toggled(GtkCheckButton *button, gpointer data)
{
	PrefPluginPage *page = data;
	gint index;
	if (page->updating ||
	    (!page->ops->set_enabled && !page->ops->set_enabled_async))
		return;
	index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),
						  "prefplugin-index"));
	if (index < 0)
		return;
	if (page->ops->set_enabled_async)
	{
		PageRequest *request = g_new0 (PageRequest, 1);

		request->page = page;
		request->cancel = g_object_ref(page->life_cancel);
		request->kind = REQUEST_ACTION;
		page->ops->set_enabled_async(index,
			gtk_check_button_get_active(button),
			action_ready, request, page->life_cancel);
		return;
	}
	g_object_ref(button);
	page->ops->set_enabled(index, gtk_check_button_get_active(button));
	prefplugin_page_refresh(page);
	g_object_unref(button);
}
static gchar *plugin_label(PrefPluginPage *page, gpointer plugin)
{
	return page->ops->description(plugin);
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
static void clear_rows(GtkListBox *list)
{
	GtkListBoxRow *row;
	while ((row = gtk_list_box_get_row_at_index(list, 0)) != NULL)
		gtk_list_box_remove(list, GTK_WIDGET(row));
}
static void append_row(PrefPluginPage *page, const gchar *text, gint index)
{
	GtkListBox *list = GTK_LIST_BOX(page->list);
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *label = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_box_append(GTK_BOX(hbox), label);
	if (page->ops->has_enable && page->ops->enabled &&
	    (page->ops->set_enabled || page->ops->set_enabled_async))
	{
		GtkWidget *enable = gtk_check_button_new_with_label(_("Enabled"));
		gtk_widget_set_valign(enable, GTK_ALIGN_CENTER);
		gtk_widget_set_tooltip_text(enable, _("Enable this plugin"));
		gtk_check_button_set_active(GTK_CHECK_BUTTON(enable),
					    page->ops->enabled(index));
		g_object_set_data(G_OBJECT(enable), "prefplugin-index",
				  GINT_TO_POINTER(index));
		g_signal_connect(enable, "toggled",
				 G_CALLBACK(row_enable_toggled), page);
		gtk_box_append(GTK_BOX(hbox), enable);
	}
	gtk_widget_set_margin_start(hbox, 6);
	gtk_widget_set_margin_end(hbox, 6);
	gtk_widget_set_margin_top(hbox, 4);
	gtk_widget_set_margin_bottom(hbox, 4);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hbox);
	gtk_list_box_append(list, row);
}
static void refresh_list(PrefPluginPage *page)
{
	GtkAdjustment *adjustment;
	gdouble position;
	gint selected = page->selected;
	gint count = 0;
	GList *node;
	adjustment = gtk_scrolled_window_get_vadjustment
		(GTK_SCROLLED_WINDOW(page->scroller));
	position = gtk_adjustment_get_value(adjustment);
	page->updating = TRUE;
	clear_rows(GTK_LIST_BOX(page->list));
	for (node = page->ops->list(); node; node = node->next)
	{
		gchar *text = plugin_label(page, node->data);
		append_row(page, text, count);
		g_free(text);
		count++;
	}
	page->selected = (selected >= 0 && selected < count) ? selected : -1;
	if (page->selected >= 0)
		gtk_list_box_select_row(GTK_LIST_BOX(page->list),
			gtk_list_box_get_row_at_index(GTK_LIST_BOX(page->list),
						      page->selected));
	gtk_adjustment_set_value(adjustment, position);
	page->updating = FALSE;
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
static void refresh_dropdown(PrefPluginPage *page)
{
	const PrefPluginOps *ops = page->ops;
	GtkStringList *model;
	GList *node;
	gint count = 0;
	gint selected = page->selected;
	if (selected < 0 && ops->current)
		selected = ops->current();
	page->updating = TRUE;
	model = gtk_string_list_new(NULL);
	for (node = ops->list(); node; node = node->next)
	{
		gchar *text = plugin_label(page, node->data);
		gtk_string_list_append(model, text);
		g_free(text);
		count++;
	}
	gtk_drop_down_set_model(GTK_DROP_DOWN(page->dropdown),
				G_LIST_MODEL(model));
	g_object_unref(model);
	if (selected < 0 || selected >= count)
	{
		gtk_drop_down_set_selected(GTK_DROP_DOWN(page->dropdown),
					   count > 0 ? 0 : GTK_INVALID_LIST_POSITION);
		page->selected = count > 0 ? 0 : -1;
	}
	else
	{
		gtk_drop_down_set_selected(GTK_DROP_DOWN(page->dropdown),
					   selected);
		page->selected = selected;
	}
	if (page->baseline < 0)
		page->baseline = selected >= 0 && selected < count ?
				 selected : page->selected;
	page->updating = FALSE;
}
void prefplugin_page_refresh(PrefPluginPage *page)
{
	if (page->list)
		refresh_list(page);
	else
		refresh_dropdown(page);
	update_sensitivity(page);
}
static gboolean poll_timeout(gpointer data)
{
	PrefPluginPage *page = data;

	if (page->ops->reload_async)
	{
		PageRequest *request;

		if (page->poll_in_flight)
			return G_SOURCE_CONTINUE;
		if (!page->poll_cancel)
			page->poll_cancel = g_cancellable_new();
		request = g_new0 (PageRequest, 1);
		request->page = page;
		request->cancel = g_object_ref(page->poll_cancel);
		request->kind = REQUEST_RELOAD;
		page->poll_in_flight = TRUE;
		page->ops->reload_async(reload_ready, request,
					page->poll_cancel);
		return G_SOURCE_CONTINUE;
	}
	if (page->ops->reload)
		page->ops->reload();
	prefplugin_page_refresh(page);
	return G_SOURCE_CONTINUE;
}
static void poll_stop(PrefPluginPage *page)
{
	if (page->poll_source)
	{
		g_source_remove(page->poll_source);
		page->poll_source = 0;
	}
	if (page->poll_cancel)
		g_cancellable_cancel(page->poll_cancel);
	g_clear_object(&page->poll_cancel);
	page->poll_in_flight = FALSE;
}
static void poll_start(PrefPluginPage *page)
{
	if (page->poll_source || !page->visible)
		return;
	page->poll_source = g_timeout_add(page->poll_interval_ms, poll_timeout,
					  page);
}
void prefplugin_page_set_visible(PrefPluginPage *page, gboolean visible)
{
	if (page->visible == visible)
		return;
	page->visible = visible;
	if (visible)
		poll_start(page);
	else
		poll_stop(page);
}
void prefplugin_page_set_poll_interval(PrefPluginPage *page, guint interval_ms)
{
	gboolean running = page->poll_source != 0;
	page->poll_interval_ms = interval_ms;
	if (running)
	{
		poll_stop(page);
		poll_start(page);
	}
}
static void page_destroyed(GtkWidget *widget, gpointer data)
{
	PrefPluginPage *page = data;
	(void) widget;
	poll_stop(page);
	if (page->life_cancel)
		g_cancellable_cancel(page->life_cancel);
	g_clear_object(&page->life_cancel);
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
PrefPluginPage *prefplugin_page_new(const PrefPluginOps *ops)
{
	PrefPluginPage *page = g_new0(PrefPluginPage, 1);
	GtkWidget *vbox, *row, *buttons;
	gint list_height;
	page->ops = ops;
	page->selected = -1;
	page->baseline = -2;
	page->poll_interval_ms = DEFAULT_POLL_INTERVAL_MS;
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
		page->scroller = gtk_scrolled_window_new();
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(page->scroller),
					       GTK_POLICY_AUTOMATIC,
					       GTK_POLICY_AUTOMATIC);
		gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(page->scroller),
					      page->list);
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

void prefplugin_page_commit_async(PrefPluginPage *page,
				  PrefPluginCommitDone done, gpointer data)
{
	PageRequest *request;
	gboolean ok;

	if (!page->ops->deferred_commit || page->selected < 0 ||
	    page->selected == page->baseline || !page->ops->commit_async)
	{
		if (page->ops->deferred_commit && page->selected >= 0 &&
		    page->selected != page->baseline &&
		    !page->ops->commit_async)
		{
			ok = prefplugin_page_commit(page);
			done(ok, data);
			return;
		}
		done(TRUE, data);
		return;
	}
	request = g_new0 (PageRequest, 1);
	request->page = page;
	request->cancel = g_object_ref(page->life_cancel);
	request->kind = REQUEST_COMMIT;
	request->index = page->selected;
	request->commit_done = done;
	request->commit_data = data;
	page->ops->commit_async(page->selected, commit_ready, request,
				page->life_cancel);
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
	gpointer plugin = page ? selected_plugin(page) : NULL;
	return plugin && page->ops->has_configure &&
	       page->ops->has_configure(plugin);
}
gboolean prefplugin_page_can_about(PrefPluginPage *page)
{
	gpointer plugin = page ? selected_plugin(page) : NULL;
	return plugin && page->ops->has_about && page->ops->has_about(plugin);
}
void prefplugin_page_configure_selected(PrefPluginPage *page)
{
	if (!page || page->selected < 0)
		return;
	if (page->ops->configure_async)
	{
		PageRequest *request = g_new0 (PageRequest, 1);

		request->page = page;
		request->cancel = g_object_ref(page->life_cancel);
		request->kind = REQUEST_CONFIGURE;
		page->ops->configure_async(page->selected, action_ready,
					   request, page->life_cancel);
		return;
	}
	if (page->ops->configure)
		page->ops->configure(page->selected);
}
void prefplugin_page_about_selected(PrefPluginPage *page)
{
	if (!page || page->selected < 0)
		return;
	if (page->ops->about_async)
	{
		PageRequest *request = g_new0 (PageRequest, 1);

		request->page = page;
		request->cancel = g_object_ref(page->life_cancel);
		request->kind = REQUEST_ABOUT;
		page->ops->about_async(page->selected, action_ready,
				       request, page->life_cancel);
		return;
	}
	if (page->ops->about)
		page->ops->about(page->selected);
}
void prefplugin_page_append_footer(PrefPluginPage *page, GtkWidget *footer)
{
	if (!page || !footer)
		return;
	gtk_box_append(GTK_BOX(gtk_frame_get_child(GTK_FRAME(page->frame))),
		       footer);
}
