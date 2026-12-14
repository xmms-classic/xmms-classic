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
#include <stdio.h>

static GtkWidget *configure_win = NULL;
static GtkWidget *buffer_time_spin, *period_time_spin;
static GtkWidget *softvolume_toggle_button, *thread_buffer_time_spin;

static GtkWidget *devices_entry, *devices_drop;
static GtkWidget *mixer_devices_box, *mixer_devices_entry, *mixer_devices_drop;
static GPtrArray *device_ids = NULL;
static GArray *card_ids = NULL;

static int current_mixer_card;

#define GET_SPIN_INT(spin) \
	gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin))
#define GET_TOGGLE(tb) gtk_check_button_get_active(GTK_CHECK_BUTTON(tb))
#define GET_CHARS(edit) gtk_editable_get_chars(GTK_EDITABLE(edit), 0, -1)

static void configure_win_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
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
	ConfigFile *cfgfile = xmms_cfg_open_default_file();

	xmms_cfg_write_int(cfgfile, "ALSA", "buffer_time", alsa_cfg.buffer_time);
	xmms_cfg_write_int(cfgfile, "ALSA", "period_time", alsa_cfg.period_time);
	xmms_cfg_write_int(cfgfile, "ALSA", "thread_buffer_time", alsa_cfg.thread_buffer_time);
	xmms_cfg_write_string(cfgfile,"ALSA","pcm_device", alsa_cfg.pcm_device);
	xmms_cfg_write_int(cfgfile, "ALSA", "mixer_card", alsa_cfg.mixer_card);
	xmms_cfg_write_string(cfgfile,"ALSA","mixer_device", alsa_cfg.mixer_device);
	xmms_cfg_write_boolean(cfgfile, "ALSA", "soft_volume",
			       alsa_cfg.soft_volume);
	xmms_cfg_write_int(cfgfile, "ALSA", "volume_left", alsa_cfg.vol.left);
	xmms_cfg_write_int(cfgfile, "ALSA", "volume_right", alsa_cfg.vol.right);
	xmms_cfg_write_default_file(cfgfile);
	xmms_cfg_free(cfgfile);
}

static int get_cards(GtkDropDown * dropdown, int active)
{
	int card = -1, err, set = 0, curr = -1;
	GtkStringList *cards;
	char *label;

	if (card_ids)
		g_array_free(card_ids, TRUE);
	card_ids = g_array_new(FALSE, FALSE, sizeof (int));
	cards = gtk_string_list_new(NULL);

	if ((err = snd_card_next(&card)) != 0)
		g_warning("snd_next_card() failed: %s", snd_strerror(-err));

	while (card > -1)
	{
		curr++;
		if (card == active)
			set = curr;
		if ((err = snd_card_get_name(card, &label)) != 0)
		{
			g_warning("snd_carg_get_name() failed: %s",
				  snd_strerror(-err));
			break;
		}
		g_array_append_val(card_ids, card);
		gtk_string_list_append(cards, label);
		if ((err = snd_card_next(&card)) != 0)
		{
			g_warning("snd_next_card() failed: %s",
				  snd_strerror(-err));
			break;
		}
	}

	gtk_drop_down_set_model(dropdown, G_LIST_MODEL(cards));
	g_object_unref(cards);
	return set;
}

static int get_mixer_devices(GtkDropDown * dropdown, int card)
{
	GList *items = NULL, *node;
	GtkStringList *list;
	const char **strv;
	guint old_n, i = 0, n;
	int err;
	snd_mixer_t *mixer;
	snd_mixer_elem_t *current;

	if ((err = alsa_get_mixer(&mixer, card)) < 0)
		return err;

	current = snd_mixer_first_elem(mixer);

	while (current)
	{
		const char *sname = snd_mixer_selem_get_name(current);
		if (snd_mixer_selem_is_active(current) &&
		    snd_mixer_selem_has_playback_volume(current))
			items = g_list_append(items, g_strdup(sname));
		current = snd_mixer_elem_next(current);
	}

	list = GTK_STRING_LIST(gtk_drop_down_get_model(dropdown));
	if (list)
	{
		old_n = g_list_model_get_n_items(G_LIST_MODEL(list));
		n = g_list_length(items);
		strv = g_new(const char *, n + 1);
		for (node = items; node; node = node->next)
			strv[i++] = node->data;
		strv[i] = NULL;
		gtk_string_list_splice(list, 0, old_n, strv);
		g_free(strv);
	}
	g_list_free_full(items, g_free);

	return 0;
}

