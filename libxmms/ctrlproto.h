/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#ifndef XMMS_CTRLPROTO_H
#define XMMS_CTRLPROTO_H

#include <glib.h>
#include <stddef.h>

#define XMMS_PROTOCOL_VERSION		1
#define XMMS_CTRL_PROTOCOL_VERSION_V2	2
#define XMMS_CTRL_MAX_PAYLOAD		(1024u * 1024u)
#define XMMS_CTRL_REQUEST_TIMEOUT_MS	2000
#define XMMS_CTRL_V2_HEADER_SIZE	20
#define XMMS_CTRL_V2_HELLO_REQUEST_SIZE	12
#define XMMS_CTRL_V2_HELLO_REPLY_SIZE	32
#define XMMS_CTRL_V2_PROBE_SIZE		16
#define XMMS_CTRL_INSTANCE_ID_SIZE	16
#define XMMS_CTRL_V2_MAX_PAYLOAD	XMMS_CTRL_MAX_PAYLOAD
#define XMMS_CTRL_V2_PROTOCOL_MIN	2
#define XMMS_CTRL_V2_PROTOCOL_MAX	2
#define XMMS_CTRL_V2_CAP_PING		(1u << 0)
#define XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES	(1u << 1)
#define XMMS_CTRL_V2_CAP_SUBSCRIPTIONS	(1u << 2)
#define XMMS_CTRL_V2_FLAG_REJECTED	(1u << 0)
#define XMMS_CTRL_PLUGIN_IDENTITIES_MAGIC	0x584d5049u
#define XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC	0x584d4353u
#define XMMS_CTRL_CONFIG_APPLY_MAGIC	0x584d4341u
#define XMMS_CTRL_CLIENT_CAP_INBAND	(1u << 0)
#define XMMS_CTRL_CLIENT_CAP_INBAND_TOKEN "inband"
#define XMMS_CTRL_PLUGIN_BATCH_MAX	64u
#define XMMS_CTRL_CONFIG_APPLY_MAX	64u
#define XMMS_CTRL_CONFIG_APPLY_MAX	64u
#define XMMS_CTRL_V2_MAX_STASHED_EVENTS	64u

typedef struct
{
	guint16 version;
	guint16 command;
	guint32 data_length;
}
ClientPktHeader;

typedef struct
{
	guint16 version;
	guint32 data_length;
}
ServerPktHeader;

