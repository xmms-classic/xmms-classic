/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_CTRLPROTO_BATCH_H
#define XMMS_CTRLPROTO_BATCH_H

#define XMMS_CTRL_CATEGORY_REQUEST_SIZE	4
#define XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE	4
#define XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE	4
#define XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE	12
#define XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE	8
#define XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE	16
#define XMMS_CTRL_CONFIG_APPLY_HEADER_SIZE	8
#define XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE	16
#define XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE	16
#define XMMS_CTRL_CONFIG_APPLY_OK		0u
#define XMMS_CTRL_CONFIG_APPLY_CONFLICT	1u

typedef struct
{
	guint32 status;
	guint32 reserved;
	guint32 key_length;
	guint32 value_length;
}
XmmsCtrlConfigApplyEntry;
#define XMMS_CTRL_PLUGIN_ENTRY_SIZE	8
#define XMMS_CTRL_PLUGIN_STATE_SIZE	8
#define XMMS_CTRL_PLUGIN_REF_SIZE	4
#define XMMS_CTRL_OUTPUT_SELECT_SIZE	4

static inline guint16 xmms_ctrl_wire_get_le16(const guint8 *p)
{
	return (guint16) p[0] | ((guint16) p[1] << 8);
}

static inline guint32 xmms_ctrl_wire_get_le32(const guint8 *p)
{
	return (guint32) p[0] | ((guint32) p[1] << 8) |
		((guint32) p[2] << 16) | ((guint32) p[3] << 24);
}

static inline void xmms_ctrl_wire_put_le16(guint8 *p, guint16 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
}

static inline void xmms_ctrl_wire_put_le32(guint8 *p, guint32 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
	p[2] = (guint8) ((value >> 16) & 0xff);
	p[3] = (guint8) ((value >> 24) & 0xff);
}

static inline void xmms_ctrl_u32_encode(guint32 value, guint8 out[4])
{
	xmms_ctrl_wire_put_le32(out, value);
}

static inline gboolean xmms_ctrl_u32_decode(const guint8 *in, gsize length,
			      guint32 *value)
{
	if (!in || !value || length != 4)
		return FALSE;
	*value = xmms_ctrl_wire_get_le32(in);
	return TRUE;
}

static inline void xmms_ctrl_category_request_encode(
	const XmmsCtrlCategoryRequest *request,
	guint8 out[XMMS_CTRL_CATEGORY_REQUEST_SIZE])
{
	xmms_ctrl_wire_put_le16(out, request->category);
	xmms_ctrl_wire_put_le16(out + 2, request->reserved);
}

static inline gboolean xmms_ctrl_category_request_decode(
	const guint8 *in, gsize length, XmmsCtrlCategoryRequest *request)
{
	if (!in || !request || length != XMMS_CTRL_CATEGORY_REQUEST_SIZE)
		return FALSE;
	request->category = xmms_ctrl_wire_get_le16(in);
	request->reserved = xmms_ctrl_wire_get_le16(in + 2);
	return TRUE;
}

static inline void xmms_ctrl_config_snapshot_header_encode(
	guint32 magic, guint32 count,
	guint8 out[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE])
{
	xmms_ctrl_wire_put_le32(out, magic);
	xmms_ctrl_wire_put_le32(out + 4, count);
}

static inline gboolean xmms_ctrl_config_snapshot_header_decode(
	const guint8 *in, gsize length, guint32 *magic, guint32 *count)
{
	if (!in || length != XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE)
		return FALSE;
	if (magic)
		*magic = xmms_ctrl_wire_get_le32(in);
	if (count)
		*count = xmms_ctrl_wire_get_le32(in + 4);
	return TRUE;
}

static inline void xmms_ctrl_config_snapshot_entry_encode(
	const XmmsCtrlConfigSnapshotEntry *entry,
	guint8 out[XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE])
{
	xmms_ctrl_wire_put_le32(out, entry->key_length);
	xmms_ctrl_wire_put_le32(out + 4, entry->value_length);
	xmms_ctrl_wire_put_le32(out + 8, entry->found);
	xmms_ctrl_wire_put_le32(out + 12, entry->reserved);
}