static void get_devices_for_card(GtkStringList *list, int card)
{
	int pcm_device = -1, err;
	snd_pcm_info_t *pcm_info;
	snd_ctl_t *ctl;
	char dev[64], *card_name;

	sprintf(dev, "hw:%i", card);

	if ((err = snd_ctl_open(&ctl, dev, 0)) < 0)
	{
		printf("snd_ctl_open() failed: %s", snd_strerror(-err));
		return;
	}

	if ((err = snd_card_get_name(card, &card_name)) != 0)
	{
		g_warning("snd_card_get_name() failed: %s", snd_strerror(-err));
		card_name = _("Unknown soundcard");
	}

	snd_pcm_info_alloca(&pcm_info);

	for (;;)
	{
		char *device, *descr;
		if ((err = snd_ctl_pcm_next_device(ctl, &pcm_device)) < 0)
		{
			g_warning("snd_ctl_pcm_next_device() failed: %s",
				  snd_strerror(-err));
			pcm_device = -1;
		}
		if (pcm_device < 0)
			break;

		snd_pcm_info_set_device(pcm_info, pcm_device);
		snd_pcm_info_set_subdevice(pcm_info, 0);
		snd_pcm_info_set_stream(pcm_info, SND_PCM_STREAM_PLAYBACK);

		if ((err = snd_ctl_pcm_info(ctl, pcm_info)) < 0)
		{
			if (err != -ENOENT)
				g_warning("get_devices_for_card(): "
					  "snd_ctl_pcm_info() "
					  "failed (%d:%d): %s.", card,
					  pcm_device, snd_strerror(-err));
			continue;
		}

		device = g_strdup_printf("hw:%d,%d", card, pcm_device);
		descr = g_strconcat(card_name, ": ",
				    snd_pcm_info_get_name(pcm_info),
				    " (", device, ")", NULL);
		gtk_string_list_append(list, descr);
		g_ptr_array_add(device_ids, device);
		g_free(descr);
	}

	snd_ctl_close(ctl);
}

static void get_devices(GtkDropDown * dropdown)
{
	GtkStringList *list;
	int card = -1;
	int err = 0;
	char *descr, *device;

	if (device_ids)
		g_ptr_array_free(device_ids, TRUE);
	device_ids = g_ptr_array_new_with_free_func(g_free);
	list = gtk_string_list_new(NULL);

	descr = g_strdup_printf(_("Default PCM device (%s)"), "default");
	gtk_string_list_append(list, descr);
	g_free(descr);
	device = g_strdup("default");
	g_ptr_array_add(device_ids, device);

	if ((err = snd_card_next(&card)) != 0)
	{
		g_warning("snd_next_card() failed: %s", snd_strerror(-err));
	}
	else
	{
		while (card > -1)
		{
			get_devices_for_card(list, card);
			if ((err = snd_card_next(&card)) != 0)
			{
				g_warning("snd_next_card() failed: %s",
					  snd_strerror(-err));
				break;
			}
		}
	}

	gtk_drop_down_set_model(dropdown, G_LIST_MODEL(list));
	g_object_unref(list);
	gtk_drop_down_set_selected(dropdown, GTK_INVALID_LIST_POSITION);
}

static void device_selected_cb(GtkDropDown * dropdown, GParamSpec * pspec,
			       gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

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
	if (current_mixer_card == GPOINTER_TO_INT(card))
		return;
	current_mixer_card = GPOINTER_TO_INT(card);
	get_mixer_devices(GTK_DROP_DOWN(mixer_devices_drop),
			  current_mixer_card);
}

