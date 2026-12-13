#include "frame_poll.h"

#include <string.h>
#include <unistd.h>

#include "libxmms/xmmsctrl.h"

gboolean vis_frame_poll(gint session, guint16 wants, guint16 pcm_channels,
			guint16 freq_channels, XmmsCtrlVisFrame *frame)
{
	XmmsCtrlVisRequest request = { wants, pcm_channels, freq_channels, 0 };
	ServerPktHeader header;
	gpointer reply = NULL;
	gint fd;
	gboolean ok = FALSE;

	if (!frame)
		return FALSE;
	fd = xmms_connect_to_session(session);
	if (fd == -1)
		return FALSE;
	if (xmms_ctrl_send_request(fd, CMD_VIS_FRAME, &request,
				   sizeof (request)) &&
	    xmms_ctrl_recv_reply(fd, &header, &reply) &&
	    header.data_length == sizeof (*frame))
	{
		memcpy(frame, reply, sizeof (*frame));
		ok = TRUE;
	}
	g_free(reply);
	close(fd);
	return ok;
}
