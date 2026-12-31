#include <glib.h>
#include "test-ffaudio-fixture.h"

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	ffaudio_register_policy_tests();
	ffaudio_register_format_tests();
	return g_test_run();
}
