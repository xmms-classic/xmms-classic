/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMMS_TEST_UI_CASE_SET_H
#define XMMS_TEST_UI_CASE_SET_H

#include <glib.h>

static inline gboolean ui_case_set_representative(void)
{
	const gchar *value = g_getenv("XMMS_UI_CASE_SET");

	return value != NULL && g_strcmp0(value, "representative") == 0;
}

static inline gint ui_case_scale_limit(void)
{
	return ui_case_set_representative() ? 1 : 3;
}

static inline const gchar *ui_case_set_name(void)
{
	return ui_case_set_representative() ? "representative" : "full";
}

#endif
