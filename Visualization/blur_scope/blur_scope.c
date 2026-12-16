/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
 *  w
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "config.h"

#include <gtk/gtk.h>
#include <string.h>
#include "xmms/plugin.h"
#include "libxmms/util.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "xmms_logo.xpm"
#include "blur_scope.h"
#include "xmms/i18n.h"

static GtkWidget *window = NULL,*area;
static cairo_surface_t *bg_surface = NULL;
static gboolean config_read = FALSE;
static gboolean bscope_stopped = TRUE;
static cairo_surface_t *frame_surface = NULL;

static void bscope_init(void);
static void bscope_cleanup(void);
static void bscope_playback_stop(void);
static void bscope_render_pcm(gint16 data[2][512]);

BlurScopeConfig bscope_cfg;

VisPlugin bscope_vp =
{
	NULL,
	NULL,
	0,
	NULL,
	1,
	0,
	bscope_init,
	bscope_cleanup,
	NULL,
	bscope_configure,
	NULL,
	NULL,
	bscope_playback_stop,
	bscope_render_pcm,
	NULL
};

VisPlugin *get_vplugin_info(void)
{
	bscope_vp.description = g_strdup_printf(_("Blur Scope %s"), VERSION);
	return &bscope_vp;
}

#define WIDTH 256
#define HEIGHT 128
#define min(x,y) ((x)<(y)?(x):(y))
#define BPL	((WIDTH + 2))

static guchar rgb_buf[(WIDTH + 2) * (HEIGHT + 2)];
static guint32 ramp[256];

static void inline draw_pixel_8(guchar *buffer,gint x, gint y, guchar c)
{
	buffer[((y + 1) * BPL) + (x + 1)] = c;
}


void bscope_read_config(void)
{
	ConfigFile *cfg;
	gchar *filename;

	if(!config_read)
	{
		bscope_cfg.color = 0xFF3F7F;
		filename = xmms_user_path("config");
		cfg = xmms_cfg_open_file(filename);

		if (cfg)
		{
			xmms_cfg_read_int(cfg, "BlurScope", "color", &bscope_cfg.color);
			xmms_cfg_free(cfg);
		}
		g_free(filename);
		config_read = TRUE;
	}
}


void bscope_blur_8(guchar *ptr,gint w, gint h, gint bpl)
{
	register guint i,sum;
	register guchar *iptr;

	iptr = ptr + bpl + 1;
	i = bpl * h;
	while(i--)
	{
		sum = (iptr[-bpl] + iptr[-1] + iptr[1] + iptr[bpl]) >> 2;
		if(sum > 2)
			sum -= 2;
		*(iptr++) = sum;
	}


}

void generate_cmap(void)
{
	guint32 i,red,blue,green;
	if(window)
	{
		red = (guint32)(bscope_cfg.color / 0x10000);
		green = (guint32)((bscope_cfg.color % 0x10000)/0x100);
		blue = (guint32)(bscope_cfg.color % 0x100);
		for(i = 255; i > 0; i--)
		{
			ramp[i] = (((guint32)(i*red/256) << 16) | ((guint32)(i*green/256) << 8) | ((guint32)(i*blue/256)));
		}
		ramp[0]=0;
	}
}

static void bscope_update_frame(void)
{
	guchar *data;
	guint32 x, y;
	int stride;

	if(!frame_surface)
		return;

	/* bscope_draw() paints this surface as a cairo source, which leaves a
	 * snapshot behind; detach it before writing pixels directly. */
	cairo_surface_flush(frame_surface);
	data = cairo_image_surface_get_data(frame_surface);
	stride = cairo_image_surface_get_stride(frame_surface);
	for(y = 0; y < HEIGHT; y++)
	{
		guint32 *dst = (guint32 *) (data + (y * stride));
		guchar *src = rgb_buf + ((y + 1) * BPL) + 1;

		for(x = 0; x < WIDTH; x++)
			dst[x] = ramp[src[x]];
	}
	cairo_surface_mark_dirty(frame_surface);
}

