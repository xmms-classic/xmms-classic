#ifndef TEST_VIS_SERVER_H
#define TEST_VIS_SERVER_H

#include <glib.h>
#include <pthread.h>

#include "libxmms/ctrlproto.h"

typedef enum
{
	TEST_VIS_SERVER_LEGACY = 0,
	TEST_VIS_SERVER_V2 = 1,
	TEST_VIS_SERVER_STREAM = 2
}
TestVisServerMode;

typedef struct
{
	gint listen_fd;
	gchar *path;
	gint stop;
	gint valid;
	gint requests;
	gboolean hold;
	gboolean holding;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	gint16 freq[2][XMMS_CTRL_VIS_FREQ_BINS];
	GMutex lock;
	pthread_t thread;
	gint mode;
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
	guint64 stream_serial;
	guint32 stream_time_ms;
	guint16 title_revision;
	gchar stream_title[256];
	gboolean manual_clock;
	gboolean drop_stream;
}
TestVisServer;

void test_vis_server_start(TestVisServer *server, gint session);
void test_vis_server_stop(TestVisServer *server);
void test_vis_server_set_valid(TestVisServer *server, gboolean valid);
void test_vis_server_set_frequency(TestVisServer *server, const gint16 *mono,
				   guint bins);
void test_vis_server_set_hold(TestVisServer *server, gboolean hold);
gboolean test_vis_server_is_holding(TestVisServer *server);
guint test_vis_server_request_count(TestVisServer *server);
gboolean test_vis_server_wait_quiescent(TestVisServer *server,
					guint quiet_ms, guint *count);
void test_vis_server_last_request(TestVisServer *server, guint16 *wants,
				  guint16 *pcm_channels,
				  guint16 *freq_channels);
void test_vis_server_set_mode(TestVisServer *server, TestVisServerMode mode);
void test_vis_server_set_stream_clock(TestVisServer *server, gboolean manual,
				      guint64 serial, guint32 time_ms);
void test_vis_server_set_stream_title(TestVisServer *server,
				      guint16 revision, const gchar *title);
void test_vis_server_drop_stream(TestVisServer *server);

#endif
