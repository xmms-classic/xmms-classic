#include "test-vis-server.h"

#include <pthread.h>
#include <string.h>
#include <errno.h>
#include <glib/gstdio.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "libxmms/ctrlproto.h"

static gint wait_for_fd_timeout(gint fd, gint timeout_ms)
{
	fd_set set;
	struct timeval timeout = {
		timeout_ms / 1000,
		(timeout_ms % 1000) * 1000
	};
	gint result;

	FD_ZERO(&set);
	FD_SET(fd, &set);
	do
	{
		result = select(fd + 1, &set, NULL, NULL, &timeout);
	}
	while (result < 0 && errno == EINTR);
	return result;
}

static gint wait_for_fd(gint fd)
{
	return wait_for_fd_timeout(fd, 100);
}

static void fill_frame(TestVisServer *server, XmmsCtrlVisFrame *frame,
		       const XmmsCtrlVisRequest *request)
{
	gint i;

	memset(frame, 0, sizeof (*frame));
	frame->wants = request->wants;
	frame->pcm_channels = request->pcm_channels;
	frame->freq_channels = request->freq_channels;
	g_mutex_lock(&server->lock);
	if (!server->valid)
	{
		g_mutex_unlock(&server->lock);
		return;
	}
	memcpy(frame->freq, server->freq, sizeof (server->freq));
	g_mutex_unlock(&server->lock);
	frame->flags = XMMS_CTRL_VIS_FRAME_VALID;
	for (i = 0; i < XMMS_CTRL_VIS_PCM_SAMPLES; i++)
	{
		frame->pcm[0][i] = (gint16) i;
		frame->pcm[1][i] = (gint16) -i;
	}
}

#include "test-vis-server-v2.h"

static void handle_request(TestVisServer *server, gint fd)
{
	ClientPktHeader header;
	XmmsCtrlVisRequest request;
	XmmsCtrlVisFrame frame;
	gpointer data = NULL;

	if (!xmms_ctrl_recv_request(fd, &header, &data))
	{
		close(fd);
		return;
	}
	if (header.command == CMD_PING &&
	    xmms_ctrl_v2_probe_is_hello(data, header.data_length))
	{
		XmmsCtrlV2HelloRequest probe;
		XmmsCtrlV2HelloReply hello = { 0 };
		guint8 instance[XMMS_CTRL_INSTANCE_ID_SIZE];
		guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];
		guint32 caps;
		gint mode;

		g_mutex_lock(&server->lock);
		mode = server->mode;
		memcpy(instance, server->instance_id, sizeof (instance));
		g_mutex_unlock(&server->lock);
		if (mode != TEST_VIS_SERVER_LEGACY &&
		    xmms_ctrl_v2_probe_decode(data, header.data_length, &probe))
		{
			g_free(data);
			caps = XMMS_CTRL_V2_CAP_PING |
			       (mode == TEST_VIS_SERVER_STREAM ?
				XMMS_CTRL_V2_CAP_VIS_STREAM : 0);
			xmms_ctrl_v2_negotiate(&probe, caps, instance, &hello);
			xmms_ctrl_v2_hello_reply_encode(&hello, payload);
			if (send_v2(fd, XMMS_CTRL_V2_FRAME_REPLY, 0,
				    CMD_V2_HELLO, payload, sizeof (payload)) &&
			    hello.status == XMMS_CTRL_V2_HELLO_OK &&
			    mode == TEST_VIS_SERVER_STREAM)
				handle_v2_stream(server, fd);
			else
				close(fd);
			return;
		}
		if (mode != TEST_VIS_SERVER_LEGACY)
		{
			g_free(data);
			close(fd);
			return;
		}
	}
	if (header.command == CMD_PING)
	{
		g_free(data);
		xmms_ctrl_send_ack(fd);
		close(fd);
		return;
	}
	if (header.command == CMD_VIS_FRAME &&
	    header.data_length >= sizeof (request))
	{
		memcpy(&request, data, sizeof (request));
		g_mutex_lock(&server->lock);
		server->requests++;
		server->wants = request.wants;
		server->pcm_channels = request.pcm_channels;
		server->freq_channels = request.freq_channels;
		server->holding = server->hold;
		g_mutex_unlock(&server->lock);
		for (;;)
		{
			gboolean hold;

			g_mutex_lock(&server->lock);
			hold = server->hold;
			if (!hold)
				server->holding = FALSE;
			g_mutex_unlock(&server->lock);
			if (!hold || g_atomic_int_get(&server->stop))
				break;
			g_usleep(2000);
		}
		fill_frame(server, &frame, &request);
		guint16 revision = frame.flags ? 2 : 3;
		if (request.title_revision && request.title_revision != revision)
		{
			XmmsCtrlVisTitleFrame update = { frame, revision, "" };

			if (frame.flags)
				g_strlcpy(update.title, "Northern Lights",
					  sizeof (update.title));
			xmms_ctrl_send_reply(fd, &update, sizeof (update));
		}
		else
			xmms_ctrl_send_reply(fd, &frame, sizeof (frame));
	}
	g_free(data);
	close(fd);
}

static gpointer server_thread(gpointer data)
{
	TestVisServer *server = data;

	while (!g_atomic_int_get(&server->stop))
	{
		gint fd;
		gint ready = wait_for_fd(server->listen_fd);

		if (ready < 0)
			break;
		if (ready == 0)
			continue;
		fd = accept(server->listen_fd, NULL, NULL);
		if (fd == -1)
			continue;
		handle_request(server, fd);
	}
	return NULL;
}

