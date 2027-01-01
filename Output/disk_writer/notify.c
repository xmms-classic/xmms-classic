#include "xmms/plugin.h"
#include "output_core.h"

extern OutputPlugin disk_op;
extern output_core *disk_writer_output_core(void);

static gboolean disk_notify_register(OutputPlugin *plugin,
				     XmmsOutputNotifyCallback callback,
				     gpointer data)
{
	output_core *core = disk_writer_output_core();

	if (plugin != &disk_op || !callback || !core)
		return FALSE;
	output_core_set_notify(core, callback, data);
	return TRUE;
}

static void disk_notify_unregister(OutputPlugin *plugin,
				   XmmsOutputNotifyCallback callback,
				   gpointer data)
{
	output_core *core = disk_writer_output_core();

	(void) callback;
	(void) data;
	if (plugin == &disk_op && core)
		output_core_set_notify(core, NULL, NULL);
}

static const XmmsOutputNotifyV1 disk_output_notify = {
	.magic = XMMS_OUTPUT_NOTIFY_V1_MAGIC,
	.version = XMMS_OUTPUT_NOTIFY_V1_VERSION,
	.struct_size = sizeof (XmmsOutputNotifyV1),
	.plugin = &disk_op,
	.register_wait = disk_notify_register,
	.unregister_wait = disk_notify_unregister,
};

const XmmsOutputNotifyV1 *get_oplugin_notify_v1(OutputPlugin *plugin)
{
	if (plugin != &disk_op)
		return NULL;
	return &disk_output_notify;
}