enum
{
	CMD_GET_VERSION, CMD_PLAYLIST_ADD, CMD_PLAY, CMD_PAUSE, CMD_STOP,
	CMD_IS_PLAYING, CMD_IS_PAUSED, CMD_GET_PLAYLIST_POS,
	CMD_SET_PLAYLIST_POS, CMD_GET_PLAYLIST_LENGTH, CMD_PLAYLIST_CLEAR,
	CMD_GET_OUTPUT_TIME, CMD_JUMP_TO_TIME, CMD_GET_VOLUME,
	CMD_SET_VOLUME, CMD_GET_SKIN, CMD_SET_SKIN, CMD_GET_PLAYLIST_FILE,
	CMD_GET_PLAYLIST_TITLE, CMD_GET_PLAYLIST_TIME, CMD_GET_INFO,
	CMD_GET_EQ_DATA, CMD_SET_EQ_DATA, CMD_PL_WIN_TOGGLE,
	CMD_EQ_WIN_TOGGLE, CMD_SHOW_PREFS_BOX, CMD_TOGGLE_AOT,
	CMD_SHOW_ABOUT_BOX, CMD_EJECT, CMD_PLAYLIST_PREV, CMD_PLAYLIST_NEXT,
	CMD_PING, CMD_GET_BALANCE, CMD_TOGGLE_REPEAT, CMD_TOGGLE_SHUFFLE,
	CMD_MAIN_WIN_TOGGLE, CMD_PLAYLIST_ADD_URL_STRING,
	CMD_IS_EQ_WIN, CMD_IS_PL_WIN, CMD_IS_MAIN_WIN, CMD_PLAYLIST_DELETE,
	CMD_IS_REPEAT, CMD_IS_SHUFFLE,
	CMD_GET_EQ, CMD_GET_EQ_PREAMP, CMD_GET_EQ_BAND,
	CMD_SET_EQ, CMD_SET_EQ_PREAMP, CMD_SET_EQ_BAND,
	CMD_QUIT, CMD_PLAYLIST_INS_URL_STRING, CMD_PLAYLIST_INS, CMD_PLAY_PAUSE,
	CMD_PLAYQUEUE_ADD, CMD_GET_PLAYQUEUE_LENGTH, CMD_PLAYQUEUE_REMOVE,
	CMD_TOGGLE_ADVANCE, CMD_IS_ADVANCE,
	CMD_PLAYQUEUE_CLEAR, CMD_GET_PLAYQUEUE_POS_FROM_PLAYLIST_POS,
	CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS,
	CMD_PLUGIN_LIST, CMD_PLUGIN_SET_ENABLED, CMD_PLUGIN_CONFIGURE,
	CMD_PLUGIN_ABOUT, CMD_OUTPUT_SELECT, CMD_CONFIG_GET, CMD_CONFIG_SET,
	CMD_VIS_FRAME, CMD_CLIENT_REGISTER, CMD_CLIENT_UNREGISTER,
	CMD_SHOW_ALL_WINDOWS, CMD_SHOW_SKINNED_WINDOWS,
	CMD_V2_HELLO,
	CMD_PLUGIN_LIST_IDENTITIES,
	CMD_PLUGIN_SET_ENABLED_IDENTITY,
	CMD_PLUGIN_CONFIGURE_IDENTITY,
	CMD_PLUGIN_ABOUT_IDENTITY,
	CMD_OUTPUT_SELECT_IDENTITY,
	CMD_SYNC,
	CMD_SUBSCRIBE,
	CMD_UNSUBSCRIBE,
	CMD_PLAYBACK_SNAPSHOT,
	CMD_PLAYBACK_STATE,
	CMD_PLAYBACK_POSITION,
	CMD_SHUTDOWN_EVENT,
	CMD_CONFIG_SNAPSHOT,
	CMD_PLUGIN_LIST_BATCH_IDENTITIES,
	CMD_CONFIG_APPLY, CMD_CLIENT_PRESENT, CMD_CLIENT_SHOW
};

static inline gboolean xmms_ctrl_plugin_identity_command(guint32 command)
{
	return (command >= CMD_PLUGIN_LIST_IDENTITIES &&
		command <= CMD_OUTPUT_SELECT_IDENTITY) ||
	       command == CMD_PLUGIN_LIST_BATCH_IDENTITIES;
}

static inline gboolean xmms_ctrl_batch_command(guint32 command)
{
	return command == CMD_CONFIG_SNAPSHOT ||
	       command == CMD_PLUGIN_LIST_BATCH_IDENTITIES ||
	       command == CMD_CONFIG_APPLY;
}

static inline gboolean xmms_ctrl_subscription_command(guint32 command)
{
	return command >= CMD_SUBSCRIBE &&
	       command <= CMD_PLAYBACK_SNAPSHOT;
}

static inline gboolean xmms_ctrl_event_command(guint32 command)
{
	return command >= CMD_PLAYBACK_STATE &&
	       command <= CMD_SHUTDOWN_EVENT;
}

static inline gboolean xmms_ctrl_v1_request_command(guint32 command)
{
	if (xmms_ctrl_event_command(command))
		return FALSE;
	if (command < CMD_V2_HELLO)
		return TRUE;
	return (command >= CMD_PLUGIN_LIST_IDENTITIES &&
		command <= CMD_OUTPUT_SELECT_IDENTITY) ||
	       xmms_ctrl_batch_command(command) || command == CMD_CLIENT_SHOW;
}

static inline gboolean xmms_ctrl_v2_request_command(guint32 command)
{
	if (xmms_ctrl_event_command(command))
		return FALSE;
	if (command < CMD_V2_HELLO)
		return TRUE;
	return (command >= CMD_PLUGIN_LIST_IDENTITIES &&
		command <= CMD_PLAYBACK_SNAPSHOT) ||
	       xmms_ctrl_batch_command(command) || command == CMD_CLIENT_SHOW;
}

/* Plugin categories mirror the preference pages. New values are
 * appended only: the wire protocol is additive (ADR 0006). */
