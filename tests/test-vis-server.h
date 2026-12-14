#ifndef TEST_VIS_SERVER_H
#define TEST_VIS_SERVER_H

#include <glib.h>
#include <pthread.h>

typedef struct
{
	gint listen_fd;
	gchar *path;
	gint stop;
	gint valid;
	gint requests;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	GMutex lock;
	pthread_t thread;
}
TestVisServer;

void test_vis_server_start(TestVisServer *server, gint session);
void test_vis_server_stop(TestVisServer *server);
void test_vis_server_set_valid(TestVisServer *server, gboolean valid);
void test_vis_server_last_request(TestVisServer *server, guint16 *wants,
				  guint16 *pcm_channels,
				  guint16 *freq_channels);

#endif
