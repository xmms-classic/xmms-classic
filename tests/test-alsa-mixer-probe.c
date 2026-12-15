#include <glib.h>
#include <string.h>

#include "../Output/alsa/mixer.h"
#include "test-alsa-fixture.h"

#define MAX_FAKE_ELEMS 4

struct _snd_mixer {
	int unused;
};

struct _snd_mixer_elem {
	const char *name;
	long min, max;
	long left, right;
};

struct fake_selem_id {
	char name[48];
	unsigned int index;
};

static struct _snd_mixer_elem fake_elems[MAX_FAKE_ELEMS];
static unsigned int fake_elem_count;
static int probe_count;
static int message_count;
static char message_last[256];

size_t snd_mixer_selem_id_sizeof(void)
{
	return sizeof(struct fake_selem_id);
}

void snd_mixer_selem_id_set_name(snd_mixer_selem_id_t *obj, const char *val)
{
	struct fake_selem_id *id = (struct fake_selem_id *) obj;

	g_strlcpy(id->name, val, sizeof(id->name));
}

void snd_mixer_selem_id_set_index(snd_mixer_selem_id_t *obj, unsigned int val)
{
	((struct fake_selem_id *) obj)->index = val;
}

int snd_mixer_open(snd_mixer_t **pmixer, int mode)
{
	static struct _snd_mixer handle;

	(void) mode;
	probe_count++;
	*pmixer = &handle;
	return 0;
}

int snd_mixer_close(snd_mixer_t *m)
{
	(void) m;
	return 0;
}

int snd_mixer_attach(snd_mixer_t *m, const char *name)
{
	(void) m;
	(void) name;
	return 0;
}

int snd_mixer_selem_register(snd_mixer_t *m,
			     struct snd_mixer_selem_regopt *options,
			     snd_mixer_class_t **classp)
{
	(void) m;
	(void) options;
	(void) classp;
	return 0;
}

int snd_mixer_load(snd_mixer_t *m)
{
	(void) m;
	return 0;
}

int snd_mixer_handle_events(snd_mixer_t *m)
{
	(void) m;
	return 0;
}

snd_mixer_elem_t *snd_mixer_find_selem(snd_mixer_t *m,
				       const snd_mixer_selem_id_t *sid)
{
	const struct fake_selem_id *id = (const struct fake_selem_id *) sid;
	unsigned int i;

	(void) m;
	for (i = 0; i < fake_elem_count; i++)
		if (id->index == 0 && strcmp(fake_elems[i].name, id->name) == 0)
			return &fake_elems[i];
	return NULL;
}

int snd_mixer_selem_get_playback_volume(snd_mixer_elem_t *elem,
					snd_mixer_selem_channel_id_t channel,
					long *value)
{
	*value = (channel == SND_MIXER_SCHN_FRONT_LEFT) ? elem->left
							: elem->right;
	return 0;
}

int snd_mixer_selem_set_playback_volume(snd_mixer_elem_t *elem,
					snd_mixer_selem_channel_id_t channel,
					long value)
{
	if (channel == SND_MIXER_SCHN_FRONT_LEFT)
		elem->left = value;
	else
		elem->right = value;
	return 0;
}

int snd_mixer_selem_get_playback_volume_range(snd_mixer_elem_t *elem,
					      long *min, long *max)
{
	*min = elem->min;
	*max = elem->max;
	return 0;
}

int snd_mixer_selem_set_playback_volume_range(snd_mixer_elem_t *elem,
					      long min, long max)
{
	elem->min = min;
	elem->max = max;
	return 0;
}

const char *snd_strerror(int errnum)
{
	(void) errnum;
	return "fake error";
}

static void capture_message(const gchar *domain, GLogLevelFlags level,
			    const gchar *message, gpointer data)
{
	(void) domain;
	(void) level;
	(void) data;
	message_count++;
	g_strlcpy(message_last, message, sizeof(message_last));
}

static void fake_reset(void)
{
	memset(fake_elems, 0, sizeof(fake_elems));
	fake_elem_count = 0;
	probe_count = 0;
	message_count = 0;
	message_last[0] = '\0';
}

static void fake_add_element(const char *name, long left, long right)
{
	fake_elems[fake_elem_count].name = name;
	fake_elems[fake_elem_count].min = 0;
	fake_elems[fake_elem_count].max = 100;
	fake_elems[fake_elem_count].left = left;
	fake_elems[fake_elem_count].right = right;
	fake_elem_count++;
}