enum
{
	XMMS_CTRL_PLUGIN_INPUT, XMMS_CTRL_PLUGIN_OUTPUT,
	XMMS_CTRL_PLUGIN_GENERAL, XMMS_CTRL_PLUGIN_VIS,
	XMMS_CTRL_PLUGIN_EFFECT, XMMS_CTRL_PLUGIN_VIS_CLIENT
};

#define XMMS_CTRL_PLUGIN_ENABLED	(1 << 0)
#define XMMS_CTRL_PLUGIN_SELECTED	(1 << 1)
#define XMMS_CTRL_PLUGIN_CONFIGURABLE	(1 << 2)
#define XMMS_CTRL_PLUGIN_ABOUTABLE	(1 << 3)

/* Visualization frames use the in-process VisPlugin data model. */
#define XMMS_CTRL_VIS_PCM_SAMPLES	512
#define XMMS_CTRL_VIS_FREQ_BINS		256
#define XMMS_CTRL_VIS_WANT_PCM		(1 << 0)
#define XMMS_CTRL_VIS_WANT_FREQ		(1 << 1)
#define XMMS_CTRL_VIS_FRAME_VALID	(1 << 0)

typedef struct
{
	guint16 index;
	guint16 category;
	guint16 flags;
	guint16 description_length;
}
XmmsCtrlPluginEntry;

typedef struct
{
	guint16 index;
	guint16 category;
	guint16 flags;
	guint16 identity_length;
	guint16 description_length;
	guint16 reserved;
}
XmmsCtrlPluginIdentityEntry;

typedef struct
{
	guint16 category;
	guint16 enabled;
}
XmmsCtrlPluginIdentityState;

typedef struct
{
	guint16 category;
	guint16 reserved;
}
XmmsCtrlPluginIdentityRef;

typedef struct
{
	guint16 category;
	guint16 reserved;
}
XmmsCtrlCategoryRequest;

typedef struct
{
	guint16 category;
	guint16 index;
	guint16 enabled;
	guint16 reserved;
}
XmmsCtrlPluginState;

typedef struct
{
	guint16 category;
	guint16 index;
}
XmmsCtrlPluginRef;

typedef struct
{
	guint16 index;
	guint16 reserved;
}
XmmsCtrlOutputSelect;

typedef struct
{
	guint16 ok;
	guint16 reserved;
}
XmmsCtrlStatus;

typedef struct
{
	guint16 found;
	guint16 reserved;
}
XmmsCtrlConfigReply;

typedef struct
{
	guint32 key_length;
	guint32 value_length;
	guint32 found;
	guint32 reserved;
}
XmmsCtrlConfigSnapshotEntry;

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	/* Zero keeps the audio-only reply. Start at one to receive changes. */
	guint16 title_revision;
}
XmmsCtrlVisRequest;

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	guint16 flags;
	gint16 pcm[2][XMMS_CTRL_VIS_PCM_SAMPLES];
	gint16 freq[2][XMMS_CTRL_VIS_FREQ_BINS];
}
XmmsCtrlVisFrame;

typedef struct
{
	XmmsCtrlVisFrame frame;
	guint16 title_revision;
	gchar title[1024];
}
XmmsCtrlVisTitleFrame;

typedef enum
{
	XMMS_CTRL_V2_FRAME_REQUEST = 1,
	XMMS_CTRL_V2_FRAME_REPLY = 2,
	XMMS_CTRL_V2_FRAME_EVENT = 3
}
XmmsCtrlV2FrameType;

typedef enum
{
	XMMS_CTRL_V2_HELLO_OK = 0,
	XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION = 1
}
XmmsCtrlV2HelloStatus;

typedef enum
{
	XMMS_CTRL_V2_HANDSHAKE_ERROR = 0,
	XMMS_CTRL_V2_HANDSHAKE_OK = 1,
	XMMS_CTRL_V2_HANDSHAKE_LEGACY = 2,
	XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED = 3
}
XmmsCtrlV2HandshakeResult;

typedef struct
{
	guint8 version;
	guint8 type;
	guint16 flags;
	guint32 request_id;
	guint32 command;
	guint32 length;
}
XmmsCtrlV2FrameHeader;

