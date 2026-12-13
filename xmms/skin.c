/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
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
#include "defskin/main.xpm"
#include "defskin/cbuttons.xpm"
#include "defskin/titlebar.xpm"
#include "defskin/shufrep.xpm"
#include "defskin/text.xpm"
#include "defskin/volume.xpm"
#include "defskin/monoster.xpm"
#include "defskin/playpaus.xpm"
#include "defskin/nums_ex.xpm"
#include "defskin/posbar.xpm"
#include "defskin/pledit.xpm"
#include "defskin/eqmain.xpm"
#include "defskin/eq_ex.xpm"

#include <ctype.h>

#ifndef HAVE_MKDTEMP
char* mkdtemp(char* path);
#endif

Skin *skin;
static int skin_current_num;

static const gint skin_default_viscolor[24][3] =
{
	{9,34,53},
	{10,18,26},
	{0,54,108},
	{0,58,116},
	{0,62,124},
	{0,66,132},
	{0,70,140},
	{0,74,148},
	{0,78,156},
	{0,82,164},
	{0,86,172},
	{0,92,184},
	{0,98,196},
	{0,104,208},
	{0,110,220},
	{0,116,232},
	{0,122,244},
	{0,128,255},
	{0,128,255},
	{0,104,208},
	{0,80,160},
	{0,56,112},
	{0,32,64},
	{200, 200, 200}
};

static void setup_skin_masks(void)
{
	if (cfg.show_wm_decorations)
		return;
	if (cfg.player_visible)
		dock_apply_shape_mask(mainwin,
				      skin_get_mask(SKIN_MASK_MAIN,
						    cfg.doublesize + 1,
						    cfg.player_shaded));
	dock_apply_shape_mask(equalizerwin,
			      skin_get_mask(SKIN_MASK_EQ,
					    EQUALIZER_SCALE + 1,
					    cfg.equalizer_shaded));
}

static cairo_surface_t *create_default_mask(gint w, gint h)
{
	cairo_surface_t *ret;
	cairo_t *cr;

	ret = cairo_image_surface_create(CAIRO_FORMAT_A1, w, h);
	cr = cairo_create(ret);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);
	cairo_rectangle(cr, 0, 0, w, h);
	cairo_fill(cr);
	cairo_destroy(cr);

	return ret;
}

static cairo_surface_t *surface_from_pixbuf(GdkPixbuf * pixbuf)
{
	cairo_surface_t *surface;
	guint8 *base;
	const guchar *src, *row;
	guint32 *dst;
	gint width, height, nchannels, rowstride, stride;
	gint x, y;

	width = gdk_pixbuf_get_width(pixbuf);
	height = gdk_pixbuf_get_height(pixbuf);
	nchannels = gdk_pixbuf_get_n_channels(pixbuf);
	rowstride = gdk_pixbuf_get_rowstride(pixbuf);
	src = gdk_pixbuf_get_pixels(pixbuf);

	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	base = cairo_image_surface_get_data(surface);
	stride = cairo_image_surface_get_stride(surface);

	for (y = 0; y < height; y++)
	{
		row = src + y * rowstride;
		dst = (guint32 *) (base + y * stride);
		for (x = 0; x < width; x++)
		{
			const guchar *pixel = row + x * nchannels;
			guchar alpha = (nchannels == 4) ? pixel[3] : 0xff;

			if (!alpha)
				dst[x] = 0xff000000u;
			else
				dst[x] = 0xff000000u | ((guint32) pixel[0] << 16) |
					((guint32) pixel[1] << 8) | pixel[2];
		}
	}
	cairo_surface_mark_dirty(surface);

	return surface;
}

static cairo_surface_t *create_default_pixmap(gchar ** skindata)
{
	GdkPixbuf *pixbuf;
	cairo_surface_t *surface;

	pixbuf = gdk_pixbuf_new_from_xpm_data((const char **) skindata);
	if (!pixbuf)
		return NULL;

	surface = surface_from_pixbuf(pixbuf);
	g_object_unref(pixbuf);

	return surface;
}

static void load_def_pixmap(SkinPixmap *skinpixmap, gchar **skindata)
{
	skinpixmap->def_pixmap = create_default_pixmap(skindata);
	if (!skinpixmap->def_pixmap)
		return;
	skinpixmap->width = cairo_image_surface_get_width(skinpixmap->def_pixmap);
	skinpixmap->height = cairo_image_surface_get_height(skinpixmap->def_pixmap);
}

