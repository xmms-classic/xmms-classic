#ifndef TEST_ALSA_FIXTURE_H
#define TEST_ALSA_FIXTURE_H

#include <glib.h>
#include <string.h>

#include "../Output/alsa/alsa.h"

struct alsa_config alsa_cfg;

static void alsa_cfg_reset(int mixer_card)
{
	memset(&alsa_cfg, 0, sizeof alsa_cfg);
	alsa_cfg.mixer_card = mixer_card;
	alsa_cfg.mixer_device = g_strdup("PCM");
	alsa_cfg.vol.left = 73;
	alsa_cfg.vol.right = 41;
}

static void alsa_cfg_clear(void)
{
	g_free(alsa_cfg.mixer_device);
	memset(&alsa_cfg, 0, sizeof alsa_cfg);
}

static void assert_software_volume_roundtrip(void)
{
	int left = -1;
	int right = -1;

	alsa_get_volume(&left, &right);
	g_assert_true(alsa_cfg.soft_volume);
	g_assert_cmpint(left, ==, 73);
	g_assert_cmpint(right, ==, 41);

	alsa_set_volume(35, 65);
	alsa_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 35);
	g_assert_cmpint(right, ==, 65);
}

#endif