typedef struct
{
	guint16 min_version;
	guint16 max_version;
	guint32 capabilities;
	guint32 reserved;
}
XmmsCtrlV2HelloRequest;

typedef struct
{
	guint16 version;
	guint16 status;
	guint32 capabilities;
	guint32 max_payload;
	guint32 reserved;
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
}
XmmsCtrlV2HelloReply;

typedef enum
{
	XMMS_CTRL_READ_ERROR = -1,
	XMMS_CTRL_READ_INCOMPLETE = 0,
	XMMS_CTRL_READ_COMPLETE = 1
}
XmmsCtrlReadResult;

typedef struct
{
	guint8 header[sizeof (ClientPktHeader)];
	guint32 header_used;
	ClientPktHeader parsed;
	gpointer payload;
	guint32 payload_used;
	gboolean header_ready;
}
XmmsCtrlRequestReader;

typedef struct
{
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	guint32 header_used;
	XmmsCtrlV2FrameHeader parsed;
	gpointer payload;
	guint32 payload_used;
	gboolean header_ready;
}
XmmsCtrlV2Reader;

typedef enum
{
	XMMS_CTRL_V2_OUTCOME_OK = 0,
	XMMS_CTRL_V2_OUTCOME_REJECTED,
	XMMS_CTRL_V2_OUTCOME_DISCONNECTED,
	XMMS_CTRL_V2_OUTCOME_UNKNOWN
}
XmmsCtrlV2Outcome;

typedef struct
{
	XmmsCtrlV2FrameHeader header;
	gpointer data;
}
XmmsCtrlV2Reply;
typedef struct XmmsCtrlV2Client XmmsCtrlV2Client;
int xmms_ctrl_read_all(int fd, void *buf, size_t count);
int xmms_ctrl_write_all(int fd, const void *buf, size_t count);
gboolean xmms_ctrl_send_request(int fd, guint16 command, const void *data, guint32 length);
gboolean xmms_ctrl_send_reply(int fd, const void *data, guint32 length);
gboolean xmms_ctrl_send_ack(int fd);
void xmms_ctrl_append_reply(GByteArray *buffer, const void *data, guint32 length);
guint32 xmms_ctrl_client_capabilities_parse(const gchar *tokens);
gboolean xmms_ctrl_recv_request(int fd, ClientPktHeader *hdr, gpointer *data);
gboolean xmms_ctrl_recv_request_timeout(int fd, ClientPktHeader *hdr,
					gpointer *data, gint timeout_ms);
gboolean xmms_ctrl_recv_reply(int fd, ServerPktHeader *hdr, gpointer *data);
void xmms_ctrl_recv_ack(int fd);
void xmms_ctrl_request_reader_init(XmmsCtrlRequestReader *reader);
void xmms_ctrl_request_reader_clear(XmmsCtrlRequestReader *reader);
XmmsCtrlReadResult xmms_ctrl_request_reader_read(XmmsCtrlRequestReader *reader,
						 gint fd, ClientPktHeader *hdr,
						 gpointer *data);
void xmms_ctrl_v2_header_encode(const XmmsCtrlV2FrameHeader *header,
				guint8 out[XMMS_CTRL_V2_HEADER_SIZE]);
gboolean xmms_ctrl_v2_header_decode(const guint8 in[XMMS_CTRL_V2_HEADER_SIZE],
				    XmmsCtrlV2FrameHeader *header);
void xmms_ctrl_v2_hello_request_encode(const XmmsCtrlV2HelloRequest *request,
				       guint8 out[XMMS_CTRL_V2_HELLO_REQUEST_SIZE]);
gboolean xmms_ctrl_v2_hello_request_decode(const guint8 *in, gsize length,
					   XmmsCtrlV2HelloRequest *request);
void xmms_ctrl_v2_hello_reply_encode(const XmmsCtrlV2HelloReply *reply,
				     guint8 out[XMMS_CTRL_V2_HELLO_REPLY_SIZE]);
gboolean xmms_ctrl_v2_hello_reply_decode(const guint8 *in, gsize length,
					 XmmsCtrlV2HelloReply *reply);
