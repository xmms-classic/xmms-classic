#ifndef XMMS_FFAUDIO_NETWORK_INTERNAL_H
#define XMMS_FFAUDIO_NETWORK_INTERNAL_H

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <libavutil/error.h>

#include "ffaudio-dns-fixture.h"
#include "ffaudio-http-fixture.h"
#include "ffaudio-network-common.h"
#include "Input/ffmpeg/decoder.h"
#include "Input/ffmpeg/stream.h"
#include "Input/ffaudio/policy.h"

#define FFAUDIO_MAX_CANCEL_MS 1000

typedef struct
{
	const char *url;
	FfHttpOptions options;
	FfCancel cancel;
	FfInput *input;
	int ret;
	gint done;
	gint64 elapsed_ms;
	GThread *thread;
} OpenJob;

FfHttpOptions default_options(void);
void open_job_start(OpenJob *job, const char *url,
		    const FfHttpOptions *options);
void open_job_wait(OpenJob *job, guint timeout_ms);
FfHttpServer *server_start(const FfHttpServerOptions *options);
void check_result_success(int ret);
void ffaudio_register_network_tls_tests(void);
void ffaudio_register_network_stall_tests(void);
void ffaudio_register_network_radio_tests(void);
void ffaudio_register_network_metadata_tests(void);
void ffaudio_register_network_radio_plugin_tests(void);
void ffaudio_register_network_format_transition_tests(void);
void ffaudio_register_network_reconnect_tests(void);
void ffaudio_register_network_save_tests(void);
void ffaudio_register_network_save_plugin_test(void);

#endif