static guint32 skin_surface_pixel(cairo_surface_t *surface, gint x, gint y)
{
	guint8 *data = cairo_image_surface_get_data(surface);
	gint stride = cairo_image_surface_get_stride(surface);
	guint32 *pixel = (guint32 *) (data + y * stride);

	return pixel[x] & 0x00ffffff;
}

static glong skin_calc_luminance(guint32 rgb)
{
	return (0.212671 * ((rgb >> 16) & 0xff) +
		0.715160 * ((rgb >> 8) & 0xff) +
		0.072169 * (rgb & 0xff));
}

static void skin_get_textcolors(cairo_surface_t *text, GdkRGBA *bgc, GdkRGBA *fgc)
{

	guint32 bg, fg;
	gint i;

	if (text == NULL)
		return;
	if (cairo_image_surface_get_width(text) < 152 ||
	    cairo_image_surface_get_height(text) < 6)
		return;
	cairo_surface_flush(text);

	for (i = 0; i < 6; i ++)
	{
		guint32 c;
		gint x;
		glong d, max_d;

		bg = skin_surface_pixel(text, 151, i);
		bgc[i].red = ((bg >> 16) & 0xff) / 255.0;
		bgc[i].green = ((bg >> 8) & 0xff) / 255.0;
		bgc[i].blue = (bg & 0xff) / 255.0;
		bgc[i].alpha = 1.0;

		max_d = 0;
		fg = bg;
		for (x = 1; x < 150; x ++)
		{
			c = skin_surface_pixel(text, x, i);

			d = labs(skin_calc_luminance(c) -
				 skin_calc_luminance(bg));
			if (d > max_d)
			{
				fg = c;
				max_d = d;
			}
		}
		fgc[i].red = ((fg >> 16) & 0xff) / 255.0;
		fgc[i].green = ((fg >> 8) & 0xff) / 255.0;
		fgc[i].blue = (fg & 0xff) / 255.0;
		fgc[i].alpha = 1.0;
	}
}

void init_skins(void)
{
	gint i;

	skin = (Skin *) g_malloc0(sizeof (Skin));
	load_def_pixmap(&skin->main, skin_main);
	load_def_pixmap(&skin->cbuttons, skin_cbuttons);
	load_def_pixmap(&skin->titlebar, skin_titlebar);
	load_def_pixmap(&skin->shufrep, skin_shufrep);
	load_def_pixmap(&skin->text, skin_text);
	skin_get_textcolors(skin->text.def_pixmap, skin->def_textbg, skin->def_textfg);
	load_def_pixmap(&skin->volume, skin_volume);
	load_def_pixmap(&skin->balance, skin_volume);
	load_def_pixmap(&skin->monostereo, skin_monoster);
	load_def_pixmap(&skin->playpause, skin_playpaus);
	load_def_pixmap(&skin->numbers, skin_nums_ex);
	load_def_pixmap(&skin->posbar, skin_posbar);
	load_def_pixmap(&skin->pledit, skin_pledit);
	load_def_pixmap(&skin->eqmain, skin_eqmain);
	load_def_pixmap(&skin->eq_ex, skin_eq_ex);

	skin->def_pledit_normal.red = 0x2400 / 65535.0;
	skin->def_pledit_normal.green = 0x9900 / 65535.0;
	skin->def_pledit_normal.blue = 0xffff / 65535.0;
	skin->def_pledit_normal.alpha = 1.0;
	skin->def_pledit_current.red = 0xffff / 65535.0;
	skin->def_pledit_current.green = 0xee00 / 65535.0;
	skin->def_pledit_current.blue = 0xffff / 65535.0;
	skin->def_pledit_current.alpha = 1.0;
	skin->def_pledit_normalbg.red = 0x0A00 / 65535.0;
	skin->def_pledit_normalbg.green = 0x1200 / 65535.0;
	skin->def_pledit_normalbg.blue = 0x0A00 / 65535.0;
	skin->def_pledit_normalbg.alpha = 1.0;
	skin->def_pledit_selectedbg.red = 0x0A00 / 65535.0;
	skin->def_pledit_selectedbg.green = 0x1200 / 65535.0;
	skin->def_pledit_selectedbg.blue = 0x4A00 / 65535.0;
	skin->def_pledit_selectedbg.alpha = 1.0;
	for (i = 0; i < 24; i++)
	{
		skin->vis_color[i][0] = skin_default_viscolor[i][0];
		skin->vis_color[i][1] = skin_default_viscolor[i][1];
		skin->vis_color[i][2] = skin_default_viscolor[i][2];
	}
	for (i = 1; i <= XMMS_SKIN_MAX_SCALE; i++)
	{
		skin->def_mask[i] = create_default_mask(275 * i, 116 * i);
		skin->def_mask_shade[i] = create_default_mask(275 * i, 14 * i);
	}

	setup_skin_masks();

	create_skin_window();
}

