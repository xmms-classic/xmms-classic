#include <stdio.h>
#include <stdlib.h>

int fixture_no_entry_symbol = 1;

__attribute__((destructor))
static void fixture_no_entry_unloaded(void)
{
	const char *marker = getenv("XMMS_PLUGIN_LIFECYCLE_MARKER");
	FILE *file;

	if (!marker)
		return;
	file = fopen(marker, "a");
	if (!file)
		return;
	fputs("no-entry\n", file);
	fclose(file);
}
