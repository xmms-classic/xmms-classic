#ifndef TEST_CTRLSERVER_SUPPORT_H
#define TEST_CTRLSERVER_SUPPORT_H

#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../libxmms/ctrlproto.h"
#include "../xmms/control_server.h"

typedef struct
{
	GPtrArray *plugins;
	guint16 last_category;
	gchar *enabled_section;
	gchar *enabled_key;
	gchar *stored_value;
	gboolean set_called;
	guint16 set_category;
	gchar *set_identity;
	gboolean set_enabled;
	gboolean refuse_config_set;
	gboolean refuse_config_apply;
	gboolean conflict_config_apply;
	gboolean config_apply_called;
	guint apply_count;
	gchar *apply_section;
	gchar *apply_key;
	gchar *apply_baseline;
	gchar *apply_value;
	gboolean refuse_set_enabled;
	gboolean configure_called;
	gboolean about_called;
	gchar *configure_identity;
	gchar *about_identity;
	gchar *output_identity;
	gboolean select_called;
	XmmsCtrlVisRequest vis_request;
	XmmsCtrlVisFrame vis_frame;
	gboolean vis_valid;
}
FakeBackend;

static inline gboolean fake_set_plugin_enabled(gpointer user_data,
					       guint16 category,
					       const gchar *identity,
					       gboolean enabled)
{
	FakeBackend *fake = user_data;

	fake->set_called = TRUE;
	fake->set_category = category;
	g_free(fake->set_identity);
	fake->set_identity = g_strdup(identity);
	fake->set_enabled = enabled;
	return !fake->refuse_set_enabled;
}

static inline gboolean fake_plugin_configure(gpointer user_data,
					     guint16 category,
					     const gchar *identity)
{
	FakeBackend *fake = user_data;

	fake->configure_called = TRUE;
	fake->set_category = category;
	g_free(fake->configure_identity);
	fake->configure_identity = g_strdup(identity);
	return TRUE;
}

static inline gboolean fake_plugin_about(gpointer user_data, guint16 category,
					 const gchar *identity)
{
	FakeBackend *fake = user_data;

	fake->about_called = TRUE;
	fake->set_category = category;
	g_free(fake->about_identity);
	fake->about_identity = g_strdup(identity);
	return TRUE;
}

static inline gboolean fake_select_output(gpointer user_data,
					  const gchar *identity)
{
	FakeBackend *fake = user_data;

	fake->select_called = TRUE;
	g_free(fake->output_identity);
	fake->output_identity = g_strdup(identity);
	return TRUE;
}

static inline gboolean fake_config_get(gpointer user_data,
				       const gchar *section,
				       const gchar *key, gchar **value)
{
	FakeBackend *fake = user_data;

	g_free(fake->enabled_section);
	g_free(fake->enabled_key);
	fake->enabled_section = g_strdup(section);
	fake->enabled_key = g_strdup(key);
	if (!fake->stored_value)
		return FALSE;
	*value = g_strdup(fake->stored_value);
	return TRUE;
}

static inline gboolean fake_config_set(gpointer user_data,
				       const gchar *section,
				       const gchar *key,
				       const gchar *value)
{
	FakeBackend *fake = user_data;

	fake->set_called = TRUE;
	g_free(fake->enabled_section);
	g_free(fake->enabled_key);
	g_free(fake->stored_value);
	fake->enabled_section = g_strdup(section);
	fake->enabled_key = g_strdup(key);
	fake->stored_value = g_strdup(value);
	return !fake->refuse_config_set;
}

static inline gboolean fake_config_apply(gpointer user_data,
					 const XmmsCtrlConfigEdit *edits,
					 guint n_edits, guint8 *statuses)
{
	FakeBackend *fake = user_data;
	guint i;

	(void) statuses;
	fake->config_apply_called = TRUE;
	fake->apply_count = n_edits;
	if (n_edits > 0)
	{
		const XmmsCtrlConfigEdit *edit = &edits[n_edits - 1];

		g_free(fake->apply_section);
		g_free(fake->apply_key);
		g_free(fake->apply_baseline);
		g_free(fake->apply_value);
		fake->apply_section = g_strdup(edit->section);
		fake->apply_key = g_strdup(edit->key);
		fake->apply_baseline = g_strdup(edit->baseline);
		fake->apply_value = g_strdup(edit->value);
	}
	if (fake->refuse_config_apply)
		return FALSE;
	for (i = 0; i < n_edits; i++)
		statuses[i] = (fake->conflict_config_apply && i == 0) ?
			XMMS_CTRL_CONFIG_APPLY_CONFLICT :
			XMMS_CTRL_CONFIG_APPLY_OK;
	if (!fake->conflict_config_apply && n_edits > 0)
	{
		g_free(fake->stored_value);
		fake->stored_value = g_strdup(edits[n_edits - 1].value);
	}
	return TRUE;
}

static inline gboolean fake_vis_frame(gpointer user_data,
				      const XmmsCtrlVisRequest *request,
				      XmmsCtrlVisFrame *frame)
{
	FakeBackend *fake = user_data;
	guint16 wants = frame->wants;
	guint16 pcm_channels = frame->pcm_channels;
	guint16 freq_channels = frame->freq_channels;

	fake->vis_request = *request;
	*frame = fake->vis_frame;
	frame->wants = wants;
	frame->pcm_channels = pcm_channels;
	frame->freq_channels = freq_channels;
	return fake->vis_valid;
}

static inline GPtrArray *fake_list_plugins(gpointer user_data,
					   guint16 category)
{
	FakeBackend *fake = user_data;

	fake->last_category = category;
	if (!fake->plugins)
		fake->plugins = g_ptr_array_new_with_free_func(
			xmms_ctrl_plugin_info_free);
	return g_ptr_array_ref(fake->plugins);
}

static inline XmmsCtrlPluginInfo *fake_add_plugin(FakeBackend *fake,
						  guint16 index,
						  guint16 category,
						  guint16 flags,
						  const gchar *identity,
						  const gchar *description)
{
	XmmsCtrlPluginInfo *info;

	if (!fake->plugins)
		fake->plugins = g_ptr_array_new_with_free_func(
			xmms_ctrl_plugin_info_free);
	info = xmms_ctrl_plugin_info_new(index, category, flags, identity,
					 description);
	g_ptr_array_add(fake->plugins, info);
	return info;
}

static inline XmmsCtrlBackend fake_backend(FakeBackend *fake)
{
	XmmsCtrlBackend backend = {
		.user_data = fake,
		.list_plugins = fake_list_plugins,
		.set_plugin_enabled = fake_set_plugin_enabled,
		.plugin_configure = fake_plugin_configure,
		.plugin_about = fake_plugin_about,
		.select_output = fake_select_output,
		.config_get = fake_config_get,
		.config_set = fake_config_set,
		.config_apply = fake_config_apply,
		.vis_frame = fake_vis_frame,
	};

	return backend;
}

static inline void open_pair(int sv[2])
{
	gint rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);

	g_assert_cmpint(rc, ==, 0);
}

static inline void close_pair(int sv[2])
{
	close(sv[0]);
	close(sv[1]);
}

static inline void send_request(int fd, guint16 command, const void *data,
				guint32 length)
{
	g_assert_true(xmms_ctrl_send_request(fd, command, data, length));
}

static inline void recv_reply(int fd, ServerPktHeader *hdr, gpointer *data)
{
	g_assert_true(xmms_ctrl_recv_reply(fd, hdr, data));
}

#endif
