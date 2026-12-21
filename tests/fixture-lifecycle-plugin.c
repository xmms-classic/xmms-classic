#include <stdio.h>
#include <stdlib.h>

#include "../xmms/plugin.h"

__attribute__((destructor))
static void fixture_lifecycle_unloaded(void)
{
	const char *marker = getenv("XMMS_PLUGIN_LIFECYCLE_MARKER");
	FILE *file;

	if (!marker)
		return;
	file = fopen(marker, "a");
	if (!file)
		return;
	fputs("lifecycle\n", file);
	fclose(file);
}

InputPlugin *get_iplugin_info(void)
{
	static InputPlugin plugin;

	plugin.description = "lifecycle fixture input";
	return &plugin;
}
