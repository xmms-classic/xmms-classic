#include "Input/aac/policy.h"

static void test_policy(void)
{
	const AVInputFormat *mov = av_find_input_format("mov");
	const AVInputFormat *adts = av_find_input_format("aac");

	g_assert_true(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_ALAC));
	g_assert_true(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_AAC));
	g_assert_true(ff_policy_accepts(&aac_policy, adts, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(&aac_policy, adts, AV_CODEC_ID_ALAC));
	g_assert_false(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(&aac_policy, av_find_input_format("wav"),
					 AV_CODEC_ID_AAC));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/probe/policy", test_policy);
	return g_test_run();
}
