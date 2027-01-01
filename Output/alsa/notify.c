#include "alsa.h"
#include "output_core.h"

extern OutputPlugin alsa_op;

static gboolean alsa_notify_register(OutputPlugin *plugin,
				     XmmsOutputNotifyCallback callback,
				     gpointer data)
{
	output_core *core = alsa_output_core();

	if (plugin != &alsa_op || !callback || !core)
		return FALSE;
	output_core_set_notify(core, callback, data);
	return TRUE;
}

static void alsa_notify_unregister(OutputPlugin *plugin,
				   XmmsOutputNotifyCallback callback,
				   gpointer data)
{
	output_core *core = alsa_output_core();

	(void) callback;
	(void) data;
	if (plugin == &alsa_op && core)
		output_core_set_notify(core, NULL, NULL);
}

static const XmmsOutputNotifyV1 alsa_output_notify = {
	.magic = XMMS_OUTPUT_NOTIFY_V1_MAGIC,
	.version = XMMS_OUTPUT_NOTIFY_V1_VERSION,
	.struct_size = sizeof (XmmsOutputNotifyV1),
	.plugin = &alsa_op,
	.register_wait = alsa_notify_register,
	.unregister_wait = alsa_notify_unregister,
};

const XmmsOutputNotifyV1 *get_oplugin_notify_v1(OutputPlugin *plugin)
{
	if (plugin != &alsa_op)
		return NULL;
	return &alsa_output_notify;
}
