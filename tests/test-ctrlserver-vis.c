#include <string.h>
#include "test-ctrlserver-support.h"

static void test_vis_frame_mirrors_wants(void)
{
	XmmsCtrlVisRequest request = {
		XMMS_CTRL_VIS_WANT_PCM | XMMS_CTRL_VIS_WANT_FREQ, 2, 1, 0
	};
	XmmsCtrlVisFrame frame;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint i;
	int sv[2];

	fake.vis_valid = TRUE;
	fake.vis_frame.wants = request.wants;
	fake.vis_frame.pcm_channels = 2;
	fake.vis_frame.freq_channels = 1;
	fake.vis_frame.flags = XMMS_CTRL_VIS_FRAME_VALID;
	for (i = 0; i < XMMS_CTRL_VIS_PCM_SAMPLES; i++)
	{
		fake.vis_frame.pcm[0][i] = (gint16) i;
		fake.vis_frame.pcm[1][i] = (gint16) -i;
	}
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
		fake.vis_frame.freq[0][i] = (gint16) (i * 3);

	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(fake.vis_request.wants, ==, request.wants);
	g_assert_cmpuint(fake.vis_request.pcm_channels, ==, 2);
	g_assert_cmpuint(fake.vis_request.freq_channels, ==, 1);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (frame));
	memcpy(&frame, reply, sizeof (frame));
	g_assert_cmpuint(frame.flags, ==, XMMS_CTRL_VIS_FRAME_VALID);
	g_assert_cmpuint(frame.wants, ==, request.wants);
	g_assert_cmpuint(frame.pcm_channels, ==, 2);
	g_assert_cmpuint(frame.freq_channels, ==, 1);
	g_assert_cmpmem(frame.pcm, sizeof (fake.vis_frame.pcm),
			fake.vis_frame.pcm, sizeof (fake.vis_frame.pcm));
	g_assert_cmpmem(frame.freq, sizeof (fake.vis_frame.freq),
			fake.vis_frame.freq, sizeof (fake.vis_frame.freq));

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static void test_vis_empty_frame_is_defined(void)
{
	XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_PCM, 1, 0, 0 };
	XmmsCtrlVisFrame frame;
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend;
	XmmsCtrlRegistry *registry;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	int sv[2];

	fake.vis_valid = FALSE;
	backend = fake_backend(&fake);
	registry = xmms_ctrl_registry_new();

	open_pair(sv);
	send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, sv[1]), ==,
			XMMS_CTRL_SERVE_CLOSE);
	recv_reply(sv[0], &hdr, &reply);

	g_assert_cmpuint(hdr.data_length, ==, sizeof (frame));
	memcpy(&frame, reply, sizeof (frame));
	g_assert_cmpuint(frame.flags, ==, 0);
	g_assert_cmpuint(frame.wants, ==, request.wants);
	g_assert_cmpuint(frame.pcm_channels, ==, 1);

	g_free(reply);
	close_pair(sv);
	xmms_ctrl_registry_free(registry);
}

static guint16 read_title(guint16 revision, gchar *dest, gsize size)
{
	if (revision != 7)
		g_strlcpy(dest, "Deck the Halls", size);
	return 7;
}

static void test_title_only_on_change(void)
{
	FakeBackend fake = { 0 };
	XmmsCtrlBackend backend = fake_backend(&fake);
	const guint16 revisions[] = { 0, 1, 7 };

	backend.vis_title = read_title;
	for (guint i = 0; i < G_N_ELEMENTS(revisions); i++)
	{
		XmmsCtrlVisRequest request = { XMMS_CTRL_VIS_WANT_FREQ, 1, 1, revisions[i] };
		ServerPktHeader hdr;
		gpointer reply = NULL;
		int sv[2];

		open_pair(sv);
		send_request(sv[0], CMD_VIS_FRAME, &request, sizeof (request));
		g_assert_cmpint(xmms_ctrl_serve_one(&backend, NULL, sv[1]), ==,
				XMMS_CTRL_SERVE_CLOSE);
		recv_reply(sv[0], &hdr, &reply);
		if (request.title_revision == 1)
		{
			XmmsCtrlVisTitleFrame *update = reply;

			g_assert_cmpuint(hdr.data_length, ==, sizeof (*update));
			g_assert_cmpuint(update->title_revision, ==, 7);
			g_assert_cmpstr(update->title, ==, "Deck the Halls");
		}
		else
			g_assert_cmpuint(hdr.data_length, ==, sizeof (XmmsCtrlVisFrame));
		g_free(reply);
		close_pair(sv);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ctrlserver/vis-title", test_title_only_on_change);
	g_test_add_func("/ctrlserver/vis-frame",
			test_vis_frame_mirrors_wants);
	g_test_add_func("/ctrlserver/vis-empty-frame",
			test_vis_empty_frame_is_defined);
	return g_test_run();
}
