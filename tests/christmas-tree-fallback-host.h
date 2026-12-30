#ifndef XMMS_TEST_CHRISTMAS_TREE_FALLBACK_HOST_H
#define XMMS_TEST_CHRISTMAS_TREE_FALLBACK_HOST_H

#include <glib.h>
#include <string.h>

#include "libxmms/visclient.h"

typedef struct
{
	guint width;
	guint height;
	guint8 *pixels;
	guint presented_width;
	guint presented_height;
	guint present_count;
	gboolean accept;
	gboolean keep_awake_known;
	gboolean keep_awake_requested;
	guint keep_awake_calls;
} FakeHost;

static gboolean fake_present(gpointer user_data, const guint8 *pixels,
			     guint width, guint height, guint stride)
{
	FakeHost *fake = user_data;

	if (!fake->accept)
		return FALSE;
	g_free(fake->pixels);
	fake->pixels = g_malloc((gsize) width * height * 4);
	if (stride == width * 4)
		memcpy(fake->pixels, pixels, (gsize) width * height * 4);
	else
	{
		guint row;

		for (row = 0; row < height; row++)
			memcpy(fake->pixels + (gsize) row * width * 4,
			       pixels + (gsize) row * stride,
			       (gsize) width * 4);
	}
	fake->presented_width = width;
	fake->presented_height = height;
	fake->present_count++;
	return TRUE;
}

static void fake_get_size(gpointer user_data, guint *width, guint *height)
{
	FakeHost *fake = user_data;

	*width = fake->width;
	*height = fake->height;
}

static void fake_request_keep_awake(gpointer user_data, gboolean enabled)
{
	FakeHost *fake = user_data;

	fake->keep_awake_known = TRUE;
	fake->keep_awake_requested = enabled;
	fake->keep_awake_calls++;
}

static void setup_host(XmmsVisClientHost *host, FakeHost *fake,
		       guint width, guint height)
{
	memset(fake, 0, sizeof (*fake));
	fake->width = width;
	fake->height = height;
	fake->accept = TRUE;
	memset(host, 0, sizeof (*host));
	host->size = sizeof (*host);
	host->abi_version = XMMS_VIS_CLIENT_ABI_VERSION;
	host->width = width;
	host->height = height;
	host->user_data = fake;
	host->present_rgba = fake_present;
	host->get_size = fake_get_size;
	host->gl_available = FALSE;
	host->request_keep_awake = fake_request_keep_awake;
}

static void fill_frame(XmmsVisClientFrame *frame, gint16 *freq,
		       gboolean valid)
{
	memset(frame, 0, sizeof (*frame));
	frame->wants = XMMS_VIS_CLIENT_WANT_FREQ;
	frame->freq_channels = 1;
	frame->freq[0] = freq;
	frame->freq_bins = XMMS_VIS_CLIENT_FREQ_BINS;
	frame->flags = valid ? XMMS_VIS_CLIENT_FRAME_VALID : 0;
}

#endif
