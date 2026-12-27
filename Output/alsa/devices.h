#ifndef XMMS_ALSA_DEVICES_H
#define XMMS_ALSA_DEVICES_H

#include <gio/gio.h>
#include <glib.h>

typedef struct
{
	GArray *cards;
	GPtrArray *labels;
	gint selected;
} AlsaCardList;

typedef struct
{
	GPtrArray *ids;
	GPtrArray *labels;
} AlsaDeviceList;

typedef struct
{
	GPtrArray *names;
} AlsaMixerList;

AlsaCardList *alsa_probe_cards(gint active, GCancellable *cancel);
void alsa_card_list_free(AlsaCardList *list);
AlsaDeviceList *alsa_probe_devices(GCancellable *cancel);
void alsa_device_list_free(AlsaDeviceList *list);
AlsaMixerList *alsa_probe_mixer_devices(gint card, GCancellable *cancel);
void alsa_mixer_list_free(AlsaMixerList *list);

#endif
