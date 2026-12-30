/*  XMMS - ALSA output plugin
 *  Copyright (C) 2001-2003 Matthieu Sozeau <mattam@altern.org>
 *  Copyright (C) 2003-2005 Haavard Kvaalen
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
#include "alsa.h"
#include "devices.h"
#include "libxmms/work.h"
#include <stdio.h>

static GtkWidget *configure_win = NULL;
static GtkWidget *buffer_time_spin, *period_time_spin;
static GtkWidget *softvolume_toggle_button, *thread_buffer_time_spin;

static GtkWidget *devices_entry, *devices_drop;
static GtkWidget *mixer_devices_box, *mixer_devices_entry, *mixer_devices_drop;
static GtkWidget *mixer_card_drop;
static GPtrArray *device_ids = NULL;
static GArray *card_ids = NULL;
static XmmsWork *cards_work;
static XmmsWork *devices_work;
static XmmsWork *mixer_work;
static gboolean updating_cards;

static int current_mixer_card;

static GtkWidget *named_widget(GtkWidget *widget, const gchar *name)
{
	gtk_widget_set_name(widget, name);
	return widget;
}

#define GET_SPIN_INT(spin) \
	gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin))
#define GET_TOGGLE(tb) gtk_check_button_get_active(GTK_CHECK_BUTTON(tb))
#define GET_CHARS(edit) gtk_editable_get_chars(GTK_EDITABLE(edit), 0, -1)

static void clear_lists(void)
{
	if (device_ids)
	{
		g_ptr_array_free(device_ids, TRUE);
		device_ids = NULL;
	}
	if (card_ids)
	{
		g_array_free(card_ids, TRUE);
		card_ids = NULL;
	}
}

static void release_work(XmmsWork **slot)
{
	XmmsWork *work = *slot;

	if (!work)
		return;
	*slot = NULL;
	xmms_work_free(work);
}

static void configure_win_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
	release_work(&cards_work);
	release_work(&devices_work);
	release_work(&mixer_work);
	clear_lists();
	configure_win = NULL;
	devices_entry = devices_drop = NULL;
	mixer_devices_box = mixer_devices_entry = mixer_devices_drop = NULL;
	mixer_card_drop = NULL;
	buffer_time_spin = period_time_spin = NULL;
	thread_buffer_time_spin = softvolume_toggle_button = NULL;
}

static void configure_win_ok_cb(GtkWidget * w, gpointer data)
{
	g_free(alsa_cfg.pcm_device);
	alsa_cfg.pcm_device = GET_CHARS(devices_entry);
	alsa_cfg.buffer_time = GET_SPIN_INT(buffer_time_spin);
	alsa_cfg.period_time = GET_SPIN_INT(period_time_spin);
	alsa_cfg.thread_buffer_time = GET_SPIN_INT(thread_buffer_time_spin);
	alsa_cfg.soft_volume = GET_TOGGLE(softvolume_toggle_button);
	alsa_cfg.mixer_card = current_mixer_card;
	g_free(alsa_cfg.mixer_device);
	alsa_cfg.mixer_device = GET_CHARS(mixer_devices_entry);

	alsa_save_config();
	gtk_window_destroy(GTK_WINDOW(configure_win));
}

void alsa_save_config(void)
{
	gchar bt[16], pt[16], tbt[16], mc[16], vl[16], vr[16];
	g_snprintf(bt, sizeof bt, "%d", alsa_cfg.buffer_time);
	g_snprintf(pt, sizeof pt, "%d", alsa_cfg.period_time);
	g_snprintf(tbt, sizeof tbt, "%d", alsa_cfg.thread_buffer_time);
	g_snprintf(mc, sizeof mc, "%d", alsa_cfg.mixer_card);
	g_snprintf(vl, sizeof vl, "%d", alsa_cfg.vol.left);
	g_snprintf(vr, sizeof vr, "%d", alsa_cfg.vol.right);
	XmmsCfgChange changes[] = {
		{ "ALSA", "buffer_time", bt },
		{ "ALSA", "period_time", pt },
		{ "ALSA", "thread_buffer_time", tbt },
		{ "ALSA", "pcm_device", alsa_cfg.pcm_device },
		{ "ALSA", "mixer_card", mc },
		{ "ALSA", "mixer_device", alsa_cfg.mixer_device },
		{ "ALSA", "soft_volume", alsa_cfg.soft_volume ? "TRUE" : "FALSE" },
		{ "ALSA", "volume_left", vl },
		{ "ALSA", "volume_right", vr },
	};
	xmms_cfg_apply_default_changes(changes, G_N_ELEMENTS(changes));
}

static void free_card_list(gpointer data)
{
	alsa_card_list_free(data);
}

static void free_device_list(gpointer data)
{
	alsa_device_list_free(data);
}

static void free_mixer_list(gpointer data)
{
	alsa_mixer_list_free(data);
}

static gpointer probe_cards_run(gpointer data, GCancellable *cancel)
{
	return alsa_probe_cards(GPOINTER_TO_INT(data), cancel);
}

static gpointer probe_devices_run(gpointer data, GCancellable *cancel)
{
	(void) data;
	return alsa_probe_devices(cancel);
}

static gpointer probe_mixer_run(gpointer data, GCancellable *cancel)
{
	return alsa_probe_mixer_devices(GPOINTER_TO_INT(data), cancel);
}

static void request_mixer_devices(int card);

static void cards_done(gpointer result, gpointer data)
{
	AlsaCardList *list = result;
	GtkStringList *model;
	gint selected;
	guint i;

	(void) data;
	release_work(&cards_work);
	if (!list)
		return;
	model = gtk_string_list_new(NULL);
	selected = list->selected;
	for (i = 0; i < list->labels->len; i++)
		gtk_string_list_append(model,
			g_ptr_array_index(list->labels, i));
	if (card_ids)
		g_array_free(card_ids, TRUE);
	card_ids = g_array_new(FALSE, FALSE, sizeof (gint));
	for (i = 0; i < list->cards->len; i++)
		g_array_append_val(card_ids, g_array_index(list->cards,
							   gint, i));
	if (selected < 0 && list->cards->len > 0)
		selected = 0;
	updating_cards = TRUE;
	gtk_drop_down_set_model(GTK_DROP_DOWN(mixer_card_drop),
				G_LIST_MODEL(model));
	g_object_unref(model);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(mixer_card_drop),
				   selected >= 0 ?
				   (guint) selected :
				   GTK_INVALID_LIST_POSITION);
	updating_cards = FALSE;
	if (selected >= 0 && selected < (gint) card_ids->len)
	{
		current_mixer_card = g_array_index(card_ids, gint, selected);
		request_mixer_devices(current_mixer_card);
	}
}

static void devices_done(gpointer result, gpointer data)
{
	AlsaDeviceList *list = result;
	GtkStringList *model;
	guint i;

	(void) data;
	release_work(&devices_work);
	if (!list)
		return;
	model = gtk_string_list_new(NULL);
	if (device_ids)
		g_ptr_array_free(device_ids, TRUE);
	device_ids = g_ptr_array_new_with_free_func(g_free);
	for (i = 0; i < list->labels->len; i++)
		gtk_string_list_append(model,
			g_ptr_array_index(list->labels, i));
	for (i = 0; i < list->ids->len; i++)
		g_ptr_array_add(device_ids,
			g_strdup(g_ptr_array_index(list->ids, i)));
	gtk_drop_down_set_model(GTK_DROP_DOWN(devices_drop),
				G_LIST_MODEL(model));
	g_object_unref(model);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(devices_drop),
				   GTK_INVALID_LIST_POSITION);
}

static void mixer_done(gpointer result, gpointer data)
{
	AlsaMixerList *list = result;
	GtkStringList *model;
	guint i;

	(void) data;
	release_work(&mixer_work);
	if (!list)
		return;
	model = gtk_string_list_new(NULL);
	for (i = 0; i < list->names->len; i++)
		gtk_string_list_append(model,
			g_ptr_array_index(list->names, i));
	gtk_drop_down_set_model(GTK_DROP_DOWN(mixer_devices_drop),
				G_LIST_MODEL(model));
	g_object_unref(model);
}

static void request_mixer_devices(int card)
{
	release_work(&mixer_work);
	if (!mixer_devices_drop)
		return;
	mixer_work = xmms_work_new(NULL);
	if (!xmms_work_submit(mixer_work, "dialog.alsa-mixer",
			      probe_mixer_run, GINT_TO_POINTER(card),
			      NULL, free_mixer_list, mixer_done, NULL,
			      NULL, NULL))
		release_work(&mixer_work);
}

static void device_selected_cb(GtkDropDown * dropdown, GParamSpec * pspec,
			       gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	(void) pspec;
	if (index == GTK_INVALID_LIST_POSITION || !device_ids ||
	    index >= device_ids->len)
		return;
	gtk_editable_set_text(GTK_EDITABLE(data),
			      g_ptr_array_index(device_ids, index));
	gtk_drop_down_set_selected(dropdown, GTK_INVALID_LIST_POSITION);
}

static void mixer_device_selected_cb(GtkDropDown * dropdown, GParamSpec * pspec,
				     gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);
	GListModel *model = gtk_drop_down_get_model(dropdown);
	gpointer item;

	(void) pspec;
	if (index == GTK_INVALID_LIST_POSITION)
		return;
	item = g_list_model_get_item(model, index);
	if (!item)
		return;
	gtk_editable_set_text(GTK_EDITABLE(data),
			      gtk_string_object_get_string(GTK_STRING_OBJECT(item)));
	g_object_unref(item);
	gtk_drop_down_set_selected(dropdown, GTK_INVALID_LIST_POSITION);
}

static void mixer_card_cb(GtkWidget * widget, gpointer card)
{
	(void) widget;
	if (current_mixer_card == GPOINTER_TO_INT(card))
		return;
	current_mixer_card = GPOINTER_TO_INT(card);
	request_mixer_devices(current_mixer_card);
}

static void mixer_card_selected_cb(GtkDropDown * dropdown, GParamSpec * pspec,
				   gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	(void) pspec;
	(void) data;
	if (updating_cards || index == GTK_INVALID_LIST_POSITION ||
	    !card_ids || index >= card_ids->len)
		return;
	mixer_card_cb(GTK_WIDGET(dropdown),
		      GINT_TO_POINTER(g_array_index(card_ids, gint, index)));
}

static void softvolume_toggle_cb(GtkCheckButton * widget, gpointer data)
{
	gboolean softvolume = gtk_check_button_get_active(widget);
	gtk_widget_set_sensitive(GTK_WIDGET(data), !softvolume);
	gtk_widget_set_sensitive(mixer_devices_box, !softvolume);
}

void alsa_configure(void)
{
	GtkWidget *vbox, *notebook;
	GtkWidget *dev_vbox, *adevice_frame, *adevice_box;
	GtkWidget *devices_box;
	GtkWidget *mixer_frame, *mixer_box, *mixer_table;
	GtkWidget *mixer_card_label, *mixer_device_label;
	GtkWidget *advanced_vbox, *card_vbox;
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *card_frame, *buffer_time_label, *period_time_label;
	GtkWidget *thread_buffer_time_label;
	GtkAdjustment *buffer_time_adj, *period_time_adj, *thread_buffer_time_adj;
	GtkWidget *bbox, *ok, *cancel;

	if (configure_win)
	{
		gtk_window_present(GTK_WINDOW(configure_win));
		return;
	}

	current_mixer_card = alsa_cfg.mixer_card;
	configure_win = gtk_window_new();
	xmms_work_track_window(configure_win);
	g_signal_connect(configure_win, "destroy",
			 G_CALLBACK(configure_win_destroyed), &configure_win);
	gtk_window_set_title(GTK_WINDOW(configure_win),
			     _("ALSA Driver configuration"));
	gtk_window_set_resizable(GTK_WINDOW(configure_win), TRUE);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(configure_win), vbox);

	notebook = gtk_notebook_new();
	gtk_box_append(GTK_BOX(vbox), notebook);
	gtk_widget_set_hexpand(notebook, TRUE);
	gtk_widget_set_vexpand(notebook, TRUE);

	dev_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(dev_vbox, 5);
	gtk_widget_set_margin_end(dev_vbox, 5);
	gtk_widget_set_margin_top(dev_vbox, 5);
	gtk_widget_set_margin_bottom(dev_vbox, 5);

	adevice_frame = gtk_frame_new(_("Audio device:"));
	gtk_box_append(GTK_BOX(dev_vbox), adevice_frame);

	adevice_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(adevice_box, 5);
	gtk_widget_set_margin_end(adevice_box, 5);
	gtk_widget_set_margin_top(adevice_box, 5);
	gtk_widget_set_margin_bottom(adevice_box, 5);
	gtk_frame_set_child(GTK_FRAME(adevice_frame), adevice_box);

	devices_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	devices_entry = named_widget(gtk_entry_new(), "alsa-pcm-device");
	gtk_widget_set_hexpand(devices_entry, TRUE);
	gtk_box_append(GTK_BOX(devices_box), devices_entry);
	devices_drop = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(devices_box), devices_drop);
	gtk_box_append(GTK_BOX(adevice_box), devices_box);
	g_signal_connect(devices_drop, "notify::selected",
			 G_CALLBACK(device_selected_cb), devices_entry);
	gtk_editable_set_text(GTK_EDITABLE(devices_entry),
			      alsa_cfg.pcm_device);

	mixer_frame = gtk_frame_new(_("Mixer:"));
	gtk_box_append(GTK_BOX(dev_vbox), mixer_frame);

	mixer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(mixer_box, 5);
	gtk_widget_set_margin_end(mixer_box, 5);
	gtk_widget_set_margin_top(mixer_box, 5);
	gtk_widget_set_margin_bottom(mixer_box, 5);
	gtk_frame_set_child(GTK_FRAME(mixer_frame), mixer_box);

	softvolume_toggle_button = named_widget(gtk_check_button_new_with_label(
		_("Use software volume control")), "alsa-soft-volume");

	gtk_box_append(GTK_BOX(mixer_box), softvolume_toggle_button);

	mixer_table = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(mixer_table), 5);
	gtk_grid_set_column_spacing(GTK_GRID(mixer_table), 5);
	gtk_box_append(GTK_BOX(mixer_box), mixer_table);

	mixer_card_label = gtk_label_new(_("Mixer card:"));
	gtk_label_set_justify(GTK_LABEL(mixer_card_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(mixer_card_label), 0.0);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_card_label, 0, 0, 1, 1);

	mixer_card_drop = gtk_drop_down_new(NULL, NULL);
	gtk_widget_set_hexpand(mixer_card_drop, TRUE);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_card_drop, 1, 0, 1, 1);

	mixer_device_label = gtk_label_new(_("Mixer device:"));
	gtk_label_set_justify(GTK_LABEL(mixer_device_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(mixer_device_label), 0.0);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_device_label, 0, 1, 1, 1);

	mixer_devices_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	mixer_devices_entry = named_widget(gtk_entry_new(), "alsa-mixer-device");
	gtk_widget_set_hexpand(mixer_devices_entry, TRUE);
	gtk_box_append(GTK_BOX(mixer_devices_box), mixer_devices_entry);
	mixer_devices_drop = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(mixer_devices_box), mixer_devices_drop);
	gtk_widget_set_hexpand(mixer_devices_drop, TRUE);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_devices_box, 1, 1, 1, 1);

	g_signal_connect(mixer_devices_drop, "notify::selected",
			 G_CALLBACK(mixer_device_selected_cb),
			 mixer_devices_entry);
	gtk_editable_set_text(GTK_EDITABLE(mixer_devices_entry),
			      alsa_cfg.mixer_device);

	g_signal_connect(mixer_card_drop, "notify::selected",
			 G_CALLBACK(mixer_card_selected_cb), NULL);

	g_signal_connect(softvolume_toggle_button, "toggled",
			 G_CALLBACK(softvolume_toggle_cb), mixer_card_drop);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(softvolume_toggle_button),
				     alsa_cfg.soft_volume);

	cards_work = xmms_work_new(NULL);
	if (!xmms_work_submit(cards_work, "dialog.alsa-cards",
			      probe_cards_run,
			      GINT_TO_POINTER(current_mixer_card),
			      NULL, free_card_list, cards_done, NULL,
			      NULL, NULL))
		release_work(&cards_work);
	devices_work = xmms_work_new(NULL);
	if (!xmms_work_submit(devices_work, "dialog.alsa-devices",
			      probe_devices_run, NULL, NULL,
			      free_device_list, devices_done, NULL,
			      NULL, NULL))
		release_work(&devices_work);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), dev_vbox,
				 gtk_label_new(_("Device settings")));


	advanced_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(advanced_vbox, 5);
	gtk_widget_set_margin_end(advanced_vbox, 5);
	gtk_widget_set_margin_top(advanced_vbox, 5);
	gtk_widget_set_margin_bottom(advanced_vbox, 5);

	card_frame = gtk_frame_new(_("Soundcard:"));
	gtk_box_append(GTK_BOX(advanced_vbox), card_frame);
	gtk_widget_set_hexpand(card_frame, TRUE);
	gtk_widget_set_vexpand(card_frame, TRUE);

	card_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(card_frame), card_vbox);

	gtk_widget_set_margin_start(card_vbox, 5);
	gtk_widget_set_margin_end(card_vbox, 5);
	gtk_widget_set_margin_top(card_vbox, 5);
	gtk_widget_set_margin_bottom(card_vbox, 5);

	buffer_table = gtk_grid_new();
	gtk_grid_set_row_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_grid_set_column_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_grid_set_row_spacing(GTK_GRID(buffer_table), 5);
	gtk_grid_set_column_spacing(GTK_GRID(buffer_table), 5);
	gtk_box_append(GTK_BOX(card_vbox), buffer_table);
	gtk_widget_set_hexpand(buffer_table, TRUE);
	gtk_widget_set_vexpand(buffer_table, TRUE);

	buffer_time_label = gtk_label_new(_("Buffer time (ms):"));
	gtk_label_set_justify(GTK_LABEL(buffer_time_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(buffer_time_label), 0.0);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_time_label, 0, 0, 1, 1);

	buffer_time_adj = gtk_adjustment_new(alsa_cfg.buffer_time,
					     200, 10000, 100, 100, 100);
	buffer_time_spin = named_widget(gtk_spin_button_new(buffer_time_adj, 8, 0), "alsa-buffer-time");
	gtk_widget_set_size_request(buffer_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_time_spin, 1, 0, 1, 1);

	period_time_label = gtk_label_new(_("Period time (ms):"));
	gtk_label_set_justify(GTK_LABEL(period_time_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(period_time_label), 0.0);
	gtk_grid_attach(GTK_GRID(buffer_table), period_time_label, 0, 1, 1, 1);
	period_time_adj = gtk_adjustment_new(alsa_cfg.period_time,
					     1, 500, 1, 100, 100);
	period_time_spin = named_widget(gtk_spin_button_new(period_time_adj, 8, 0), "alsa-period-time");

	gtk_widget_set_size_request(period_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), period_time_spin, 1, 1, 1, 1);


	buffer_frame = gtk_frame_new(_("XMMS:"));
	gtk_box_append(GTK_BOX(advanced_vbox), buffer_frame);
	gtk_widget_set_hexpand(buffer_frame, TRUE);
	gtk_widget_set_vexpand(buffer_frame, TRUE);

	buffer_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_frame_set_child(GTK_FRAME(buffer_frame), buffer_vbox);

	gtk_widget_set_margin_start(buffer_vbox, 5);
	gtk_widget_set_margin_end(buffer_vbox, 5);
	gtk_widget_set_margin_top(buffer_vbox, 5);
	gtk_widget_set_margin_bottom(buffer_vbox, 5);

	buffer_table = gtk_grid_new();
	gtk_grid_set_row_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_grid_set_column_homogeneous(GTK_GRID(buffer_table), TRUE);
	gtk_grid_set_row_spacing(GTK_GRID(buffer_table), 5);
	gtk_grid_set_column_spacing(GTK_GRID(buffer_table), 5);
	gtk_box_append(GTK_BOX(buffer_vbox), buffer_table);
	gtk_widget_set_hexpand(buffer_table, TRUE);
	gtk_widget_set_vexpand(buffer_table, TRUE);

	thread_buffer_time_label = gtk_label_new(_("Buffer time (ms):"));
	gtk_label_set_justify(GTK_LABEL(thread_buffer_time_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(thread_buffer_time_label), 0.0);
	gtk_grid_attach(GTK_GRID(buffer_table), thread_buffer_time_label, 0, 0, 1, 1);
	thread_buffer_time_adj = gtk_adjustment_new(alsa_cfg.thread_buffer_time,
						    1000, 10000, 100, 100, 100);
	thread_buffer_time_spin = named_widget(
		gtk_spin_button_new(thread_buffer_time_adj, 8, 0),
		"alsa-thread-buffer-time");

	gtk_widget_set_size_request(thread_buffer_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), thread_buffer_time_spin, 1, 0, 1, 1);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), advanced_vbox,
				 gtk_label_new(_("Advanced settings")));

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = named_widget(gtk_button_new_with_label(_("OK")), "alsa-ok");
	g_signal_connect(ok, "clicked", G_CALLBACK(configure_win_ok_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_present(GTK_WINDOW(configure_win));
}
