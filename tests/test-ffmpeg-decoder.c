#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include "Input/ffmpeg/decoder.h"

static void test_pcm(void)
{
	FfPcm pcm = { .frames = 1023, .channels = 2 };

	g_assert_cmpuint(avcodec_version(), >=, AV_VERSION_INT(60, 0, 0));
	g_assert_cmpuint(swresample_version(), >=, AV_VERSION_INT(4, 10, 0));
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 4092);
	pcm.channels = 1;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 2046);
	pcm.channels = 3;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, AVERROR(EINVAL));
}

static void test_cancel(void)
{
	FfCancel cancel = { 0 };
	AVIOInterruptCB callback = { ff_interrupted, &cancel };

	g_assert_false(callback.callback(callback.opaque));
	ff_cancel_request(&cancel);
	g_assert_true(callback.callback(callback.opaque));
	g_assert_false(ff_interrupted(NULL));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/decoder/pcm", test_pcm);
	g_test_add_func("/ffmpeg/decoder/cancel", test_cancel);
	return g_test_run();
}
