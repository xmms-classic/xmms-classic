/*  XMMS - Cross-platform multimedia player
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
#include <math.h>

#include "i18n.h"
#include "eq_state.h"
#include "eq_display.h"

const gdouble eq_display_nominal_hz[EQ_DISPLAY_BANDS] = {
	31.25, 62.5, 125.0, 250.0, 500.0,
	1000.0, 2000.0, 4000.0, 8000.0, 16000.0
};

static const gchar *const nominal_labels[EQ_DISPLAY_BANDS] = {
	N_("31.25HZ"), N_("62.5HZ"), N_("125HZ"), N_("250HZ"),
	N_("500HZ"), N_("1KHZ"), N_("2KHZ"), N_("4KHZ"),
	N_("8KHZ"), N_("16KHZ")
};

void eq_display_format_frequency(gdouble hz, gchar * buf, gsize size)
{
	if (!isfinite(hz) || hz <= 0.0)
	{
		if (size > 0)
			buf[0] = '\0';
		return;
	}
	if (hz >= 1000.0)
		g_snprintf(buf, size, "%.4gKHZ", hz / 1000.0);
	else
		g_snprintf(buf, size, "%.4gHZ", hz);
}

gchar *eq_display_feedback(gint band, gfloat db, const InputEqInfo * info)
{
	const gchar *label;
	gchar frequency[32];

	if (band == EQ_STATE_PREAMP)
		label = _("PREAMP");
	else if (band < 0 || band >= EQ_DISPLAY_BANDS)
		label = "";
	else if (info && info->playing && info->available && info->native &&
		 info->has_frequencies &&
		 isfinite(info->frequencies[band]) &&
		 info->frequencies[band] > 0.0)
	{
		eq_display_format_frequency(info->frequencies[band],
					    frequency, sizeof (frequency));
		label = frequency;
	}
	else
		label = _(nominal_labels[band]);

	if (info && info->playing && !info->available)
		return g_strdup_printf(_("EQ UNAVAILABLE: %s: %+.1f DB"),
				       label, (double) db);
	return g_strdup_printf(_("EQ: %s: %+.1f DB"), label, (double) db);
}
