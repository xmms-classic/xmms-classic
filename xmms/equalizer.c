/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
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
#include "xmms.h"
#include "mainwin_menu.h"

#include "eq_presets.h"
#include "eq_presets_ui.h"
#include "equalizer_internal.h"

GtkWidget *equalizerwin;
SkinnedWindow *equalizer_sw;
extern TButton *mainwin_eq;

cairo_surface_t *equalizerwin_bg;

GList *equalizerwin_wlist = NULL;

static EqPresetStore *equalizer_presets = NULL;

static void equalizerwin_capture_db(gfloat * preamp,
				    gfloat bands[EQP_BANDS])
{
	equalizerwin_get_values(preamp, bands);
}

static void equalizerwin_apply_db(gfloat preamp,
				  const gfloat bands[EQP_BANDS])
{
	equalizerwin_set_values(preamp, bands);
}

void equalizerwin_shade_toggle(void)
{
	equalizerwin_set_shade(!cfg.equalizer_shaded);
}

void equalizerwin_set_shade(gboolean shaded)
{
	skinnedwin_set_shade(equalizer_sw, shaded);
	mainwin_menu_set_checked("opt-eq-shade", shaded);
}

static gint eq_skin_width(void)
{
	return 275;
}

static gint eq_skin_height(void)
{
	return 116;
}

static gint eq_scale(void)
{
	return EQUALIZER_SCALE + 1;
}

static void eq_shown(SkinnedWindow * sw)
{
	(void) sw;

	tbutton_set_toggled(mainwin_eq, TRUE);
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(equalizerwin);
}

static void eq_apply_scale(SkinnedWindow * sw)
{
	skinnedwin_resize_scale(sw, cfg.doublesize);
}

static void eq_hidden(SkinnedWindow * sw)
{
	(void) sw;

	tbutton_set_toggled(mainwin_eq, FALSE);
}

int equalizerwin_delete(GtkWidget * w, gpointer data)
{
	(void) w;
	(void) data;

	equalizerwin_show(FALSE);
	return TRUE;
}

static void eq_connect_events(SkinnedWindow * sw, GtkWidget * window,
			      GtkWidget * area)
{
	EqPresetUi ui;

	(void) sw;

	equalizerwin = window;
	hint_set_skip_winlist(window);

	ui.store = equalizer_presets;
	ui.anchor = area;
	ui.parent = GTK_WINDOW(window);
	ui.apply = equalizerwin_apply_db;
	ui.capture = equalizerwin_capture_db;
	eqpresets_ui_attach(&ui);

	widget_connect_close(window, equalizerwin_delete, NULL);
	widget_connect_click_full(window, equalizerwin_press, equalizerwin_release,
				  dock_move_cancel, NULL);
	widget_connect_motion(window, equalizerwin_motion, NULL);
	widget_connect_scroll(window, equalizerwin_scroll_event, NULL);
	widget_connect_focus(window, equalizerwin_focus_in,
			     equalizerwin_focus_out, NULL);
	mainwin_install_accelerators(window);
	widget_connect_key(window, equalizerwin_keypress, NULL);
}

static const SkinnedWindowSpec equalizer_spec = {
	.title = "XMMS Equalizer",
	.xclass = "XMMS_Equalizer",
	.role = SKINNED_ROLE_EQUALIZER,
	.resizable = FALSE,
	.mask = SKINNED_MASK_EQ,
	.shade_height = 14,
	.skin_width = eq_skin_width,
	.skin_height = eq_skin_height,
	.scale = eq_scale,
	.shaded = &cfg.equalizer_shaded,
	.visible = &cfg.equalizer_visible,
	.pos_x = &cfg.equalizer_display_x,
	.pos_y = &cfg.equalizer_display_y,
	.surface = &equalizerwin_bg,
	.widgets = &equalizerwin_wlist,
	.paint_bg = eq_paint_bg,
	.apply_shade = eq_apply_shade,
	.apply_scale = eq_apply_scale,
	.shown = eq_shown,
	.hidden = eq_hidden,
	.connect_events = eq_connect_events
};

void equalizerwin_create(void)
{
	equalizer_presets = eqp_store_new();
	eqp_store_load(equalizer_presets);

	equalizer_sw = skinnedwin_create(&equalizer_spec);
	equalizerwin_create_widgets();
}

void equalizerwin_recreate(void)
{
	skinnedwin_recreate(equalizer_sw);
}

void equalizerwin_show(gboolean show)
{
	skinnedwin_show(equalizer_sw, show);
	mainwin_menu_set_checked("gen-show-eq", show);
}

void equalizerwin_load_auto_preset(gchar * filename)
{
	gfloat preamp, bands[EQP_BANDS];

	if (!cfg.equalizer_autoload)
		return;

	g_return_if_fail(filename != NULL);

	equalizerwin_capture_db(&preamp, bands);
	if (eqp_store_load_auto(equalizer_presets, filename,
				cfg.eqpreset_extension, cfg.eqpreset_default_file,
				&preamp, bands))
		equalizerwin_apply_db(preamp, bands);
}

void equalizerwin_flush_presets(void)
{
	if (equalizer_presets && !eqp_store_flush(equalizer_presets))
		g_warning("Failed to save equalizer preset stores");
}

void equalizerwin_shutdown_begin(void)
{
	if (equalizer_presets)
		eqp_store_shutdown_begin(equalizer_presets);
}

gboolean equalizerwin_shutdown_pending(void)
{
	return equalizer_presets ?
		eqp_store_shutdown_pending(equalizer_presets) : FALSE;
}

gchar *equalizerwin_shutdown_error(void)
{
	return equalizer_presets ?
		eqp_store_shutdown_error(equalizer_presets) : NULL;
}

void equalizerwin_shutdown_retry(void)
{
	if (equalizer_presets)
		eqp_store_shutdown_retry(equalizer_presets);
}