void test_vis_server_start(TestVisServer *server, gint session)
{
	struct sockaddr_un address;
	guint i;

	/* Binds the filesystem path; spawned xmms-vis binaries inherit
	 * this environment, keeping both endpoints in the same mode. */
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	memset(server, 0, sizeof (*server));
	server->listen_fd = -1;
	g_mutex_init(&server->lock);
	server->mode = TEST_VIS_SERVER_LEGACY;
	server->title_revision = 2;
	g_strlcpy(server->stream_title, "Northern Lights",
		  sizeof (server->stream_title));
	server->stream_serial = 1;
	server->stream_time_ms = 100;
	xmms_ctrl_v2_generate_instance_id(server->instance_id);
	server->path = g_strdup_printf("%s/xmms_%s.%d", g_get_tmp_dir(),
				       g_get_user_name(), session);
	g_unlink(server->path);
	server->listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(server->listen_fd, >=, 0);
	memset(&address, 0, sizeof (address));
	address.sun_family = AF_UNIX;
	g_strlcpy(address.sun_path, server->path, sizeof (address.sun_path));
	{
		gint bound = bind(server->listen_fd,
				  (struct sockaddr *) &address,
				  sizeof (address));
		gint listening;

		g_assert_cmpint(bound, ==, 0);
		listening = listen(server->listen_fd, 8);
		g_assert_cmpint(listening, ==, 0);
	}
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
	{
		server->freq[0][i] = (gint16) (i * 3);
		server->freq[1][i] = (gint16) (i * 3);
	}
	pthread_create(&server->thread, NULL, server_thread, server);
}

void test_vis_server_stop(TestVisServer *server)
{
	g_atomic_int_set(&server->stop, TRUE);
	g_mutex_lock(&server->lock);
	server->hold = FALSE;
	server->drop_stream = FALSE;
	g_mutex_unlock(&server->lock);
	pthread_join(server->thread, NULL);
	close(server->listen_fd);
	g_unlink(server->path);
	g_free(server->path);
	g_mutex_clear(&server->lock);
}

void test_vis_server_set_valid(TestVisServer *server, gboolean valid)
{
	g_mutex_lock(&server->lock);
	server->valid = valid;
	g_mutex_unlock(&server->lock);
}

void test_vis_server_set_frequency(TestVisServer *server, const gint16 *mono,
				   guint bins)
{
	guint i;

	g_mutex_lock(&server->lock);
	memset(server->freq, 0, sizeof (server->freq));
	for (i = 0; i < MIN(bins, XMMS_CTRL_VIS_FREQ_BINS); i++)
	{
		server->freq[0][i] = mono[i];
		server->freq[1][i] = mono[i];
	}
	g_mutex_unlock(&server->lock);
}

void test_vis_server_set_hold(TestVisServer *server, gboolean hold)
{
	g_mutex_lock(&server->lock);
	server->hold = hold;
	g_mutex_unlock(&server->lock);
}

gboolean test_vis_server_is_holding(TestVisServer *server)
{
	gboolean holding;

	g_mutex_lock(&server->lock);
	holding = server->holding;
	g_mutex_unlock(&server->lock);
	return holding;
}

guint test_vis_server_request_count(TestVisServer *server)
{
	guint requests;

	g_mutex_lock(&server->lock);
	requests = (guint) server->requests;
	g_mutex_unlock(&server->lock);
	return requests;
}

gboolean test_vis_server_wait_quiescent(TestVisServer *server,
					guint quiet_ms, guint *count)
{
	gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;
	gint64 stable_since = g_get_monotonic_time();
	guint last = test_vis_server_request_count(server);

	while (g_get_monotonic_time() < deadline)
	{
		guint current;

		g_usleep(10000);
		current = test_vis_server_request_count(server);
		if (current != last)
		{
			last = current;
			stable_since = g_get_monotonic_time();
		}
		else if (g_get_monotonic_time() - stable_since >=
			 (gint64) quiet_ms * 1000)
		{
			if (count)
				*count = last;
			return TRUE;
		}
	}
	if (count)
		*count = last;
	return FALSE;
}

void test_vis_server_last_request(TestVisServer *server, guint16 *wants,
				  guint16 *pcm_channels,
				  guint16 *freq_channels)
{
	g_mutex_lock(&server->lock);
	*wants = server->wants;
	*pcm_channels = server->pcm_channels;
	*freq_channels = server->freq_channels;
	g_mutex_unlock(&server->lock);
}

void test_vis_server_set_mode(TestVisServer *server, TestVisServerMode mode)
{
	g_mutex_lock(&server->lock);
	server->mode = mode;
	g_mutex_unlock(&server->lock);
}

void test_vis_server_set_stream_clock(TestVisServer *server, gboolean manual,
				      guint64 serial, guint32 time_ms)
{
	g_mutex_lock(&server->lock);
	server->manual_clock = manual;
	server->stream_serial = serial;
	server->stream_time_ms = time_ms;
	g_mutex_unlock(&server->lock);
}

void test_vis_server_set_stream_title(TestVisServer *server,
				      guint16 revision, const gchar *title)
{
	g_mutex_lock(&server->lock);
	server->title_revision = revision;
	g_strlcpy(server->stream_title, title ? title : "",
		  sizeof (server->stream_title));
	g_mutex_unlock(&server->lock);
}

void test_vis_server_drop_stream(TestVisServer *server)
{
	g_mutex_lock(&server->lock);
	server->drop_stream = TRUE;
	g_mutex_unlock(&server->lock);
}