static guint hex_chars_to_int(gchar c, gchar d)
{
	gchar str[3];

	str[0] = c;
	str[1] = d;
	str[2] = '\0';

	return (CLAMP(strtol(str, NULL, 16), 0, 255) * 256);
}

GdkRGBA *load_skin_color(const gchar * path, const gchar * file, const gchar * section, const gchar * key)
{
	gchar *filename, *value;
	GdkRGBA *color = NULL;

	filename = find_file_recursively(path, file);
	if (filename)
	{
		value = read_ini_string(filename, section, key);
		if (value)
		{
			gchar *ptr = value;
			gint len;
			color = g_malloc0(sizeof (GdkRGBA));
			color->alpha = 1.0;
			g_strchug(g_strchomp(value));
			if (value[0] == '#')
				ptr++;
			len = strlen(ptr);

			if (len >= 6)
			{
				color->red = hex_chars_to_int(*ptr,
							      *(ptr + 1)) / 65535.0;
				ptr += 2;
			}
			if (len >= 4)
			{
				color->green = hex_chars_to_int(*ptr,
								*(ptr + 1)) / 65535.0;
				ptr += 2;
			}
			if (len >= 2)
				color->blue = hex_chars_to_int(*ptr,
							       *(ptr + 1)) / 65535.0;


			g_free(value);
		}
		g_free(filename);
	}
	return color;
}

static void load_skin_pixmap(SkinPixmap *skinpixmap,
			     const gchar * path, const gchar * file)
{
	char *filename;
	gint w, h;

	filename = find_file_recursively(path, file);

	if (!filename)
		return;

	skinpixmap->pixmap = read_bmp(filename);

	g_free(filename);

	if (!skinpixmap->pixmap)
		return;
	w = cairo_image_surface_get_width(skinpixmap->pixmap);
	h = cairo_image_surface_get_height(skinpixmap->pixmap);

	skinpixmap->current_width = MIN(w, skinpixmap->width);
	skinpixmap->current_height = MIN(h, skinpixmap->height);
}

cairo_surface_t *skin_create_transparent_mask(const gchar * path, const gchar * file, const gchar * section, gint width, gint height, gint scale)
{
	gchar *filename;

	cairo_surface_t *mask = NULL;
	cairo_t *cr = NULL;
	gint *gpoints;

	gboolean created_mask = FALSE;
	GArray *num, *point;
	gint i, j, k;

	if (!path)
		return NULL;
	filename = find_file_recursively(path, file);
	if (!filename)
		return NULL;

	if ((num = read_ini_array(filename, section, "NumPoints")) == NULL)
	{
		g_free(filename);
		return NULL;
	}

	if ((point = read_ini_array(filename, section, "PointList")) == NULL)
	{
		g_array_free(num, TRUE);
		g_free(filename);
		return NULL;
	}

	mask = cairo_image_surface_create(CAIRO_FORMAT_A1, width, height);
	cr = cairo_create(mask);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 1.0);

	j = 0;
	for (i = 0; i < num->len; i++)
	{
		if ((point->len - j) >= (g_array_index(num, gint, i) * 2))
		{
			created_mask = TRUE;
			gpoints = g_malloc(g_array_index(num, gint, i) * 2 * sizeof (gint));
			for (k = 0; k < g_array_index(num, gint, i); k++)
			{
				gpoints[k * 2] = g_array_index(point, gint, j + k * 2) * scale;
				gpoints[k * 2 + 1] = g_array_index(point, gint, j + k * 2 + 1) * scale;
			}
			j += k * 2;
			if (g_array_index(num, gint, i) > 0)
			{
				cairo_move_to(cr, gpoints[0], gpoints[1]);
				for (k = 1; k < g_array_index(num, gint, i); k++)
					cairo_line_to(cr, gpoints[k * 2], gpoints[k * 2 + 1]);
				cairo_close_path(cr);
				cairo_fill(cr);
			}
			g_free(gpoints);
		}
	}
	g_array_free(num, TRUE);
	g_array_free(point, TRUE);
	g_free(filename);

	if (!created_mask)
	{
		cairo_rectangle(cr, 0, 0, width, height);
		cairo_fill(cr);
	}

	cairo_destroy(cr);

	return mask;
}