static cairo_surface_t *bscope_logo_surface(void)
{
	GdkPixbuf *pixbuf;
	cairo_surface_t *surface;
	guchar *src, *dst;
	int width, height, rowstride, nchannels, stride, x, y;

	pixbuf = gdk_pixbuf_new_from_xpm_data((const char **) bscope_xmms_logo_xpm);
	width = gdk_pixbuf_get_width(pixbuf);
	height = gdk_pixbuf_get_height(pixbuf);
	nchannels = gdk_pixbuf_get_n_channels(pixbuf);
	rowstride = gdk_pixbuf_get_rowstride(pixbuf);
	src = gdk_pixbuf_get_pixels(pixbuf);

	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	cairo_surface_flush(surface);
	stride = cairo_image_surface_get_stride(surface);
	dst = cairo_image_surface_get_data(surface);
	for(y = 0; y < height; y++)
	{
		guint32 *d = (guint32 *) (dst + (y * stride));
		guchar *s = src + (y * rowstride);

		for(x = 0; x < width; x++)
		{
			guchar a = (nchannels == 4) ? s[(x * nchannels) + 3] : 0xff;

			if(a)
				d[x] = 0xff000000u | ((guint32) s[x * nchannels] << 16) |
				       ((guint32) s[(x * nchannels) + 1] << 8) |
				       (guint32) s[(x * nchannels) + 2];
			else
				d[x] = 0;
		}
	}
	cairo_surface_mark_dirty(surface);
	g_object_unref(pixbuf);

	return surface;
}

static void bscope_draw(GtkDrawingArea *drawing_area, cairo_t *cr,
			gint width, gint height, gpointer data)
{
	if(bscope_stopped)
	{
		if(bg_surface)
		{
			cairo_set_source_surface(cr, bg_surface, 0, 0);
			cairo_paint(cr);
		}
		return;
	}

	cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
	cairo_paint(cr);
	if(frame_surface)
	{
		cairo_set_source_surface(cr, frame_surface, 0, 0);
		cairo_paint(cr);
	}
}

static void bscope_destroy_cb(GtkWidget *w,gpointer data)
{
	bscope_vp.disable_plugin(&bscope_vp);
}

static void bscope_destroyed(GtkWidget *w, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void bscope_init(void)
{
	if(window)
		return;
	bscope_read_config();

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window),_("Blur scope"));
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(window), WIDTH, HEIGHT);
	g_signal_connect(window,"destroy",G_CALLBACK(bscope_destroy_cb),NULL);
	g_signal_connect(window, "destroy", G_CALLBACK(bscope_destroyed), &window);

	if(!bg_surface)
		bg_surface = bscope_logo_surface();

	frame_surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, WIDTH, HEIGHT);

	area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), bscope_draw,
				       NULL, NULL);
	gtk_window_set_child(GTK_WINDOW(window),area);

	generate_cmap();
	memset(rgb_buf,0,(WIDTH + 2) * (HEIGHT + 2));

	gtk_window_present(GTK_WINDOW(window));
}

static void bscope_cleanup(void)
{
	if(window)
		gtk_window_destroy(GTK_WINDOW(window));
	if(frame_surface)
	{
		cairo_surface_destroy(frame_surface);
		frame_surface = NULL;
	}
	if(bg_surface)
	{
		cairo_surface_destroy(bg_surface);
		bg_surface = NULL;
	}
}

static void bscope_playback_stop(void)
{
	if(!window)
		return;
	bscope_stopped = TRUE;
	gtk_widget_queue_draw(area);
}

static inline void draw_vert_line(guchar *buffer, gint x, gint y1, gint y2)
{
	int y;
	if(y1 < y2)
	{
		for(y = y1; y <= y2; y++)
			draw_pixel_8(buffer,x,y,0xFF);
	}
	else if(y2 < y1)
	{
		for(y = y2; y <= y1; y++)
			draw_pixel_8(buffer,x,y,0xFF);
	}
	else
		draw_pixel_8(buffer,x,y1,0xFF);
}

static void bscope_render_pcm(gint16 data[2][512])
{
	gint i,y, prev_y;

	if(!window)
		return;
	bscope_blur_8(rgb_buf, WIDTH, HEIGHT, BPL);
	prev_y = y = (HEIGHT / 2) + (data[0][0] >> 9);
	for(i = 0; i < WIDTH; i++)
	{
		y = (HEIGHT / 2) + (data[0][i >> 1] >> 9);
		if(y < 0)
			y = 0;
		if(y >= HEIGHT)
			y = HEIGHT - 1;
		draw_vert_line(rgb_buf,i,prev_y,y);
		prev_y = y;
	}

	bscope_update_frame();
	bscope_stopped = FALSE;
	gtk_widget_queue_draw(area);
	return;
}
