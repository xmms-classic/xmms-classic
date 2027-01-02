#ifndef ALSA_THRESHOLD_FIXTURE_H
#define ALSA_THRESHOLD_FIXTURE_H

#include <errno.h>
#include <glib.h>
#include <string.h>

typedef struct
{
	snd_pcm_state_t state;
	int frame_bytes;
	int buffer_bytes;
	int period_bytes;
	int threshold_bytes;
	int queued_bytes;
	int starts;
	int start_calls;
	int start_failures;
	gboolean always_writable;
	gboolean block_writes;
	/* Model hardware poll behavior: an underrun reports POLLERR
	 * without POLLOUT instead of write readiness. */
	gboolean poll_err_in_xrun;
	gboolean stale_running_until_avail;
	int delay_errno;
	int delay_errno_once;
	int delay_frames;
	guint8 *queue;
	GByteArray *played;
} AlsaThresholdDevice;

static void threshold_device_init(AlsaThresholdDevice *device, int rate,
				  int channels)
{
	int frames = rate * 500 / 1000;
	int period_frames = rate * 50 / 1000;

	memset(device, 0, sizeof *device);
	device->frame_bytes = channels * 2;
	device->buffer_bytes = frames * device->frame_bytes;
	device->period_bytes = period_frames * device->frame_bytes;
	device->threshold_bytes = device->buffer_bytes - device->period_bytes;
	device->queue = g_malloc(device->buffer_bytes);
	device->played = g_byte_array_new();
	device->state = SND_PCM_STATE_PREPARED;
}

static void threshold_device_clear(AlsaThresholdDevice *device)
{
	g_free(device->queue);
	g_byte_array_unref(device->played);
	memset(device, 0, sizeof *device);
}

static void threshold_device_drop(AlsaThresholdDevice *device)
{
	device->state = SND_PCM_STATE_SETUP;
	device->queued_bytes = 0;
}

/* A device that vanished mid-stream: the hardware queue is gone with it. */
static void threshold_device_disconnect(AlsaThresholdDevice *device)
{
	device->state = SND_PCM_STATE_DISCONNECTED;
	device->queued_bytes = 0;
}

static void threshold_device_prepare(AlsaThresholdDevice *device)
{
	device->state = SND_PCM_STATE_PREPARED;
	device->queued_bytes = 0;
}

static int threshold_device_write(AlsaThresholdDevice *device,
				  const void *buffer, int bytes)
{
	int free_bytes, accepted;

	if (device->state != SND_PCM_STATE_PREPARED &&
	    device->state != SND_PCM_STATE_RUNNING)
		return 0;
	if (device->block_writes)
		return 0;
	free_bytes = device->buffer_bytes - device->queued_bytes;
	accepted = MIN(bytes, free_bytes);
	accepted -= accepted % device->frame_bytes;
	if (accepted <= 0)
		return 0;
	memcpy(device->queue + device->queued_bytes, buffer, accepted);
	device->queued_bytes += accepted;
	if (device->state == SND_PCM_STATE_PREPARED &&
	    device->queued_bytes >= device->threshold_bytes)
	{
		device->state = SND_PCM_STATE_RUNNING;
		device->starts++;
	}
	return accepted;
}

static int threshold_device_start(AlsaThresholdDevice *device)
{
	device->start_calls++;
	if (device->start_failures > 0)
	{
		device->start_failures--;
		return -EIO;
	}
	if (device->state == SND_PCM_STATE_PREPARED &&
	    device->queued_bytes > 0)
	{
		device->state = SND_PCM_STATE_RUNNING;
		device->starts++;
	}
	return 0;
}

static snd_pcm_sframes_t threshold_device_delay(AlsaThresholdDevice *device)
{
	if (device->delay_frames)
		return device->delay_frames;
	if (device->state != SND_PCM_STATE_RUNNING &&
	    device->state != SND_PCM_STATE_PREPARED &&
	    device->state != SND_PCM_STATE_PAUSED)
		return 0;
	return device->queued_bytes / device->frame_bytes;
}

static int threshold_device_pause(AlsaThresholdDevice *device, int enable)
{
	if (enable)
	{
		if (device->state == SND_PCM_STATE_RUNNING)
			device->state = SND_PCM_STATE_PAUSED;
	}
	else if (device->state == SND_PCM_STATE_PAUSED)
		device->state = SND_PCM_STATE_RUNNING;
	return 0;
}

static gboolean threshold_device_play(AlsaThresholdDevice *device, int bytes)
{
	if (device->state != SND_PCM_STATE_RUNNING || bytes < 0 ||
	    bytes > device->queued_bytes || bytes % device->frame_bytes)
		return FALSE;
	if (bytes > 0)
	{
		g_byte_array_append(device->played, device->queue, bytes);
		memmove(device->queue, device->queue + bytes,
			device->queued_bytes - bytes);
		device->queued_bytes -= bytes;
	}
	if (device->queued_bytes == 0 && !device->stale_running_until_avail)
		device->state = SND_PCM_STATE_XRUN;
	return TRUE;
}

static gboolean threshold_device_play_all(AlsaThresholdDevice *device)
{
	return threshold_device_play(device, device->queued_bytes);
}

static snd_pcm_sframes_t threshold_device_avail_update(
	AlsaThresholdDevice *device)
{
	if (device->stale_running_until_avail &&
	    device->state == SND_PCM_STATE_RUNNING &&
	    device->queued_bytes == 0)
	{
		device->state = SND_PCM_STATE_XRUN;
		return -EPIPE;
	}
	if (device->state == SND_PCM_STATE_XRUN)
		return -EPIPE;
	if (device->state == SND_PCM_STATE_RUNNING ||
	    device->state == SND_PCM_STATE_PREPARED ||
	    device->state == SND_PCM_STATE_PAUSED)
		return (device->buffer_bytes - device->queued_bytes) /
			device->frame_bytes;
	return -EBADFD;
}

#endif