static inline gboolean xmms_ctrl_config_snapshot_entry_decode(
	const guint8 *in, gsize length, XmmsCtrlConfigSnapshotEntry *entry)
{
	if (!in || !entry || length != XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE)
		return FALSE;
	entry->key_length = xmms_ctrl_wire_get_le32(in);
	entry->value_length = xmms_ctrl_wire_get_le32(in + 4);
	entry->found = xmms_ctrl_wire_get_le32(in + 8);
	entry->reserved = xmms_ctrl_wire_get_le32(in + 12);
	return TRUE;
}

static inline void xmms_ctrl_config_apply_edit_encode(
	guint32 section_length, guint32 key_length,
	guint32 baseline_length, guint32 value_length,
	guint8 out[XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE])
{
	xmms_ctrl_wire_put_le32(out, section_length);
	xmms_ctrl_wire_put_le32(out + 4, key_length);
	xmms_ctrl_wire_put_le32(out + 8, baseline_length);
	xmms_ctrl_wire_put_le32(out + 12, value_length);
}

static inline gboolean xmms_ctrl_config_apply_edit_decode(
	const guint8 *in, gsize length, guint32 *section_length,
	guint32 *key_length, guint32 *baseline_length,
	guint32 *value_length)
{
	if (!in || length != XMMS_CTRL_CONFIG_APPLY_EDIT_SIZE ||
	    !section_length || !key_length || !baseline_length ||
	    !value_length)
		return FALSE;
	*section_length = xmms_ctrl_wire_get_le32(in);
	*key_length = xmms_ctrl_wire_get_le32(in + 4);
	*baseline_length = xmms_ctrl_wire_get_le32(in + 8);
	*value_length = xmms_ctrl_wire_get_le32(in + 12);
	return TRUE;
}

static inline void xmms_ctrl_config_apply_entry_encode(
	const XmmsCtrlConfigApplyEntry *entry,
	guint8 out[XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE])
{
	xmms_ctrl_wire_put_le32(out, entry->status);
	xmms_ctrl_wire_put_le32(out + 4, entry->reserved);
	xmms_ctrl_wire_put_le32(out + 8, entry->key_length);
	xmms_ctrl_wire_put_le32(out + 12, entry->value_length);
}

static inline gboolean xmms_ctrl_config_apply_entry_decode(
	const guint8 *in, gsize length, XmmsCtrlConfigApplyEntry *entry)
{
	if (!in || !entry || length != XMMS_CTRL_CONFIG_APPLY_ENTRY_SIZE)
		return FALSE;
	entry->status = xmms_ctrl_wire_get_le32(in);
	entry->reserved = xmms_ctrl_wire_get_le32(in + 4);
	entry->key_length = xmms_ctrl_wire_get_le32(in + 8);
	entry->value_length = xmms_ctrl_wire_get_le32(in + 12);
	return TRUE;
}

static inline void xmms_ctrl_plugin_identity_entry_encode(
	const XmmsCtrlPluginIdentityEntry *entry,
	guint8 out[XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE])
{
	xmms_ctrl_wire_put_le16(out, entry->index);
	xmms_ctrl_wire_put_le16(out + 2, entry->category);
	xmms_ctrl_wire_put_le16(out + 4, entry->flags);
	xmms_ctrl_wire_put_le16(out + 6, entry->identity_length);
	xmms_ctrl_wire_put_le16(out + 8, entry->description_length);
	xmms_ctrl_wire_put_le16(out + 10, entry->reserved);
}

static inline gboolean xmms_ctrl_plugin_identity_entry_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginIdentityEntry *entry)
{
	if (!in || !entry || length != XMMS_CTRL_PLUGIN_IDENTITY_ENTRY_SIZE)
		return FALSE;
	entry->index = xmms_ctrl_wire_get_le16(in);
	entry->category = xmms_ctrl_wire_get_le16(in + 2);
	entry->flags = xmms_ctrl_wire_get_le16(in + 4);
	entry->identity_length = xmms_ctrl_wire_get_le16(in + 6);
	entry->description_length = xmms_ctrl_wire_get_le16(in + 8);
	entry->reserved = xmms_ctrl_wire_get_le16(in + 10);
	return TRUE;
}

static inline void xmms_ctrl_plugin_entry_encode(
	const XmmsCtrlPluginEntry *entry,
	guint8 out[XMMS_CTRL_PLUGIN_ENTRY_SIZE])
{
	xmms_ctrl_wire_put_le16(out, entry->index);
	xmms_ctrl_wire_put_le16(out + 2, entry->category);
	xmms_ctrl_wire_put_le16(out + 4, entry->flags);
	xmms_ctrl_wire_put_le16(out + 6, entry->description_length);
}

