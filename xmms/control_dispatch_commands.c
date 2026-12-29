#include "control_dispatch.h"
#include "control_dispatch_commands.h"

gboolean ctrl_dispatch_playlist_command(guint16 command)
{
	switch (command)
	{
		case CMD_PLAYLIST_ADD:
		case CMD_PLAYLIST_ADD_URL_STRING:
		case CMD_PLAYLIST_INS_URL_STRING:
		case CMD_PLAYLIST_DELETE:
		case CMD_PLAYLIST_CLEAR:
			return TRUE;
		default:
			return FALSE;
	}
}
