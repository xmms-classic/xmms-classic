#include "prefs_client_private.h"

static GByteArray *identity_state_payload(guint16 category,
					  const gchar *identity,
					  gboolean enabled)
{
	GByteArray *payload = g_byte_array_new();
	XmmsCtrlPluginIdentityState state = { category, enabled ? 1 : 0 };
	guint8 encoded[XMMS_CTRL_PLUGIN_IDENTITY_STATE_SIZE];

	xmms_ctrl_plugin_identity_state_encode(&state, encoded);
	g_byte_array_append(payload, encoded, sizeof (encoded));
	prefs_client_append_string(payload, identity ? identity : "");
	return payload;
}

static GByteArray *identity_ref_payload(guint16 category,
					const gchar *identity)
{
	GByteArray *payload = g_byte_array_new();
	XmmsCtrlPluginIdentityRef ref = { category, 0 };
	guint8 encoded[XMMS_CTRL_PLUGIN_IDENTITY_REF_SIZE];

	xmms_ctrl_plugin_identity_ref_encode(&ref, encoded);
	g_byte_array_append(payload, encoded, sizeof (encoded));
	prefs_client_append_string(payload, identity ? identity : "");
	return payload;
}

static GByteArray *output_identity_payload(const gchar *identity)
{
	GByteArray *payload = g_byte_array_new();

	prefs_client_append_string(payload, identity ? identity : "");
	return payload;
}

gboolean prefs_client_set_plugin_enabled_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity,
	gboolean enabled)
{
	GByteArray *payload = identity_state_payload(category, identity, enabled);
	gboolean ok = prefs_client_send_status(client, CMD_PLUGIN_SET_ENABLED_IDENTITY,
				  payload->data, payload->len);

	g_byte_array_free(payload, TRUE);
	return ok;
}

void prefs_client_set_plugin_enabled_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	gboolean enabled, GCancellable *cancellable,
	PrefsClientActionFunc callback, gpointer data)
{
	GByteArray *payload = identity_state_payload(category, identity, enabled);

	prefs_client_action_async(client, CMD_PLUGIN_SET_ENABLED_IDENTITY,
				  payload->data, payload->len, cancellable,
				  callback, data, PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
	g_byte_array_free(payload, TRUE);
}

gboolean prefs_client_plugin_configure_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity)
{
	GByteArray *payload = identity_ref_payload(category, identity);
	gboolean ok = prefs_client_send_status(client, CMD_PLUGIN_CONFIGURE_IDENTITY,
				  payload->data, payload->len);

	g_byte_array_free(payload, TRUE);
	return ok;
}

void prefs_client_plugin_configure_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data)
{
	GByteArray *payload = identity_ref_payload(category, identity);

	prefs_client_action_async(client, CMD_PLUGIN_CONFIGURE_IDENTITY,
				  payload->data, payload->len, cancellable,
				  callback, data, PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
	g_byte_array_free(payload, TRUE);
}

gboolean prefs_client_plugin_about_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity)
{
	GByteArray *payload = identity_ref_payload(category, identity);
	gboolean ok = prefs_client_send_status(client, CMD_PLUGIN_ABOUT_IDENTITY,
				  payload->data, payload->len);

	g_byte_array_free(payload, TRUE);
	return ok;
}

void prefs_client_plugin_about_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data)
{
	GByteArray *payload = identity_ref_payload(category, identity);

	prefs_client_action_async(client, CMD_PLUGIN_ABOUT_IDENTITY,
				  payload->data, payload->len, cancellable,
				  callback, data, PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
	g_byte_array_free(payload, TRUE);
}

gboolean prefs_client_select_output_by_identity(PrefsClient *client,
						const gchar *identity)
{
	GByteArray *payload = output_identity_payload(identity);
	gboolean ok = prefs_client_send_status(client, CMD_OUTPUT_SELECT_IDENTITY,
				  payload->data, payload->len);

	g_byte_array_free(payload, TRUE);
	return ok;
}

void prefs_client_select_output_by_identity_async(
	PrefsClient *client, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data)
{
	GByteArray *payload = output_identity_payload(identity);

	prefs_client_action_async(client, CMD_OUTPUT_SELECT_IDENTITY,
				  payload->data, payload->len, cancellable,
				  callback, data, PREFS_CLIENT_ERROR_REJECTED,
				  NULL, NULL, NULL);
	g_byte_array_free(payload, TRUE);
}
