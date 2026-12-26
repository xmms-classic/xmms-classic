#include "frame_poll.h"

#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "libxmms/xmmsctrl.h"
#include "libxmms/trace.h"

#define FRAME_POLL_TIMEOUT_MS 1000

gboolean vis_frame_poll(gint session, guint16 wants, guint16 pcm_channels,
			guint16 freq_channels, XmmsCtrlVisFrame *frame)
{
	XmmsCtrlVisRequest request = { wants, pcm_channels, freq_channels, 0 };

	return vis_frame_poll_title(session, &request, frame, NULL);
}

gboolean vis_frame_poll_title(gint session, XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame, gchar **changed)
{
	ServerPktHeader header;
	struct timeval timeout = {
		FRAME_POLL_TIMEOUT_MS / 1000,
		(FRAME_POLL_TIMEOUT_MS % 1000) * 1000
	};
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;
	gpointer reply = NULL;
	gint fd;
	gboolean ok = FALSE;

	if (changed)
		*changed = NULL;
	if (!frame || !request)
		return FALSE;
	fd = xmms_connect_to_session_timeout(session, FRAME_POLL_TIMEOUT_MS);
	if (fd == -1)
		return FALSE;
	if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
		       sizeof (timeout)) < 0 ||
	    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout,
		       sizeof (timeout)) < 0)
	{
		close(fd);
		return FALSE;
	}
	if (xmms_ctrl_send_request(fd, CMD_VIS_FRAME, request,
				   sizeof (*request)) &&
	    xmms_ctrl_recv_reply(fd, &header, &reply) &&
	    (header.data_length == sizeof (*frame) ||
	     (request->title_revision && changed &&
	      header.data_length == sizeof (XmmsCtrlVisTitleFrame))))
	{
		if (header.data_length == sizeof (XmmsCtrlVisTitleFrame))
		{
			XmmsCtrlVisTitleFrame *update = reply;

			update->title[sizeof (update->title) - 1] = '\0';
			*changed = g_utf8_make_valid(update->title, -1);
			request->title_revision = update->title_revision;
		}
		memcpy(frame, reply, sizeof (*frame));
		ok = TRUE;
	}
	g_free(reply);
	close(fd);
	/* One stage per successful poll round trip: connect, request and
	 * reply are the client-side socket wait. */
	if (ok)
		xmms_trace_stage_waited("vis.client.socket-wait", started);
	return ok;
}