static void mixer_card_selected_cb(GtkDropDown * dropdown, GParamSpec * pspec,
				   gpointer data)
{
	guint index = gtk_drop_down_get_selected(dropdown);

	if (index == GTK_INVALID_LIST_POSITION || !card_ids ||
	    index >= card_ids->len)
		return;
	mixer_card_cb(GTK_WIDGET(dropdown),
		      GINT_TO_POINTER(g_array_index(card_ids, int, index)));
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
	GtkWidget *mixer_frame, *mixer_box, *mixer_table, *mixer_card_drop;
	GtkWidget *mixer_card_label, *mixer_device_label;
	GtkWidget *advanced_vbox, *card_vbox;
	GtkWidget *buffer_frame, *buffer_vbox, *buffer_table;
	GtkWidget *card_frame, *buffer_time_label, *period_time_label;
	GtkWidget *thread_buffer_time_label;
	GtkAdjustment *buffer_time_adj, *period_time_adj, *thread_buffer_time_adj;
	GtkWidget *bbox, *ok, *cancel;

	int mset;

	if (configure_win)
	{
		gtk_window_present(GTK_WINDOW(configure_win));
		return;
	}

	configure_win = gtk_window_new();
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
	devices_entry = gtk_entry_new();
	gtk_widget_set_hexpand(devices_entry, TRUE);
	gtk_box_append(GTK_BOX(devices_box), devices_entry);
	devices_drop = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(devices_box), devices_drop);
	gtk_box_append(GTK_BOX(adevice_box), devices_box);
	g_signal_connect(devices_drop, "notify::selected",
			 G_CALLBACK(device_selected_cb), devices_entry);
	get_devices(GTK_DROP_DOWN(devices_drop));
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

	softvolume_toggle_button = gtk_check_button_new_with_label(
		_("Use software volume control"));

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
	mset = get_cards(GTK_DROP_DOWN(mixer_card_drop),
			 alsa_cfg.mixer_card);
	gtk_widget_set_hexpand(mixer_card_drop, TRUE);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_card_drop, 1, 0, 1, 1);

	mixer_device_label = gtk_label_new(_("Mixer device:"));
	gtk_label_set_justify(GTK_LABEL(mixer_device_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(mixer_device_label), 0.0);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_device_label, 0, 1, 1, 1);

	mixer_devices_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	mixer_devices_entry = gtk_entry_new();
	gtk_widget_set_hexpand(mixer_devices_entry, TRUE);
	gtk_box_append(GTK_BOX(mixer_devices_box), mixer_devices_entry);
	mixer_devices_drop = gtk_drop_down_new(NULL, NULL);
	gtk_box_append(GTK_BOX(mixer_devices_box), mixer_devices_drop);
	gtk_widget_set_hexpand(mixer_devices_drop, TRUE);
	gtk_grid_attach(GTK_GRID(mixer_table), mixer_devices_box, 1, 1, 1, 1);

	g_signal_connect(mixer_devices_drop, "notify::selected",
			 G_CALLBACK(mixer_device_selected_cb),
			 mixer_devices_entry);
	get_mixer_devices(GTK_DROP_DOWN(mixer_devices_drop),
			  alsa_cfg.mixer_card);
	gtk_editable_set_text(GTK_EDITABLE(mixer_devices_entry),
			      alsa_cfg.mixer_device);

	g_signal_connect(mixer_card_drop, "notify::selected",
			 G_CALLBACK(mixer_card_selected_cb), NULL);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(mixer_card_drop), mset);
	if (card_ids && mset < card_ids->len)
		mixer_card_cb(GTK_WIDGET(mixer_card_drop),
			      GINT_TO_POINTER(g_array_index(card_ids, int,
							    mset)));

	g_signal_connect(softvolume_toggle_button, "toggled",
			 G_CALLBACK(softvolume_toggle_cb), mixer_card_drop);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(softvolume_toggle_button),
				     alsa_cfg.soft_volume);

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
	buffer_time_spin = gtk_spin_button_new(buffer_time_adj, 8, 0);
	gtk_widget_set_size_request(buffer_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), buffer_time_spin, 1, 0, 1, 1);

	period_time_label = gtk_label_new(_("Period time (ms):"));
	gtk_label_set_justify(GTK_LABEL(period_time_label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(period_time_label), 0.0);
	gtk_grid_attach(GTK_GRID(buffer_table), period_time_label, 0, 1, 1, 1);
	period_time_adj = gtk_adjustment_new(alsa_cfg.period_time,
					     1, 500, 1, 100, 100);
	period_time_spin = gtk_spin_button_new(period_time_adj, 8, 0);

	gtk_widget_set_size_request(period_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), period_time_spin, 1, 1, 1, 1);


	buffer_frame = gtk_frame_new(_("XMMS Classic:"));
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
	thread_buffer_time_spin =
		gtk_spin_button_new(thread_buffer_time_adj, 8, 0);

	gtk_widget_set_size_request(thread_buffer_time_spin, 60, -1);
	gtk_grid_attach(GTK_GRID(buffer_table), thread_buffer_time_spin, 1, 0, 1, 1);

	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), advanced_vbox,
				 gtk_label_new(_("Advanced settings")));

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);

	ok = gtk_button_new_with_label(_("OK"));
	g_signal_connect(ok, "clicked", G_CALLBACK(configure_win_ok_cb), NULL);
	gtk_box_append(GTK_BOX(bbox), ok);
	gtk_window_set_default_widget(GTK_WINDOW(configure_win), ok);

	cancel = gtk_button_new_with_label(_("Cancel"));
	g_signal_connect_swapped(cancel, "clicked",
				 G_CALLBACK(gtk_window_destroy), configure_win);
	gtk_box_append(GTK_BOX(bbox), cancel);

	gtk_window_present(GTK_WINDOW(configure_win));
}
