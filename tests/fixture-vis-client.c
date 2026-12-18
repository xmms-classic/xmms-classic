#include "libxmms/visclient.h"

#ifndef FIXTURE_NAME
#define FIXTURE_NAME "Vis Fixture"
#endif

#ifndef FIXTURE_DESCRIPTION
#define FIXTURE_DESCRIPTION "Protocol fixture visualizer"
#endif

static XmmsVisClientHost *fixture_host;
static guint8 *fixture_pixels;
static guint fixture_width;
static guint fixture_height;

static gboolean fixture_init(XmmsVisClientHost *host)
{
	if (!host || !host->present_rgba)
		return FALSE;
	if (g_getenv("XMMS_VIS_GSK_RENDERER") && g_getenv("GSK_RENDERER"))
		g_printerr("fixture renderer: %s\n", g_getenv("GSK_RENDERER"));
	fixture_host = host;
	fixture_width = host->width ? host->width : 160;
	fixture_height = host->height ? host->height : 120;
	fixture_pixels = g_malloc0(fixture_width * fixture_height * 4);
	return fixture_pixels != NULL;
}

static void fixture_cleanup(void)
{
	g_free(fixture_pixels);
	fixture_pixels = NULL;
	fixture_host = NULL;
}

static void fixture_configure(void)
{
}

static void fixture_about(void)
{
}

static void fixture_render(const XmmsVisClientFrame *frame)
{
	gboolean valid = (frame->flags & XMMS_VIS_CLIENT_FRAME_VALID) != 0;
	guint8 red = valid ? 0xff : 0x00;
	guint8 blue = valid ? 0x00 : 0xff;
	guint i;

	for (i = 0; i < fixture_width * fixture_height; i++)
	{
		fixture_pixels[i * 4] = red;
		fixture_pixels[i * 4 + 1] = 0x00;
		fixture_pixels[i * 4 + 2] = blue;
		fixture_pixels[i * 4 + 3] = 0xff;
	}
	fixture_host->present_rgba(fixture_host->user_data, fixture_pixels,
				   fixture_width, fixture_height,
				   fixture_width * 4);
}

const XmmsVisClient *xmms_vis_client_info(void)
{
	static const XmmsVisClient fixture = {
		.abi_version = XMMS_VIS_CLIENT_ABI_VERSION,
		.size = sizeof (fixture),
		.name = FIXTURE_NAME,
		.description = FIXTURE_DESCRIPTION,
		.width = 160,
		.height = 120,
		.refresh_ms = 40,
		.wants = XMMS_VIS_CLIENT_WANT_PCM | XMMS_VIS_CLIENT_WANT_FREQ,
		.pcm_channels = 2,
		.freq_channels = 1,
		.init = fixture_init,
		.cleanup = fixture_cleanup,
		.render = fixture_render,
		.configure = fixture_configure,
		.about = fixture_about,
	};

	return &fixture;
}
