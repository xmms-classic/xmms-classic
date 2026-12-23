#ifndef XMMS_TEST_AAC_FIXTURE_H
#define XMMS_TEST_AAC_FIXTURE_H

#include "audio-fixture.h"
#include "input-harness.h"

extern const char *const aac_fixture_tags;

gchar *aac_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
			       guint channels, AudioFixtureFormat format,
			       const char *name, const char *extra,
			       GError **error);
void aac_fixture_reject(InputPlugin *plugin, char *path);
void aac_register_edit_tests(void);

#endif