static void test_missing_element(void)
{
	fake_reset();
	alsa_cfg_reset(0);

	g_assert_cmpint(alsa_setup_mixer(), ==, -1);
	g_assert_cmpint(probe_count, ==, 1);
	g_assert_cmpint(message_count, ==, 1);
	g_assert_nonnull(strstr(message_last, "software volume"));

	alsa_cleanup_mixer();
	g_assert_cmpint(alsa_setup_mixer(), ==, -1);
	g_assert_cmpint(probe_count, ==, 1);
	g_assert_cmpint(message_count, ==, 1);

	assert_software_volume_roundtrip();

	g_assert_cmpint(alsa_setup_mixer(), ==, 0);
	g_assert_cmpint(probe_count, ==, 1);
	g_assert_cmpint(message_count, ==, 1);

	alsa_cleanup_mixer();
	alsa_cfg_clear();
}

static void test_reprobes_after_config_change(void)
{
	int left = -1;
	int right = -1;

	fake_reset();
	alsa_cfg_reset(0);

	g_assert_cmpint(alsa_setup_mixer(), ==, -1);
	g_assert_cmpint(probe_count, ==, 1);
	g_assert_cmpint(message_count, ==, 1);

	alsa_cleanup_mixer();
	g_assert_cmpint(alsa_setup_mixer(), ==, -1);
	g_assert_cmpint(probe_count, ==, 1);
	g_assert_cmpint(message_count, ==, 1);

	alsa_cfg.mixer_card = 1;
	fake_add_element("PCM", 33, 44);

	alsa_set_volume(50, 60);
	g_assert_cmpint(probe_count, ==, 2);
	g_assert_cmpint(message_count, ==, 1);
	g_assert_false(alsa_cfg.soft_volume);
	g_assert_cmpint(fake_elems[0].left, ==, 50);
	g_assert_cmpint(fake_elems[0].right, ==, 60);

	alsa_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 50);
	g_assert_cmpint(right, ==, 60);
	g_assert_cmpint(message_count, ==, 1);

	alsa_cleanup_mixer();
	alsa_cfg_clear();
}

static void test_keeps_hardware_volume(void)
{
	int left = -1;
	int right = -1;

	fake_reset();
	fake_add_element("PCM", 33, 44);
	alsa_cfg_reset(0);

	g_assert_cmpint(alsa_setup_mixer(), ==, 0);
	alsa_set_volume(50, 60);
	g_assert_cmpint(fake_elems[0].left, ==, 50);
	g_assert_cmpint(fake_elems[0].right, ==, 60);
	alsa_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 50);
	g_assert_cmpint(right, ==, 60);
	g_assert_false(alsa_cfg.soft_volume);
	g_assert_cmpint(message_count, ==, 0);

	alsa_cleanup_mixer();
	alsa_cfg_clear();
}

static void test_falls_back_to_master(void)
{
	int left = -1;
	int right = -1;

	fake_reset();
	fake_add_element("Master", 70, 80);
	alsa_cfg_reset(0);

	g_assert_cmpint(alsa_setup_mixer(), ==, 0);
	alsa_set_volume(40, 70);
	g_assert_cmpint(fake_elems[0].left, ==, 40);
	g_assert_cmpint(fake_elems[0].right, ==, 70);
	alsa_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 40);
	g_assert_cmpint(right, ==, 70);
	g_assert_false(alsa_cfg.soft_volume);
	g_assert_cmpint(message_count, ==, 0);

	alsa_cleanup_mixer();
	alsa_cfg_clear();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_WARNING | G_LOG_LEVEL_CRITICAL);
	g_log_set_handler(NULL, G_LOG_LEVEL_MESSAGE, capture_message, NULL);

	g_test_add_func("/alsa-mixer-probe/missing-element",
			test_missing_element);
	g_test_add_func("/alsa-mixer-probe/reprobes-after-config-change",
			test_reprobes_after_config_change);
	g_test_add_func("/alsa-mixer-probe/keeps-hardware-volume",
			test_keeps_hardware_volume);
	g_test_add_func("/alsa-mixer-probe/falls-back-to-master",
			test_falls_back_to_master);

	return g_test_run();
}