void load_skin_viscolor(const gchar * path, const gchar * file)
{
	FILE *f;
	gint i, c;
	gchar line[256], *filename;
	GArray *a;

	for (i = 0; i < 24; i++)
	{
		skin->vis_color[i][0] = skin_default_viscolor[i][0];
		skin->vis_color[i][1] = skin_default_viscolor[i][1];
		skin->vis_color[i][2] = skin_default_viscolor[i][2];
	}

	filename = find_file_recursively(path, file);
	if (!filename)
		return;

	if ((f = fopen(filename, "r")) == NULL)
	{
		g_free(filename);
		return;
	}

	for (i = 0; i < 24; i++)
	{
		if (fgets(line, 255, f))
		{
			a = string_to_garray(line);
			if (a->len > 2)
			{
				for (c = 0; c < 3; c++)
					skin->vis_color[i][c] = g_array_index(a, gint, c);
			}
			g_array_free(a, TRUE);
		}
		else
			break;

	}
	fclose(f);
	g_free(filename);
}

static void skin_numbers_generate_dash(SkinPixmap *numbers)
{
	cairo_surface_t *pixmap;
	cairo_t *cr;

	if (numbers->pixmap == NULL ||
	    numbers->current_width < 99)
		return;

	pixmap = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 108,
					    numbers->current_height);
	cr = cairo_create(pixmap);
	cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
	cairo_paint(cr);
	skin_draw_pixmap(cr, SKIN_NUMBERS,
			 0, 0, 0, 0, 99, 13);
	skin_draw_pixmap(cr, SKIN_NUMBERS,
			 90, 0, 99, 0, 9, 13);
	skin_draw_pixmap(cr, SKIN_NUMBERS,
			 20, 6, 101, 6, 5, 1);
	cairo_destroy(cr);
	cairo_surface_destroy(numbers->pixmap);
	numbers->pixmap = pixmap;
	numbers->current_width = 108;
}


static void skin_free_pixmap(SkinPixmap *p)
{
	if (p->pixmap)
		cairo_surface_destroy(p->pixmap);
	p->pixmap = NULL;
}

void free_skin(void)
{
	gint i;

	skin_free_pixmap(&skin->main);
	skin_free_pixmap(&skin->cbuttons);
	skin_free_pixmap(&skin->titlebar);
	skin_free_pixmap(&skin->shufrep);
	skin_free_pixmap(&skin->text);
	skin_free_pixmap(&skin->volume);
	skin_free_pixmap(&skin->balance);
	skin_free_pixmap(&skin->monostereo);
	skin_free_pixmap(&skin->playpause);
	skin_free_pixmap(&skin->numbers);
	skin_free_pixmap(&skin->posbar);
	skin_free_pixmap(&skin->pledit);
	skin_free_pixmap(&skin->eqmain);
	skin_free_pixmap(&skin->eq_ex);

	for (i = 1; i <= XMMS_SKIN_MAX_SCALE; i++)
	{
		if (skin->mask_main[i])
			cairo_surface_destroy(skin->mask_main[i]);
		if (skin->mask_shade[i])
			cairo_surface_destroy(skin->mask_shade[i]);
		if (skin->mask_eq[i])
			cairo_surface_destroy(skin->mask_eq[i]);
		if (skin->mask_eq_shade[i])
			cairo_surface_destroy(skin->mask_eq_shade[i]);

		skin->mask_main[i] = NULL;
		skin->mask_shade[i] = NULL;
		skin->mask_eq[i] = NULL;
		skin->mask_eq_shade[i] = NULL;
	}

	if (skin->pledit_normal)
		g_free(skin->pledit_normal);
	if (skin->pledit_current)
		g_free(skin->pledit_current);
	if (skin->pledit_normalbg)
		g_free(skin->pledit_normalbg);
	if (skin->pledit_selectedbg)
		g_free(skin->pledit_selectedbg);

	skin->pledit_normal = NULL;
	skin->pledit_current = NULL;
	skin->pledit_normalbg = NULL;
	skin->pledit_selectedbg = NULL;
	for (i = 0; i < 24; i++)
	{
		skin->vis_color[i][0] = skin_default_viscolor[i][0];
		skin->vis_color[i][1] = skin_default_viscolor[i][1];
		skin->vis_color[i][2] = skin_default_viscolor[i][2];
	}
}

