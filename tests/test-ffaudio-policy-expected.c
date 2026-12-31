#include <string.h>
#include "test-ffaudio-policy.h"

static const guint8 expected_wav_header[12] = {
	'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'
};
static const guint8 expected_wav_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff
};
static const guint8 expected_flac_header[12] = {
	'f', 'L', 'a', 'C', 0, 0, 0, 34, 0, 0, 0, 0
};
static const guint8 expected_flac_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0x7f, 0xff, 0xff, 0xff, 0, 0, 0, 0
};
static const guint8 expected_mp3_frame_mask[2] = { 0xff, 0xe6 };
static const guint8 expected_mp3_frame_header1[2] = { 0xff, 0xe2 };
static const guint8 expected_mp3_frame_header2[2] = { 0xff, 0xe4 };
static const guint8 expected_mp3_frame_header3[2] = { 0xff, 0xe6 };
static const guint8 expected_id3_header[3] = { 'I', 'D', '3' };
static const guint8 expected_id3_mask[3] = { 0xff, 0xff, 0xff };
static const guint8 expected_adts_header[2] = { 0xff, 0xf0 };
static const guint8 expected_adts_mask[2] = { 0xff, 0xf6 };
static const guint8 expected_ogg_header[5] = { 'O', 'g', 'g', 'S', 0 };
static const guint8 expected_ogg_mask[5] = { 0xff, 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mp4_mask[12] = { 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mp4_iso_mask[12] = { 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf0 };
static const guint8 expected_mp4_m4a[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'A', ' ' };
static const guint8 expected_mp4_m4b[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'B', ' ' };
static const guint8 expected_mp4_m4v[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'V', ' ' };
static const guint8 expected_mp4_mp41[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '1' };
static const guint8 expected_mp4_mp42[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '2' };
static const guint8 expected_mp4_isom[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm' };
static const guint8 expected_mp4_dash[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'd', 'a', 's', 'h' };
static const guint8 expected_mp4_iso[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', '0' };
static const guint8 expected_aiff_header[12] = { 'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'F' };
static const guint8 expected_aifc_header[12] = { 'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'C' };
static const guint8 expected_form_mask[12] = { 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_wvpk[4] = { 'w', 'v', 'p', 'k' };
static const guint8 expected_wv_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mpc7[4] = { 'M', 'P', '+', 0x07 };
static const guint8 expected_mpc71[4] = { 'M', 'P', '+', 0x17 };
static const guint8 expected_mpc_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mpc8[4] = { 'M', 'P', 'C', 'K' };
static const guint8 expected_ac3_sync[2] = { 0x0b, 0x77 };
static const guint8 expected_ac3_mask[2] = { 0xff, 0xff };
static const guint8 expected_ape_header[4] = { 'M', 'A', 'C', ' ' };
static const guint8 expected_ape_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_asf_header[16] = {
	0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
	0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
};
static const guint8 expected_asf_mask[16] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

const ExpectedContainer ffaudio_policy_expected_containers[] = {
	{
		.demuxer = "wav", .header = expected_wav_header,
		.header_mask = expected_wav_mask, .header_size = 12,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "flac", .header = expected_flac_header,
		.header_mask = expected_flac_mask, .header_size = 12,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header1,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header2,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header3,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "aac", .header = expected_adts_header,
		.header_mask = expected_adts_mask, .header_size = 2,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = FALSE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "aac", .header = expected_id3_header,
		.header_mask = expected_id3_mask, .header_size = 3,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = FALSE, .check = FFAUDIO_CHECK_ID3_ADTS,
	},
	{
		.demuxer = "mp3", .header = expected_id3_header,
		.header_mask = expected_id3_mask, .header_size = 3,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "ogg", .header = expected_ogg_header,
		.header_mask = expected_ogg_mask, .header_size = 5,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{ .demuxer = "aiff", .header = expected_aiff_header, .header_mask = expected_form_mask, .header_size = 12, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "aiff", .header = expected_aifc_header, .header_mask = expected_form_mask, .header_size = 12, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "wv", .header = expected_wvpk, .header_mask = expected_wv_mask, .header_size = 4, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "mpc", .header = expected_mpc7, .header_mask = expected_mpc_mask, .header_size = 4, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "mpc", .header = expected_mpc71, .header_mask = expected_mpc_mask, .header_size = 4, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "mpc8", .header = expected_mpc8, .header_mask = expected_mpc_mask, .header_size = 4, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_NONE },
	{ .demuxer = "ac3", .header = expected_ac3_sync, .header_mask = expected_ac3_mask, .header_size = 2, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = FALSE, .check = FFAUDIO_CHECK_AC3 },
	{ .demuxer = "eac3", .header = expected_ac3_sync, .header_mask = expected_ac3_mask, .header_size = 2, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = FALSE, .check = FFAUDIO_CHECK_EAC3 },
	{ .demuxer = "asf", .header = expected_asf_header, .header_mask = expected_asf_mask, .header_size = 16, .probe_limit = 4 * 1024 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_ASF },
	{ .demuxer = "mov", .header = expected_mp4_m4a, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_m4b, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_m4v, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_mp41, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_mp42, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_isom, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_dash, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_iso, .header_mask = expected_mp4_iso_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "ape", .header = expected_ape_header, .header_mask = expected_ape_mask, .header_size = 4, .probe_limit = 256 * 1024, .bounded = TRUE, .header_duration = TRUE, .check = FFAUDIO_CHECK_APE },
};
const guint ffaudio_policy_expected_container_count =
	G_N_ELEMENTS(ffaudio_policy_expected_containers);

const ExpectedFormat ffaudio_policy_expected_formats[] = {
	{ .codec = "pcm_u8", .demuxer = "wav", .codec_id = AV_CODEC_ID_PCM_U8,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s16le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S16LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s24le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S24LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s32le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S32LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_f32le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_F32LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_f64le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_F64LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_alaw", .demuxer = "wav", .codec_id = AV_CODEC_ID_PCM_ALAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_mulaw", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_MULAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "flac", .demuxer = "flac", .codec_id = AV_CODEC_ID_FLAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE,
	  .limits = "native FLAC, 48 kHz verified; S16 exactness, 24-bit "
		    "rounding, seek, tags" },
	{ .codec = "mp3", .demuxer = "mp3", .codec_id = AV_CODEC_ID_MP3,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 50,
	  .limits = "MPEG-1 Layer III via libmp3lame, 48 kHz verified; CBR "
		    "and VBR (Xing) with gapless priming and padding trimmed; "
		    "FFmpeg 6.1 reports duration up to one frame over while "
		    "8.x is exact; mono and stereo; float PCM kept unquantized "
		    "until the output stage" },
	{ .codec = "vorbis", .demuxer = "ogg", .codec_id = AV_CODEC_ID_VORBIS,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .limits = "Ogg Vorbis via libvorbis, 48 kHz verified; mono and "
		    "stereo; S16 decode path with ReplayGain applied once "
		    "before EQ; decoded length runs up to 256 samples short "
		    "of the source because FFmpeg's Vorbis decoder drops "
		    "the final block before the last granule; Ogg FLAC "
		    "shares the container signature and stays rejected" },
	{ .codec = "opus", .demuxer = "ogg", .codec_id = AV_CODEC_ID_OPUS,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "Ogg Opus via libopus in .opus, .ogg and .oga, 48 kHz "
		    "output; mono and stereo; pre-skip and end trim yield "
		    "exact source sample counts; reported duration subtracts "
		    "the container pre-skip; OpusHead output gain and "
		    "ReplayGain fields each apply once before EQ; chained "
		    "streams concatenate; unknown duration stays unknown; "
		    "Ogg FLAC and multichannel rejected" },
	{ .codec = "aac", .demuxer = "mov", .codec_id = AV_CODEC_ID_AAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .limits = "MP4-family ftyp brands M4A/M4B/M4V/mp41/mp42/isom/"
		    "dash/isoN; AAC via FFmpeg encoder at 48 kHz, mono and "
		    "stereo; edit list trims priming and stream duration "
		    "trims trailing padding; MOV brand, DRM/enca/pssh/senc, "
		    "video-only and multichannel rejected" },
	{ .codec = "alac", .demuxer = "mov", .codec_id = AV_CODEC_ID_ALAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE,
	  .limits = "ALAC in MP4-family containers via FFmpeg encoder, "
		    "48 kHz, mono and stereo; exact lossless sample count; "
		    "MOV brand, DRM and multichannel rejected" },
	{ .codec = "aac", .demuxer = "aac", .codec_id = AV_CODEC_ID_AAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = FALSE,
	  .frame_slack = 2048,
	  .limits = "ADTS AAC with optional ID3v2 tag, via FFmpeg encoder "
		    "at 48 kHz, mono and stereo; no container duration or "
		    "bitrate, so both stay unknown; decoded length includes "
		    "encoder priming and padding beyond the source frames; "
		    "seek works within a frame" },
	{ .codec = "pcm_s8", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_S8,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF signed 8-bit big-endian PCM via FFmpeg aiff "
		    "encoder, 48 kHz mono and stereo; FORM/AIFF and AIFC "
		    "signatures; ID3 chunk supplies full tags; duration "
		    "from COMM; stereo ordering checked with left tone and "
		    "right silence" },
	{ .codec = "pcm_s16be", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_S16BE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF signed 16-bit big-endian PCM via FFmpeg aiff "
		    "encoder, 48 kHz mono and stereo; FORM/AIFF and AIFC "
		    "signatures; ID3 chunk supplies full tags; exact "
		    "lossless samples; stereo ordering checked with left "
		    "tone and right silence" },
	{ .codec = "pcm_s24be", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_S24BE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF signed 24-bit big-endian PCM via FFmpeg aiff "
		    "encoder, 48 kHz mono and stereo; FORM/AIFF and AIFC "
		    "signatures; ID3 chunk tags; rounding checked within "
		    "two S16 LSB of the CLI; stereo ordering checked" },
	{ .codec = "pcm_s32be", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_S32BE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF signed 32-bit big-endian PCM via FFmpeg aiff "
		    "encoder, 48 kHz mono and stereo; FORM/AIFF and AIFC "
		    "signatures; ID3 chunk tags; rounding checked within "
		    "two S16 LSB of the CLI; stereo ordering checked" },
	{ .codec = "pcm_f32be", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_F32BE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF-C 32-bit big-endian float PCM via FFmpeg "
		    "aiff encoder, 48 kHz mono and stereo; ID3 chunk "
		    "tags; conversion checked within two S16 LSB of the "
		    "CLI; stereo ordering checked" },
	{ .codec = "pcm_f64be", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_F64BE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF-C 64-bit big-endian float PCM via FFmpeg "
		    "aiff encoder, 48 kHz mono and stereo; ID3 chunk "
		    "tags; conversion checked within two S16 LSB of the "
		    "CLI; stereo ordering checked" },
	{ .codec = "pcm_alaw", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_ALAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF-C A-law PCM via FFmpeg aiff encoder, 48 kHz "
		    "mono and stereo; ID3 chunk tags; decoded samples "
		    "within two S16 LSB of the CLI; stereo ordering "
		    "checked" },
	{ .codec = "pcm_mulaw", .demuxer = "aiff", .codec_id = AV_CODEC_ID_PCM_MULAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .stereo_checked = TRUE,
	  .limits = "AIFF-C mu-law PCM via FFmpeg aiff encoder, 48 kHz "
		    "mono and stereo; ID3 chunk tags; decoded samples "
		    "within two S16 LSB of the CLI; stereo ordering "
		    "checked" },
	{ .codec = "mp2", .demuxer = "wav", .codec_id = AV_CODEC_ID_MP2,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 50,
	  .stereo_checked = TRUE,
	  .limits = "MPEG audio Layer II in RIFF/WAVE via FFmpeg mp2 "
		    "encoder, 48 kHz mono and stereo; WAVE format 0x50, "
		    "LIST tags, seek and trailing RIFF data; frame "
		    "granularity yields container duration up to one frame "
		    "over; decoded PCM keeps encoder padding; stereo "
		    "ordering checked with left tone and right silence" },
	{ .codec = "mp3", .demuxer = "wav", .codec_id = AV_CODEC_ID_MP3,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 50,
	  .stereo_checked = TRUE,
	  .limits = "MPEG audio Layer III in RIFF/WAVE via libmp3lame, "
		    "48 kHz mono and stereo; WAVE format 0x55, LIST tags, "
		    "seek and trailing RIFF data; FFmpeg 6.1 reports "
		    "duration up to one frame over; stereo ordering checked "
		    "with left tone and right silence" },
	{ .codec = "mp2", .demuxer = "mp3", .codec_id = AV_CODEC_ID_MP2,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 50,
	  .stereo_checked = TRUE,
	  .limits = "Raw MPEG-1 Layer II via FFmpeg mp2 encoder, 48 kHz "
		    "mono and stereo; deterministic ID3v2.4 tag supplies "
		    "metadata because the mp2 muxer writes no tags; frame "
		    "granularity yields duration up to one frame over; "
		    "stereo ordering checked with left tone and right "
		    "silence" },
	{ .codec = "mp1", .demuxer = "mp3", .codec_id = AV_CODEC_ID_MP1,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE,
	  .limits = "Raw MPEG-1 Layer I via deterministic byte-level "
		    "writer (48 kHz mono 32 kbps silent frames, 125 frames "
		    "for 1 s, optional ID3v2.4 tags); FFmpeg has no Layer I "
		    "encoder; decoded silence matches the CLI reference "
		    "exactly; no stereo writer and six-channel rejection "
		    "uses a truncated fixture" },
	{ .codec = "wavpack", .demuxer = "wv", .codec_id = AV_CODEC_ID_WAVPACK,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .trailing_loses_tags = TRUE,
	  .stereo_checked = TRUE,
	  .limits = "WavPack via FFmpeg wavpack encoder, 48 kHz mono and "
		    "stereo; lossless exact sample count; wvpk header "
		    "supplies bounded duration; APEv2 tags at end are lost "
		    "when trailing bytes follow the footer; stereo ordering "
		    "checked with left tone and right silence" },
	{ .codec = "musepack7", .demuxer = "mpc", .codec_id = AV_CODEC_ID_MUSEPACK7,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 10,
	  .channels = 2, .trailing_loses_tags = TRUE,
	  .seek_slack_frames = 4096, .seek_ms = 900,
	  .seek_position_slack_ms = 24,
	  .limits = "Musepack SV7 via mpc demuxer, deterministic silent "
		    "byte-level writer 48 kHz stereo (SV7 is always "
		    "stereo), 42 frames = 1008 ms; APEv2 tags at end are "
		    "lost after trailing bytes; seek target 900 ms because "
		    "the mpc demuxer DELAY_FRAMES=32 fallback lands a 500 ms "
		    "request at 768 ms; malformed and truncated inputs "
		    "rejected or bounded; no FFmpeg encoder, so silent "
		    "fixture does not prove channel ordering; six-channel "
		    "rejection uses a 24-byte truncated fixture" },
	{ .codec = "musepack8", .demuxer = "mpc8", .codec_id = AV_CODEC_ID_MUSEPACK8,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 10,
	  .trailing_loses_tags = TRUE, .seek_slack_frames = 4096,
	  .seek_position_slack_ms = 24,
	  .limits = "Musepack SV8 via mpc8 demuxer, deterministic silent "
		    "byte-level writer 48 kHz mono, 42 frames = 1008 ms; "
		    "stream header samples bound duration; SO/ST seek table "
		    "supports a 500 ms seek within one 24 ms frame; APEv2 "
		    "tags at end are lost after trailing bytes; trailing "
		    "bytes return a bounded late error after all samples; "
		    "malformed and truncated inputs rejected or bounded; "
		    "no FFmpeg encoder, so silent fixture does not prove "
		    "channel ordering; six-channel header rejected" },
	{ .codec = "ac3", .demuxer = "ac3", .codec_id = AV_CODEC_ID_AC3,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = FALSE, .untagged = TRUE,
	  .variation_bounded = TRUE,
	  .seek_tolerance = 16, .stereo_checked = TRUE,
	  .limits = "Raw AC-3 via FFmpeg ac3 encoder, 48 kHz mono and "
		    "stereo; syncword 0x0b77 with bsid 1..10 selects the "
		    "ac3 demuxer; no container tags, header duration or "
		    "bitrate so duration and bitrate stay unknown; "
		    "decoded length includes frame padding; seek reset "
		    "allows up to 16 S16 LSB; trailing bytes cause a bounded "
		    "decoder error after at most two 1536-sample frames are "
		    "dropped; stereo ordering checked with left tone and "
		    "right silence; six-channel files rejected" },
	{ .codec = "eac3", .demuxer = "eac3", .codec_id = AV_CODEC_ID_EAC3,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = FALSE, .untagged = TRUE,
	  .variation_bounded = TRUE,
	  .seek_tolerance = 16, .stereo_checked = TRUE,
	  .limits = "Raw E-AC-3 via FFmpeg eac3 encoder, 48 kHz mono and "
		    "stereo; syncword 0x0b77 with bsid >=16 selects the "
		    "eac3 demuxer; no container tags, header duration or "
		    "bitrate so duration and bitrate stay unknown; "
		    "decoded length includes frame padding; seek reset "
		    "allows up to 16 S16 LSB; trailing bytes cause a bounded "
		    "decoder error after at most two 1536-sample frames are "
		    "dropped; stereo ordering checked with left tone and "
		    "right silence; six-channel files rejected" },
	{ .codec = "ape", .demuxer = "ape", .codec_id = AV_CODEC_ID_APE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .trailing_loses_tags = TRUE,
	  .limits = "Monkey's Audio APE 3.80-3.99 via deterministic silent "
		    "byte-level writer, 48 kHz mono and stereo; S16 native "
		    "output; 8/16/24-bit headers supported, 32-bit and other "
		    "depths rejected; APEv2 tags read from the trailing footer; "
		    "header duration 1000 ms; seek 500 ms; trailing bytes lose "
		    "tags and stay bounded; malformed headers, truncated files "
		    "and multichannel streams rejected" },
	{ .codec = "wmav1", .demuxer = "asf", .codec_id = AV_CODEC_ID_WMAV1,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .seek_slack_frames = 8192, .duration_slack_ms = 50,
	  .stereo_checked = TRUE,
	  .limits = "ASF/WMA v1 via FFmpeg wmav1 encoder, 48 kHz mono and "
		    "stereo; ASF header GUID with validated header objects "
		    "and 4 MiB probe budget; content encryption objects "
		    "rejected; header duration and bitrate; 1 s decodes "
		    "47104 frames (896-sample frame-granularity shortfall); "
		    "stereo ordering checked with left tone and right "
		    "silence; WMA Pro, Lossless and Voice are metadata-only "
		    "and rejected for playback because supported FFmpeg "
		    "versions have no encoder or deterministic fixture" },
	{ .codec = "wmav2", .demuxer = "asf", .codec_id = AV_CODEC_ID_WMAV2,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .seek_slack_frames = 8192, .duration_slack_ms = 50,
	  .stereo_checked = TRUE,
	  .limits = "ASF/WMA v2 via FFmpeg wmav2 encoder, 48 kHz mono and "
		    "stereo; ASF header GUID with validated header objects "
		    "and 4 MiB probe budget; content encryption objects "
		    "rejected; header duration and bitrate; 1 s decodes "
		    "47104 frames (896-sample frame-granularity shortfall); "
		    "stereo ordering checked with left tone and right "
		    "silence; WMA Pro, Lossless and Voice are metadata-only "
		    "and rejected for playback because supported FFmpeg "
		    "versions have no encoder or deterministic fixture" },
};
const guint ffaudio_policy_expected_format_count =
	G_N_ELEMENTS(ffaudio_policy_expected_formats);

const ExpectedFormat *ffaudio_policy_find_expected(
	const ExpectedFormat *formats, guint count, const char *demuxer,
	enum AVCodecID codec)
{
	for (guint i = 0; i < count; i++)
		if (formats[i].codec_id == codec &&
		    !g_strcmp0(formats[i].demuxer, demuxer))
			return &formats[i];
	return NULL;
}

const ExpectedContainer *ffaudio_policy_find_container(const char *demuxer)
{
	for (guint i = 0; i < ffaudio_policy_expected_container_count; i++)
		if (!g_strcmp0(ffaudio_policy_expected_containers[i].demuxer, demuxer))
			return &ffaudio_policy_expected_containers[i];
	return NULL;
}

const FfAudioFixtureFormat *ffaudio_policy_find_fixture(
	const ExpectedFormat *expected)
{
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		if (!g_strcmp0(ffaudio_fixture_formats[i].codec, expected->codec) &&
		    !g_strcmp0(ffaudio_fixture_formats[i].demuxer, expected->demuxer))
			return &ffaudio_fixture_formats[i];
	return NULL;
}

gchar *ffaudio_policy_case_path(const ExpectedFormat *expected,
				const char *name)
{
	return g_strdup_printf("/ffaudio/policy/%s/%s/%s",
			       expected->demuxer, expected->codec, name);
}


gboolean ffaudio_policy_bounded_late_error(const ExpectedFormat *expected,
					   int error, gsize decoded,
					   gsize reference)
{
	if (reference == 0 || decoded != reference)
		return FALSE;
	if (expected->codec_id == AV_CODEC_ID_MUSEPACK8 &&
	    !g_strcmp0(expected->demuxer, "mpc8"))
		return error == -1;
	if ((expected->codec_id == AV_CODEC_ID_AC3 ||
	     expected->codec_id == AV_CODEC_ID_EAC3) &&
	    error < 0)
		return TRUE;
	if (error != AVERROR_INVALIDDATA)
		return FALSE;
	if (expected->codec_id == AV_CODEC_ID_FLAC &&
	    !g_strcmp0(expected->demuxer, "flac"))
		return TRUE;
	if (expected->codec_id == AV_CODEC_ID_WAVPACK &&
	    !g_strcmp0(expected->demuxer, "wv"))
		return TRUE;
	return !g_strcmp0(expected->demuxer, "mp3") &&
		(expected->codec_id == AV_CODEC_ID_MP1 ||
		 expected->codec_id == AV_CODEC_ID_MP2 ||
		 expected->codec_id == AV_CODEC_ID_MP3);
}
