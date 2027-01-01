/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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

#include "main_internal.h"
#include "mainwin_refresh.h"

typedef enum
{
	REFRESH_NONE,
	REFRESH_PLAYBACK,
	REFRESH_COUNTDOWN
}
RefreshMode;

typedef struct
{
	gboolean digits_valid;
	RefreshMode digits_mode;
	gint digits[5];
	gboolean shaded_valid;
	gint shaded_prefix;
	gint shaded_min;
	gint shaded_sec;
	gboolean playlist_valid;
	gint playlist_sign;
	gint playlist_min;
	gint playlist_sec;
	gboolean progress_valid;
	gint progress_pos;
	gint progress_shaded;
}
RefreshCache;

static RefreshCache cache;

static void apply_numbers(gint minus, gint ten_min, gint min,
			  gint ten_sec, gint sec, RefreshMode mode,
			  gboolean countdown)
{
	gint values[5] = { minus, ten_min, min, ten_sec, sec };
	gint first = countdown ? 1 : 0;
	gboolean changed = !cache.digits_valid ||
		cache.digits_mode != mode;
	gint i;

	if (!changed)
	{
		for (i = first; i < 5; i++)
		{
			if (cache.digits[i] != values[i])
			{
				changed = TRUE;
				break;
			}
		}
	}
	if (!changed)
		return;
	if (countdown)
		mainwin_view_set_countdown_numbers(values[1], values[2],
						   values[3], values[4]);
	else
		mainwin_view_set_time_numbers(minus, ten_min, min, ten_sec, sec);
	cache.digits_valid = TRUE;
	cache.digits_mode = mode;
	for (i = first; i < 5; i++)
		cache.digits[i] = values[i];
}

static void apply_shaded_time(gint prefix, gint minutes, gint seconds)
{
	char tmin[16], tsec[16];

	if (mainwin_controls_shaded_progress_pressed())
	{
		cache.shaded_valid = FALSE;
		return;
	}
	if (cache.shaded_valid && cache.shaded_prefix == prefix &&
	    cache.shaded_min == minutes && cache.shaded_sec == seconds)
		return;
	g_snprintf(tmin, sizeof (tmin), "%c%2.2d", (char) prefix, minutes);
	g_snprintf(tsec, sizeof (tsec), "%2.2d", seconds);
	mainwin_view_set_shaded_time_text(tmin, tsec);
	cache.shaded_valid = TRUE;
	cache.shaded_prefix = prefix;
	cache.shaded_min = minutes;
	cache.shaded_sec = seconds;
}

static void apply_shaded_countdown(gint minutes, gint seconds)
{
	char tmin[16], tsec[16];

	if (mainwin_controls_shaded_progress_pressed())
	{
		cache.shaded_valid = FALSE;
		return;
	}
	if (cache.shaded_valid && cache.shaded_prefix == ' ' &&
	    cache.shaded_min == minutes && cache.shaded_sec == seconds)
		return;
	g_snprintf(tmin, sizeof (tmin), "%2.2d", minutes);
	g_snprintf(tsec, sizeof (tsec), "%2.2d", seconds);
	mainwin_view_set_shaded_time_text(tmin, tsec);
	cache.shaded_valid = TRUE;
	cache.shaded_prefix = ' ';
	cache.shaded_min = minutes;
	cache.shaded_sec = seconds;
}

static void compute_playlist_time(gint time, gint length, TimerMode mode,
				  gint *sign, gint *minutes, gint *seconds)
{
	gint t = time;
	gint s = ' ';

	if (mode == TIMER_REMAINING && length != -1)
	{
		t = length - time;
		s = '-';
	}
	t /= 1000;
	if (t < 0)
		t = 0;
	if (t > 99 * 60)
		t /= 60;
	*sign = s;
	*minutes = t / 60;
	*seconds = t % 60;
}

static void apply_playlist_time(gint time, gint length, TimerMode mode)
{
	gint sign, minutes, seconds;

	compute_playlist_time(time, length, mode, &sign, &minutes, &seconds);
	if (cache.playlist_valid && cache.playlist_sign == sign &&
	    cache.playlist_min == minutes && cache.playlist_sec == seconds)
		return;
	playlistwin_set_time(time, length, mode);
	cache.playlist_valid = TRUE;
	cache.playlist_sign = sign;
	cache.playlist_min = minutes;
	cache.playlist_sec = seconds;
}

static void apply_progress(gint time_ms, gint length_ms)
{
	gint time = time_ms / 1000;
	gint length = length_ms / 1000;
	gint pos, shaded;

	if (length > 0)
	{
		if (time > length)
		{
			pos = 219;
			shaded = 13;
		}
		else
		{
			pos = (time * 219) / length;
			shaded = ((time * 12) / length) + 1;
		}
	}
	else
	{
		pos = 0;
		shaded = 1;
	}
	if (cache.progress_valid && cache.progress_pos == pos &&
	    cache.progress_shaded == shaded)
		return;
	mainwin_controls_set_progress(pos, shaded);
	cache.progress_valid = TRUE;
	cache.progress_pos = pos;
	cache.progress_shaded = shaded;
}

void mainwin_refresh_countdown(gint seconds)
{
	gint t = seconds;

	apply_numbers(0, t / 600, (t / 60) % 10, (t / 10) % 6, t % 10,
		      REFRESH_COUNTDOWN, TRUE);
	apply_shaded_countdown(t / 60, t % 60);
	apply_playlist_time(t * 1000, 0, TIMER_ELAPSED);
}

void mainwin_refresh_playback(gint time_ms, gint length_ms)
{
	gint minus = 10, t, ten_min, min, ten_sec, sec;
	gchar stime_prefix = ' ';

	if (cfg.timer_mode == TIMER_REMAINING)
	{
		if (length_ms != -1)
		{
			minus = 11;
			t = length_ms - time_ms;
			stime_prefix = '-';
		}
		else
			t = time_ms;
	}
	else
		t = time_ms;
	t /= 1000;
	if (!cfg.timer_minutes_only)
	{
		if (t >= 100 * 60)
			t /= 60;
		ten_min = t / 600;
		min = (t / 60) % 10;
		ten_sec = (t / 10) % 6;
		sec = t % 10;
	}
	else
	{
		if (((t / (100 * 60)) % 10) > 0)
			minus = (t / (100 * 60)) % 10;
		ten_min = (t / 600) % 10;
		min = (t / 60) % 10;
		ten_sec = (t / 10) % 6;
		sec = t % 10;
	}
	apply_numbers(minus, ten_min, min, ten_sec, sec, REFRESH_PLAYBACK,
		      FALSE);
	apply_playlist_time(time_ms, length_ms, cfg.timer_mode);
	apply_shaded_time(stime_prefix, t / 60, t % 60);
	apply_progress(time_ms, length_ms);
}

void mainwin_refresh_reset(void)
{
	memset(&cache, 0, sizeof (cache));
}