static inline gboolean xmms_ctrl_plugin_entry_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginEntry *entry)
{
	if (!in || !entry || length != XMMS_CTRL_PLUGIN_ENTRY_SIZE)
		return FALSE;
	entry->index = xmms_ctrl_wire_get_le16(in);
	entry->category = xmms_ctrl_wire_get_le16(in + 2);
	entry->flags = xmms_ctrl_wire_get_le16(in + 4);
	entry->description_length = xmms_ctrl_wire_get_le16(in + 6);
	return TRUE;
}

static inline void xmms_ctrl_plugin_state_encode(
	const XmmsCtrlPluginState *state,
	guint8 out[XMMS_CTRL_PLUGIN_STATE_SIZE])
{
	xmms_ctrl_wire_put_le16(out, state->category);
	xmms_ctrl_wire_put_le16(out + 2, state->index);
	xmms_ctrl_wire_put_le16(out + 4, state->enabled);
	xmms_ctrl_wire_put_le16(out + 6, state->reserved);
}

static inline gboolean xmms_ctrl_plugin_state_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginState *state)
{
	if (!in || !state || length != XMMS_CTRL_PLUGIN_STATE_SIZE)
		return FALSE;
	state->category = xmms_ctrl_wire_get_le16(in);
	state->index = xmms_ctrl_wire_get_le16(in + 2);
	state->enabled = xmms_ctrl_wire_get_le16(in + 4);
	state->reserved = xmms_ctrl_wire_get_le16(in + 6);
	return TRUE;
}

static inline void xmms_ctrl_plugin_ref_encode(
	const XmmsCtrlPluginRef *ref,
	guint8 out[XMMS_CTRL_PLUGIN_REF_SIZE])
{
	xmms_ctrl_wire_put_le16(out, ref->category);
	xmms_ctrl_wire_put_le16(out + 2, ref->index);
}

static inline gboolean xmms_ctrl_plugin_ref_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginRef *ref)
{
	if (!in || !ref || length != XMMS_CTRL_PLUGIN_REF_SIZE)
		return FALSE;
	ref->category = xmms_ctrl_wire_get_le16(in);
	ref->index = xmms_ctrl_wire_get_le16(in + 2);
	return TRUE;
}

static inline void xmms_ctrl_output_select_encode(
	const XmmsCtrlOutputSelect *select,
	guint8 out[XMMS_CTRL_OUTPUT_SELECT_SIZE])
{
	xmms_ctrl_wire_put_le16(out, select->index);
	xmms_ctrl_wire_put_le16(out + 2, select->reserved);
}

static inline gboolean xmms_ctrl_output_select_decode(
	const guint8 *in, gsize length, XmmsCtrlOutputSelect *select)
{
	if (!in || !select || length != XMMS_CTRL_OUTPUT_SELECT_SIZE)
		return FALSE;
	select->index = xmms_ctrl_wire_get_le16(in);
	select->reserved = xmms_ctrl_wire_get_le16(in + 2);
	return TRUE;
}

static inline void xmms_ctrl_plugin_identity_state_encode(
	const XmmsCtrlPluginIdentityState *state,
	guint8 out[XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE])
{
	xmms_ctrl_wire_put_le16(out, state->category);
	xmms_ctrl_wire_put_le16(out + 2, state->enabled);
}

static inline gboolean xmms_ctrl_plugin_identity_state_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginIdentityState *state)
{
	if (!in || !state ||
	    length != XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE)
		return FALSE;
	state->category = xmms_ctrl_wire_get_le16(in);
	state->enabled = xmms_ctrl_wire_get_le16(in + 2);
	return TRUE;
}

static inline void xmms_ctrl_plugin_identity_ref_encode(
	const XmmsCtrlPluginIdentityRef *ref,
	guint8 out[XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE])
{
	xmms_ctrl_wire_put_le16(out, ref->category);
	xmms_ctrl_wire_put_le16(out + 2, ref->reserved);
}

static inline gboolean xmms_ctrl_plugin_identity_ref_decode(
	const guint8 *in, gsize length, XmmsCtrlPluginIdentityRef *ref)
{
	if (!in || !ref || length != XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE)
		return FALSE;
	ref->category = xmms_ctrl_wire_get_le16(in);
	ref->reserved = xmms_ctrl_wire_get_le16(in + 2);
	return TRUE;
}

#endif