static void skin_load_pixmaps(const char *path)
{
	gint i;

	load_skin_pixmap(&skin->main, path, "main.bmp");
	load_skin_pixmap(&skin->cbuttons, path, "cbuttons.bmp");
	load_skin_pixmap(&skin->titlebar, path, "titlebar.bmp");
	load_skin_pixmap(&skin->shufrep, path, "shufrep.bmp");
	load_skin_pixmap(&skin->text, path, "text.bmp");
	if (skin->text.current_width < 152 || skin->text.current_height < 6)
		skin_get_textcolors(skin->text.def_pixmap,
				    skin->textbg, skin->textfg);
	else
		skin_get_textcolors(skin->text.pixmap,
				    skin->textbg, skin->textfg);
	load_skin_pixmap(&skin->volume, path, "volume.bmp");
	load_skin_pixmap(&skin->balance, path, "balance.bmp");
	if (skin->balance.pixmap == NULL)
		load_skin_pixmap(&skin->balance, path, "volume.bmp");
	load_skin_pixmap(&skin->monostereo, path, "monoster.bmp");
	load_skin_pixmap(&skin->playpause, path, "playpaus.bmp");
	load_skin_pixmap(&skin->numbers, path, "nums_ex.bmp");
	if (skin->numbers.pixmap == NULL)
	{
		load_skin_pixmap(&skin->numbers, path, "numbers.bmp");
		skin_numbers_generate_dash(&skin->numbers);
	}
	load_skin_pixmap(&skin->posbar, path, "posbar.bmp");
	load_skin_pixmap(&skin->pledit, path, "pledit.bmp");
	load_skin_pixmap(&skin->eqmain, path, "eqmain.bmp");
	load_skin_pixmap(&skin->eq_ex, path, "eq_ex.bmp");
	skin->pledit_normal = load_skin_color(path, "pledit.txt", "text", "normal");
	skin->pledit_current = load_skin_color(path, "pledit.txt", "text", "current");
	skin->pledit_normalbg = load_skin_color(path, "pledit.txt", "text", "normalbg");
	skin->pledit_selectedbg = load_skin_color(path, "pledit.txt", "text", "selectedbg");
	for (i = 1; i <= XMMS_SKIN_MAX_SCALE; i++)
	{
		skin->mask_main[i] = skin_create_transparent_mask(path, "region.txt", "Normal", 275 * i, 116 * i, i);
		skin->mask_shade[i] = skin_create_transparent_mask(path, "region.txt", "WindowShade", 275 * i, 14 * i, i);
		skin->mask_eq[i] = skin_create_transparent_mask(path, "region.txt", "Equalizer", 275 * i, 116 * i, i);
		skin->mask_eq_shade[i] = skin_create_transparent_mask(path, "region.txt", "EqualizerWS", 275 * i, 14 * i, i);
	}

	load_skin_viscolor(path, "viscolor.txt");
}


static char * escape_shell_chars(const char *string)
{
	const char *special = "$`\"\\";
	const char *in = string;
	char *out, *escaped;
	int num = 0;

	while (*in != '\0')
		if (strchr(special, *in++))
			num++;

	escaped = g_malloc(strlen(string) + num + 1);

	in = string;
	out = escaped;

	while (*in != '\0')
	{
		if (strchr(special, *in))
			*out++ = '\\';
		*out++ = *in++;
	}
	*out = '\0';

	return escaped;
}

