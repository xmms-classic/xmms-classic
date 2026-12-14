#include <glib.h>

#include "test-alsa-fixture.h"

static void test_falls_back_to_software_volume_without_a_mixer(void)
{
	alsa_cfg_reset(G_MAXINT);

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Attaching to mixer*failed*");
	assert_software_volume_roundtrip();
	g_test_assert_expected_messages();

	alsa_cfg_clear();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/alsa-volume/falls-back-without-mixer",
			test_falls_back_to_software_volume_without_a_mixer);

	return g_test_run();
}
