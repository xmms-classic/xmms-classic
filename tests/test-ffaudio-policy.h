#ifndef XMMS_TEST_FFAUDIO_POLICY_H
#define XMMS_TEST_FFAUDIO_POLICY_H

#include "Input/ffaudio/policy.h"
#include "test-ffaudio-fixture.h"

typedef enum
{
	POLICY_CLEAN = 1 << 0,
	POLICY_SEEK = 1 << 1,
	POLICY_METADATA = 1 << 2,
	POLICY_VARIATION = 1 << 3,
	POLICY_REJECTION = 1 << 4
} PolicyCase;

#define POLICY_ALL_CASES (POLICY_CLEAN | POLICY_SEEK | POLICY_METADATA | \
			  POLICY_VARIATION | POLICY_REJECTION)

typedef struct
{
	const char *codec;
	const char *demuxer;
	enum AVCodecID codec_id;
	guint cases;
	const char *limits;
	int max_channels;
	guint frame_slack;
	guint duration_slack_ms;
	gboolean header_duration;
	guint channels;
	gboolean untagged;
	gboolean trailing_loses_tags;
	gboolean variation_bounded;
	guint seek_slack_frames;
	guint seek_position_slack_ms;
	guint seek_ms;
	int seek_tolerance;
	gboolean stereo_checked;
} ExpectedFormat;

typedef struct
{
	const char *demuxer;
	const guint8 *header;
	const guint8 *header_mask;
	gsize header_size;
	gint64 probe_limit;
	gboolean bounded;
	gboolean header_duration;
	FfAudioContainerCheck check;
} ExpectedContainer;

extern const ExpectedFormat ffaudio_policy_expected_formats[];
extern const guint ffaudio_policy_expected_format_count;
extern const ExpectedContainer ffaudio_policy_expected_containers[];
extern const guint ffaudio_policy_expected_container_count;

const ExpectedFormat *ffaudio_policy_find_expected(
	const ExpectedFormat *formats, guint count, const char *demuxer,
	enum AVCodecID codec);
const ExpectedContainer *ffaudio_policy_find_container(const char *demuxer);
const FfAudioFixtureFormat *ffaudio_policy_find_fixture(
	const ExpectedFormat *expected);
gchar *ffaudio_policy_case_path(const ExpectedFormat *expected,
				const char *name);
void ffaudio_policy_register_coverage_tests(void);
gboolean ffaudio_policy_bounded_late_error(const ExpectedFormat *expected,
					   int error, gsize decoded,
					   gsize reference);

#endif