static char * skin_decompress_skin(const char* path)
{
	char *tmp = NULL, *tempdir, *unzip, *tar, *ending, *escaped;

	unzip = getenv("UNZIPCMD");
	if (!unzip)
		unzip = "unzip";
	tar = getenv("TARCMD");
	if (!tar)
		tar = "tar";

	if ((ending = strrchr(path, '.')) == NULL)
		return NULL;

	tempdir = g_strconcat(g_get_tmp_dir(), "/xmmsskin.XXXXXXXX", NULL);
	if (!mkdtemp(tempdir))
	{
		g_free(tempdir);
		g_message("Failed to create temporary directory: %s.  Unable to load skin.", strerror(errno));
		return NULL;
	}

	escaped = escape_shell_chars(path);

	if (!strcasecmp(ending, ".zip") || !strcasecmp(ending, ".wsz"))
		tmp = g_strdup_printf("%s >/dev/null -o -j \"%s\" -d %s", unzip, escaped, tempdir);
	if (!strcasecmp(ending, ".tgz") || !strcasecmp(ending, ".gz"))
		tmp = g_strdup_printf("%s >/dev/null xzf \"%s\" -C %s", tar, escaped, tempdir);
	if (!strcasecmp(ending, ".bz2"))
		tmp = g_strdup_printf("bzip2 -dc \"%s\" | %s >/dev/null xf - -C %s", escaped, tar, tempdir);
	if (!strcasecmp(ending, ".tar"))
		tmp = g_strdup_printf("%s >/dev/null xf \"%s\" -C %s", tar, escaped, tempdir);

	system(tmp);
	g_free(escaped);
	g_free(tmp);
	return tempdir;
}


static void _load_skin(const gchar * path, gboolean force)
{
	char *ending;

	if (!force)
	{
		if (skin->path && path)
			if (!strcmp(skin->path, path))
				return;
		if (!skin->path && !path)
			return;
		free_skin();
	}
	skin_current_num++;
	if (path)
	{
		skin->path = g_realloc(skin->path, strlen(path) + 1);
		strcpy(skin->path, path);

		ending = strrchr(path, '.');
		if (ending &&
		    (!strcasecmp(ending, ".zip") || !strcasecmp(ending, ".wsz") ||
		     !strcasecmp(ending, ".tgz") || !strcasecmp(ending, ".gz") ||
		     !strcasecmp(ending, ".bz2") || !strcasecmp(ending, ".tar")))
		{
			char *cpath = skin_decompress_skin(path);
			if (cpath != NULL)
			{
				skin_load_pixmaps(cpath);
				del_directory(cpath);
				g_free(cpath);
			}
		}
		else
			skin_load_pixmaps(path);
	}
	else
	{
		if (skin->path)
			g_free(skin->path);
		skin->path = NULL;
	}

	setup_skin_masks();

	skinnedwin_draw(main_sw, TRUE);
	draw_playlist_window(TRUE);
	skinnedwin_draw(equalizer_sw, TRUE);
	playlistwin_update_list();
}

void load_skin(const gchar * path)
{
	_load_skin(path, FALSE);
}

void reload_skin(void)
{
	_load_skin(skin->path, TRUE);
}

void cleanup_skins(void)
{
	free_skin();
}

static SkinPixmap *get_skin_pixmap(SkinIndex si)
{
	switch (si)
	{
		case SKIN_MAIN:
			return &skin->main;
		case SKIN_CBUTTONS:
			return &skin->cbuttons;
		case SKIN_TITLEBAR:
			return &skin->titlebar;
		case SKIN_SHUFREP:
			return &skin->shufrep;
		case SKIN_TEXT:
			return &skin->text;
		case SKIN_VOLUME:
			return &skin->volume;
		case SKIN_BALANCE:
			return &skin->balance;
		case SKIN_MONOSTEREO:
			return &skin->monostereo;
		case SKIN_PLAYPAUSE:
			return &skin->playpause;
		case SKIN_NUMBERS:
			return &skin->numbers;
		case SKIN_POSBAR:
			return &skin->posbar;
		case SKIN_PLEDIT:
			return &skin->pledit;
		case SKIN_EQMAIN:
			return &skin->eqmain;
		case SKIN_EQ_EX:
			return &skin->eq_ex;
	}
	g_error("Unable to find skin pixmap");

	return NULL;
}

