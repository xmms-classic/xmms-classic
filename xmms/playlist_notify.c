/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include "xmms.h"
#include "main_internal.h"
#include "playlist_notify.h"
#include "playback_notify.h"
#include "playlist_transition.h"
#include "playlistwin_internal.h"

#define NOTIFY_LIST		(1u << 0)
#define NOTIFY_POSITION		(1u << 1)
#define NOTIFY_CLEAR		(1u << 2)
#define NOTIFY_INFO_TEXT	(1u << 3)
#define NOTIFY_SONG_INFO	(1u << 4)

#define POSITION_INTERVAL_US	(PLAYLIST_NOTIFY_POSITION_INTERVAL_MS * 1000)

static pthread_t notify_main_thread;
static gboolean notify_main_thread_set;
static GMutex notify_mutex;
static guint notify_pending;
static guint notify_idle;
static guint64 playback_id;
static guint64 track_epoch;
static guint64 state_token;
static gint latest_rate, latest_freq, latest_nch;

typedef struct
{
	gboolean valid;
	guint64 playback_id;
	guint64 state_token;
	gint playlist_pos;
	gchar *filename;
	gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
}
PendingMetadata;

typedef struct
{
	gboolean valid;
	guint64 playback_id;
	guint64 state_token;
	gchar *text;
}
PendingStatus;

static PendingMetadata pending_metadata;
static PendingStatus pending_status;

static gboolean position_pending;
static guint64 position_playback_id;
static guint64 position_state_token;
static gint position_time_ms;
static GSource *position_source;
static guint position_source_id;
static gboolean position_armed;
static gint64 position_last_dispatch_us;
static guint position_scheduled_delay_ms;
static PlaylistNotifyClock position_clock = g_get_monotonic_time;

static gboolean notify_on_main_thread(void)
{
	return notify_main_thread_set &&
		pthread_equal(pthread_self(), notify_main_thread);
}
static gboolean token_matches_locked(guint64 id, guint64 token)
{
	return id == playback_id && token == state_token;
}
static void pending_metadata_free_locked(void)
{
	g_free(pending_metadata.filename);
	g_free(pending_metadata.title);
	memset(&pending_metadata, 0, sizeof pending_metadata);
}
static void pending_status_free_locked(void)
{
	g_free(pending_status.text);
	memset(&pending_status, 0, sizeof pending_status);
}
static void cancel_position_source_locked(void)
{
	if (position_source)
		g_source_set_ready_time(position_source, -1);
	position_armed = FALSE;
	position_scheduled_delay_ms = 0;
}
static void invalidate_pending_updates_locked(void)
{
	pending_metadata_free_locked();
	pending_status_free_locked();
	position_pending = FALSE;
	cancel_position_source_locked();
	position_last_dispatch_us = 0;
}
static void notify_position_dispatch(guint64 id, gint time_ms)
{
	PlaylistNotifyPosition position = { id, time_ms };
	playback_notify_dispatch_position(&position);
}
static void notify_position_dispatch_legacy(void)
{
	int pos;

	if (!get_playlist_length())
		return;
	pos = get_playlist_position();
	playlistwin_check_pos_current(pos);
	mainwin_set_info_text();
	playlistwin_update_list();
}
static void notify_playback_started_dispatch(const char *filename)
{
	if (!filename)
		return;
	equalizerwin_load_auto_preset((char *) filename);
	equalizerwin_apply_state();
}
static void notify_metadata_dispatch(PendingMetadata *meta)
{
	PlaylistNotifyMetadata metadata;
	if (!meta || !meta->valid)
		return;
	metadata = (PlaylistNotifyMetadata){
		meta->playback_id, meta->playlist_pos, meta->filename,
		meta->title, meta->length, meta->rate, meta->freq, meta->nch
	};
	playback_notify_dispatch_metadata(&metadata);
}
static void notify_dispatch(guint pending, PendingMetadata *meta,
			    PendingStatus *status)
{
	g_assert(notify_on_main_thread());
	if (pending & NOTIFY_CLEAR)
	{
		mainwin_clear_song_info();
		playback_notify_dispatch_metadata(NULL);
	}
	if (pending & NOTIFY_LIST)
	{
		playlistwin_update_list();
		playback_notify_dispatch_list();
	}
	if (pending & NOTIFY_POSITION)
		notify_position_dispatch_legacy();
	if (pending & NOTIFY_INFO_TEXT)
	{
		if (status && status->valid)
			input_set_info_text_main(status->text);
		mainwin_set_info_text();
	}
	if ((pending & NOTIFY_SONG_INFO) && meta && meta->valid)
	{
		mainwin_set_song_info(meta->rate, meta->freq, meta->nch);
		notify_metadata_dispatch(meta);
	}
}
static gboolean notify_idle_cb(gpointer data)
{
	guint pending;
	PendingMetadata meta;
	PendingStatus status;

	(void) data;

	g_mutex_lock(&notify_mutex);
	pending = notify_pending;
	notify_pending = 0;
	notify_idle = 0;
	meta = pending_metadata;
	memset(&pending_metadata, 0, sizeof pending_metadata);
	status = pending_status;
	memset(&pending_status, 0, sizeof pending_status);
	if (meta.valid && !token_matches_locked(meta.playback_id,
						meta.state_token))
		meta.valid = FALSE;
	if (status.valid && !token_matches_locked(status.playback_id,
						  status.state_token))
		status.valid = FALSE;
	g_mutex_unlock(&notify_mutex);

	notify_dispatch(pending, &meta, &status);
	g_free(meta.filename);
	g_free(meta.title);
	g_free(status.text);
	return G_SOURCE_REMOVE;
}
static void notify_queue_locked(guint event)
{
	notify_pending |= event;
	if (!notify_idle)
		notify_idle = g_idle_add(notify_idle_cb, NULL);
}

