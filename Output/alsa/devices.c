/*  XMMS - ALSA output plugin
 *  Copyright (C) 2001-2003 Matthieu Sozeau <mattam@altern.org>
 *  Copyright (C) 2003-2005 Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "alsa.h"
#include "devices.h"

#include <errno.h>
#include <stdlib.h>

void alsa_card_list_free(AlsaCardList *list)
{
	if (!list)
		return;
	if (list->cards)
		g_array_free(list->cards, TRUE);
	if (list->labels)
		g_ptr_array_free(list->labels, TRUE);
	g_free(list);
}

void alsa_device_list_free(AlsaDeviceList *list)
{
	if (!list)
		return;
	if (list->ids)
		g_ptr_array_free(list->ids, TRUE);
	if (list->labels)
		g_ptr_array_free(list->labels, TRUE);
	g_free(list);
}

void alsa_mixer_list_free(AlsaMixerList *list)
{
	if (!list)
		return;
	if (list->names)
		g_ptr_array_free(list->names, TRUE);
	g_free(list);
}

AlsaCardList *alsa_probe_cards(gint active, GCancellable *cancel)
{
	AlsaCardList *list = g_new0(AlsaCardList, 1);
	gint card = -1;
	gint err;
	gint curr = -1;

	list->cards = g_array_new(FALSE, FALSE, sizeof (gint));
	list->labels = g_ptr_array_new_with_free_func(g_free);
	list->selected = -1;
	if (g_cancellable_is_cancelled(cancel))
		return list;
	err = snd_card_next(&card);
	if (err != 0)
		g_warning("snd_next_card() failed: %s", snd_strerror(-err));
	while (card > -1 && !g_cancellable_is_cancelled(cancel))
	{
		char *label = NULL;

		curr++;
		if (card == active)
			list->selected = curr;
		err = snd_card_get_name(card, &label);
		if (err != 0)
		{
			g_warning("snd_card_get_name() failed: %s",
				  snd_strerror(-err));
			break;
		}
		g_array_append_val(list->cards, card);
		g_ptr_array_add(list->labels, g_strdup(label));
		free(label);
		err = snd_card_next(&card);
		if (err != 0)
		{
			g_warning("snd_next_card() failed: %s",
				  snd_strerror(-err));
			break;
		}
	}
	if (list->selected < 0 && list->labels->len > 0)
		list->selected = 0;
	return list;
}

static void devices_for_card(AlsaDeviceList *list, gint card,
			     GCancellable *cancel)
{
	gint pcm_device = -1;
	gint err;
	snd_pcm_info_t *pcm_info;
	snd_ctl_t *ctl;
	gchar dev[64];
	char *card_name = NULL;

	g_snprintf(dev, sizeof (dev), "hw:%i", card);
	err = snd_ctl_open(&ctl, dev, 0);
	if (err < 0)
	{
		g_warning("snd_ctl_open() failed: %s", snd_strerror(-err));
		return;
	}
	err = snd_card_get_name(card, &card_name);
	if (err != 0)
	{
		g_warning("snd_card_get_name() failed: %s",
			  snd_strerror(-err));
		card_name = NULL;
	}
	snd_pcm_info_alloca(&pcm_info);
	while (!g_cancellable_is_cancelled(cancel))
	{
		char *device;
		char *descr;

		err = snd_ctl_pcm_next_device(ctl, &pcm_device);
		if (err < 0)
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
		err = snd_ctl_pcm_info(ctl, pcm_info);
		if (err < 0)
		{
			if (err != -ENOENT)
				g_warning("snd_ctl_pcm_info() failed (%d:%d): %s",
					  card, pcm_device,
					  snd_strerror(-err));
			continue;
		}
		device = g_strdup_printf("hw:%d,%d", card, pcm_device);
		descr = g_strconcat(card_name ? card_name : _("Unknown soundcard"),
				    ": ", snd_pcm_info_get_name(pcm_info),
				    " (", device, ")", NULL);
		g_ptr_array_add(list->labels, descr);
		g_ptr_array_add(list->ids, device);
	}
	if (card_name)
		free(card_name);
	snd_ctl_close(ctl);
}

AlsaDeviceList *alsa_probe_devices(GCancellable *cancel)
{
	AlsaDeviceList *list = g_new0(AlsaDeviceList, 1);
	gint card = -1;
	gint err;

	list->ids = g_ptr_array_new_with_free_func(g_free);
	list->labels = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(list->ids, g_strdup("default"));
	g_ptr_array_add(list->labels,
			g_strdup_printf(_("Default PCM device (%s)"), "default"));
	if (g_cancellable_is_cancelled(cancel))
		return list;
	err = snd_card_next(&card);
	if (err != 0)
		g_warning("snd_card_next() failed: %s", snd_strerror(-err));
	while (card > -1 && !g_cancellable_is_cancelled(cancel))
	{
		devices_for_card(list, card, cancel);
		err = snd_card_next(&card);
		if (err != 0)
		{
			g_warning("snd_card_next() failed: %s",
				  snd_strerror(-err));
			break;
		}
	}
	return list;
}

AlsaMixerList *alsa_probe_mixer_devices(gint card, GCancellable *cancel)
{
	AlsaMixerList *list = g_new0(AlsaMixerList, 1);
	snd_mixer_t *mixer = NULL;
	snd_mixer_elem_t *current;
	int err;

	list->names = g_ptr_array_new_with_free_func(g_free);
	if (g_cancellable_is_cancelled(cancel))
		return list;
	err = alsa_get_mixer(&mixer, card);
	if (err < 0)
		return list;
	current = snd_mixer_first_elem(mixer);
	while (current && !g_cancellable_is_cancelled(cancel))
	{
		if (snd_mixer_selem_is_active(current) &&
		    snd_mixer_selem_has_playback_volume(current))
			g_ptr_array_add(list->names,
				g_strdup(snd_mixer_selem_get_name(current)));
		current = snd_mixer_elem_next(current);
	}
	if (mixer)
		snd_mixer_close(mixer);
	return list;
}