void xmms_ctrl_v2_probe_encode(const XmmsCtrlV2HelloRequest *request,
			       guint8 out[XMMS_CTRL_V2_PROBE_SIZE]);
gboolean xmms_ctrl_v2_probe_is_hello(const void *data, guint32 length);
gboolean xmms_ctrl_v2_probe_decode(const void *data, guint32 length,
				   XmmsCtrlV2HelloRequest *request);
gboolean xmms_ctrl_v2_negotiate(const XmmsCtrlV2HelloRequest *request,
				guint32 server_capabilities,
				const guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE],
				XmmsCtrlV2HelloReply *reply);
void xmms_ctrl_v2_generate_instance_id(guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE]);
gboolean xmms_ctrl_v2_frame_encode(const XmmsCtrlV2FrameHeader *header,
				   const void *payload, guint32 length,
				   GByteArray **frame);
gboolean xmms_ctrl_v2_send_frame(gint fd, const XmmsCtrlV2FrameHeader *header,
				 const void *payload, guint32 length);
XmmsCtrlV2HandshakeResult xmms_ctrl_v2_handshake(gint fd, guint16 min_version,
						 guint16 max_version,
						 guint32 capabilities,
						 XmmsCtrlV2HelloReply *reply,
						 gint timeout_ms);
gboolean xmms_ctrl_v2_send_ping(gint fd, guint32 request_id);
gboolean xmms_ctrl_v2_recv_reply_timeout(gint fd, guint32 request_id,
					 guint32 command, gpointer *data,
					 guint32 *length, gint timeout_ms);
void xmms_ctrl_v2_reader_init(XmmsCtrlV2Reader *reader);
void xmms_ctrl_v2_reader_clear(XmmsCtrlV2Reader *reader);
XmmsCtrlReadResult xmms_ctrl_v2_reader_read(XmmsCtrlV2Reader *reader,
					    gint fd,
					    XmmsCtrlV2FrameHeader *hdr,
					    gpointer *data);
XmmsCtrlReadResult xmms_ctrl_v2_reader_read_type(XmmsCtrlV2Reader *reader,
						 gint fd,
						 guint8 expected_type,
						 XmmsCtrlV2FrameHeader *hdr,
						 gpointer *data);
XmmsCtrlReadResult xmms_ctrl_v2_reader_read_any(XmmsCtrlV2Reader *reader,
						gint fd,
						XmmsCtrlV2FrameHeader *hdr,
						gpointer *data);
gboolean xmms_ctrl_v2_reader_has_partial(const XmmsCtrlV2Reader *reader);

XmmsCtrlV2Client *xmms_ctrl_v2_client_new(gint fd);
void xmms_ctrl_v2_client_free(XmmsCtrlV2Client *client);
gboolean xmms_ctrl_v2_client_is_open(const XmmsCtrlV2Client *client);
gboolean xmms_ctrl_v2_client_send_request(XmmsCtrlV2Client *client,
					  guint32 command,
					  const void *payload,
					  guint32 length,
					  guint32 *request_id);
XmmsCtrlV2Outcome xmms_ctrl_v2_client_wait_reply(XmmsCtrlV2Client *client,
						 guint32 request_id,
						 guint32 command,
						 XmmsCtrlV2Reply *reply,
						 gint timeout_ms);
XmmsCtrlV2Outcome xmms_ctrl_v2_client_request(XmmsCtrlV2Client *client,
					      guint32 command,
					      const void *payload,
					      guint32 length,
					      XmmsCtrlV2Reply *reply,
					      gint timeout_ms);
XmmsCtrlV2Outcome xmms_ctrl_v2_client_next(XmmsCtrlV2Client *client,
					   gboolean *applied,
					   gboolean *reconciled,
					   gint timeout_ms);
XmmsCtrlV2Outcome xmms_ctrl_v2_client_add(XmmsCtrlV2Client *client,
					  const gchar *url,
					  gboolean *applied,
					  gboolean *reconciled,
					  gint timeout_ms);
XmmsCtrlV2Outcome xmms_ctrl_v2_client_sync(XmmsCtrlV2Client *client,
					   gint timeout_ms);
#include "ctrlproto_batch.h"
#include "ctrlproto_subscription.h"

#endif