/* Callers must not hold PL_LOCK: dispatch takes the widget lock, and the
 * list painter snapshots the playlist under PL_LOCK, so notifying under
 * PL_LOCK can deadlock. */
static void notify_queue(guint event)
{
	g_mutex_lock(&notify_mutex);
	notify_queue_locked(event);
	g_mutex_unlock(&notify_mutex);
}
static void notify_post(guint event)
{
	if (notify_on_main_thread())
	{
		notify_dispatch(event, NULL, NULL);
		return;
	}
	notify_queue(event);
}
static gboolean notify_position_source_dispatch(GSource *source,
						GSourceFunc callback,
						gpointer data)
{
	gboolean deliver = FALSE;
	guint64 id = 0;
	gint time_ms = 0;
	(void) source;
	(void) callback;
	(void) data;
	g_mutex_lock(&notify_mutex);
	position_armed = FALSE;
	position_scheduled_delay_ms = 0;
	g_source_set_ready_time(position_source, -1);
	if (position_pending)
	{
		position_pending = FALSE;
		if (token_matches_locked(position_playback_id,
					 position_state_token))
		{
			id = position_playback_id;
			time_ms = position_time_ms;
			position_last_dispatch_us = position_clock();
			deliver = TRUE;
		}
	}
	g_mutex_unlock(&notify_mutex);
	if (deliver)
		notify_position_dispatch(id, time_ms);
	return G_SOURCE_CONTINUE;
}
static GSourceFuncs position_source_funcs = { NULL, NULL, notify_position_source_dispatch, NULL, NULL, NULL };
static void schedule_position_locked(void)
{
	gint64 now, due, ready;
	if (position_armed)
		return;
	if (!position_source)
	{
		position_source = g_source_new(&position_source_funcs,
					       sizeof(GSource));
		position_source_id = g_source_attach(position_source, g_main_context_default());
	}
	now = position_clock();
	due = position_last_dispatch_us > 0 ?
		position_last_dispatch_us + POSITION_INTERVAL_US : 0;
	if (due <= now)
	{
		position_scheduled_delay_ms = 0;
		ready = 0;
	}
	else
	{
		guint ms = (guint) ((due - now + 999) / 1000);
		position_scheduled_delay_ms = ms ? ms : 1;
		ready = g_get_monotonic_time() +
			position_scheduled_delay_ms * G_TIME_SPAN_MILLISECOND;
	}
	position_armed = TRUE;
	g_source_set_ready_time(position_source, ready);
}
void playlist_notify_init(pthread_t main_thread)
{
	notify_main_thread = main_thread;
	notify_main_thread_set = TRUE;
}
void playlist_notify_list(void) { notify_post(NOTIFY_LIST); }

void playlist_notify_position(void) { notify_post(NOTIFY_POSITION); }
void playlist_notify_check_position(int pos)
{
	if (pos < 0)
		return;
	if (notify_on_main_thread())
	{
		playlistwin_check_pos_current(pos);
		return;
	}
	notify_queue(NOTIFY_POSITION);
}
void playlist_notify_clear(void)
{
	g_mutex_lock(&notify_mutex);
	track_epoch++;
	state_token++;
	invalidate_pending_updates_locked();
	g_mutex_unlock(&notify_mutex);
	notify_post(NOTIFY_CLEAR);
}
void playlist_notify_info_text(void) { notify_post(NOTIFY_INFO_TEXT); }