cairo_surface_t *skin_get_mask(MaskIndex mi, gint scale, gboolean shaded)
{
	cairo_surface_t *ret = NULL;

	scale = CLAMP(scale, 1, XMMS_SKIN_MAX_SCALE);

	switch (mi)
	{
		case SKIN_MASK_MAIN:
			if (!shaded)
			{
				ret = skin->mask_main[scale];
				if (!ret)
					ret = skin->def_mask[scale];
			}
			else
			{
				ret = skin->mask_shade[scale];
				if (!ret)
					ret = skin->def_mask_shade[scale];
			}
			break;
		case SKIN_MASK_EQ:
			if (!shaded)
			{
				ret = skin->mask_eq[scale];
				if (!ret)
					ret = skin->def_mask[scale];
			}
			else
			{
				ret = skin->mask_eq_shade[scale];
				if (!ret)
					ret = skin->def_mask_shade[scale];
			}
			break;
	}
	return ret;
}

GdkRGBA *get_skin_color(SkinColorIndex si)
{
	GdkRGBA *ret = NULL;

	switch (si)
	{
		case SKIN_PLEDIT_NORMAL:
			ret = skin->pledit_normal;
			if (!ret)
				ret = &skin->def_pledit_normal;
			break;
		case SKIN_PLEDIT_CURRENT:
			ret = skin->pledit_current;
			if (!ret)
				ret = &skin->def_pledit_current;
			break;
		case SKIN_PLEDIT_NORMALBG:
			ret = skin->pledit_normalbg;
			if (!ret)
				ret = &skin->def_pledit_normalbg;
			break;
		case SKIN_PLEDIT_SELECTEDBG:
			ret = skin->pledit_selectedbg;
			if (!ret)
				ret = &skin->def_pledit_selectedbg;
			break;
	        case SKIN_TEXTBG:
			if (skin->text.pixmap)
				ret = skin->textbg;
			else
				ret = skin->def_textbg;
			break;
	        case SKIN_TEXTFG:
			if (skin->text.pixmap)
				ret = skin->textfg;
			else
				ret = skin->def_textfg;
			break;
	}
	return ret;
}

void get_skin_viscolor(guchar vis_color[24][3])
{
	gint i;

	for (i = 0; i < 24; i++)
	{
		vis_color[i][0] = skin->vis_color[i][0];
		vis_color[i][1] = skin->vis_color[i][1];
		vis_color[i][2] = skin->vis_color[i][2];
	}
}

int skin_get_id(void)
{
	return skin_current_num;
}

void skin_draw_pixmap(cairo_t *cr, SkinIndex si,
		      gint xsrc, gint ysrc, gint xdest, gint ydest,
		      gint width, gint height)
{
	SkinPixmap *pixmap = get_skin_pixmap(si);
	cairo_surface_t *surface;

	if (pixmap->pixmap != NULL)
	{
		if (xsrc > pixmap->current_width || ysrc > pixmap->current_height)
			return;

		surface = pixmap->pixmap;
		width = MIN(width, pixmap->current_width - xsrc);
		height = MIN(height, pixmap->current_height - ysrc);
	}
	else
		surface = pixmap->def_pixmap;

	if (!surface || width <= 0 || height <= 0)
		return;

	cairo_save(cr);
	cairo_rectangle(cr, xdest, ydest, width, height);
	cairo_clip(cr);
	cairo_set_source_surface(cr, surface, xdest - xsrc, ydest - ysrc);
	cairo_paint(cr);
	cairo_restore(cr);
}

void skin_get_eq_spline_colors(guint32 (*colors)[19])
{
	gint i;
	cairo_surface_t *surface;
	gint height;

	if (skin->eqmain.pixmap != NULL &&
	    skin->eqmain.current_width >= 116 &&
	    skin->eqmain.current_height >= 313)
		surface = skin->eqmain.pixmap;
	else
		surface = skin->eqmain.def_pixmap;

	if (!surface)
		return;
	cairo_surface_flush(surface);
	height = cairo_image_surface_get_height(surface);

	for (i = 0; i < 19 && 294 + i < height; i++)
		(*colors)[i] = skin_surface_pixel(surface, 115, 294 + i);
}