void playlist_notify_info_text_set_identity(PlaybackIdentity identity, const gchar *text)
{
	g_mutex_lock(&notify_mutex);
	if (identity.playback_id == playback_id && identity.epoch == track_epoch)
	{
		pending_status_free_locked();
		pending_status.valid = TRUE;
		pending_status.playback_id = playback_id;
		pending_status.state_token = state_token;
		pending_status.text = g_strdup(text);
		notify_queue_locked(NOTIFY_INFO_TEXT);
	}
	g_mutex_unlock(&notify_mutex);
}
void playlist_notify_info_text_set(const gchar *text)
{
	playlist_notify_info_text_set_identity(playlist_notify_playback_identity(), text);
}
void playlist_notify_info_text_discard(void)
{
	g_mutex_lock(&notify_mutex);
	pending_status_free_locked();
	notify_pending &= ~NOTIFY_INFO_TEXT;
	g_mutex_unlock(&notify_mutex);
}
void playlist_notify_song_info(int rate, int freq, int nch)
{
	PlaylistNotifyToken token = playlist_notify_callback_token();

	playlist_notify_song_info_for(token, rate, freq, nch);
}
void playlist_notify_song_info_for(PlaylistNotifyToken token, int rate,
				   int freq, int nch)
{
	PlaylistRow *row;
	if (!playlist_notify_token_current(token))
		return;
	row = playlist_snapshot_current();
	if (!row)
		return;
	g_mutex_lock(&notify_mutex);
	if (!token_matches_locked(token.playback_id, token.state_token))
	{
		g_mutex_unlock(&notify_mutex);
		playlist_row_free(row);
		return;
	}
	pending_metadata_free_locked();
	pending_metadata = (PendingMetadata){
		.valid = TRUE, .playback_id = playback_id,
		.state_token = state_token, .playlist_pos = row->position,
		.filename = g_strdup(row->filename ? row->filename : ""),
		.title = g_strdup(row->title ? row->title : ""),
		.length = row->length, .rate = rate, .freq = freq, .nch = nch };
	latest_rate = rate, latest_freq = freq, latest_nch = nch;
	notify_queue_locked(NOTIFY_SONG_INFO);
	playlist_transition_record_start(row, &token, rate, freq, nch);
	g_mutex_unlock(&notify_mutex);
	playlist_row_free(row);
}
void playlist_notify_identity_snapshot(PlaybackIdentity *identity)
{
	g_mutex_lock(&notify_mutex);
	*identity = (PlaybackIdentity){ playback_id, track_epoch };
	g_mutex_unlock(&notify_mutex);
}
/* Judge the identity and take the state token under one notify lock hold. */
gboolean playlist_notify_identity_token_current(PlaybackIdentity identity,
						PlaylistNotifyToken *token)
{
	gboolean current;

	g_mutex_lock(&notify_mutex);
	current = identity.playback_id == playback_id &&
		identity.epoch == track_epoch;
	if (current)
		*token = (PlaylistNotifyToken){ playback_id, state_token };
	g_mutex_unlock(&notify_mutex);
	return current;
}
PlaylistNotifyToken playlist_notify_callback_token(void)
{
	PlaylistNotifyToken current;

	g_mutex_lock(&notify_mutex);
	current.playback_id = playback_id;
	current.state_token = state_token;
	g_mutex_unlock(&notify_mutex);
	return current;
}
gboolean playlist_notify_token_current(PlaylistNotifyToken token)
{
	gboolean current;

	g_mutex_lock(&notify_mutex);
	current = token_matches_locked(token.playback_id, token.state_token);
	g_mutex_unlock(&notify_mutex);
	return current;
}
guint64 playlist_notify_playback_id(void)
{
	guint64 id;

	g_mutex_lock(&notify_mutex);
	id = playback_id;
	g_mutex_unlock(&notify_mutex);
	return id;
}
void playlist_notify_playback_position(gint time_ms)
{
	g_mutex_lock(&notify_mutex);
	if (playback_id)
	{
		position_pending = TRUE;
		position_playback_id = playback_id;
		position_state_token = state_token;
		position_time_ms = time_ms;
		schedule_position_locked();
	}
	g_mutex_unlock(&notify_mutex);
}
void playlist_notify_set_position_clock(PlaylistNotifyClock clock)
{
	g_mutex_lock(&notify_mutex);
	position_clock = clock ? clock : g_get_monotonic_time;
	g_mutex_unlock(&notify_mutex);
}
guint playlist_notify_position_scheduled_delay_ms(void)
{
	guint delay;

	g_mutex_lock(&notify_mutex);
	delay = position_scheduled_delay_ms;
	g_mutex_unlock(&notify_mutex);
	return delay;
}
guint playlist_notify_position_source_id(void)
{
	return position_source_id;
}
void playlist_notify_playback_seek(void)
{
	g_mutex_lock(&notify_mutex);
	state_token++;
	invalidate_pending_updates_locked();
	g_mutex_unlock(&notify_mutex);
}
void playlist_notify_playback_start(void)
{
	g_assert(notify_on_main_thread());
	g_mutex_lock(&notify_mutex);
	playback_id++;
	track_epoch++;
	state_token++;
	invalidate_pending_updates_locked();
	latest_rate = latest_freq = latest_nch = 0;
	g_mutex_unlock(&notify_mutex);
	vis_clear_data(mainwin_vis);
	vis_clear_data(playlistwin_vis);
	svis_clear_data(mainwin_svis);
	mainwin_disable_seekbar();
}
void playlist_notify_playback_started(const char *filename)
{
	PlaylistNotifyToken token;
	gint rate, freq, nch;

	g_assert(notify_on_main_thread());
	notify_playback_started_dispatch(filename);
	token = playlist_notify_callback_token();
	g_mutex_lock(&notify_mutex);
	rate = latest_rate, freq = latest_freq, nch = latest_nch;
	g_mutex_unlock(&notify_mutex);
	playlist_notify_song_info_for(token, rate, freq, nch);
}
