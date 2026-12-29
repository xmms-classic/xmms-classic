#include "mpg123.h"
#include "id3_header.h"
#include "stream-position.h"
#include "libxmms/configfile.h"
#include "libxmms/titlestring.h"
#include <string.h>
#include <stdlib.h>
#include <pthread.h>

#ifdef HAVE_MMAP
#include <sys/mman.h>
#include <unistd.h>
#endif

static const long outscale = 32768;

PlayerInfo *mpg123_info = NULL;
static pthread_t decode_thread;

static gboolean audio_error = FALSE, output_opened = FALSE, dopause = FALSE;
gint mpg123_bitrate, mpg123_frequency, mpg123_length, mpg123_layer, mpg123_lsf;
gchar *mpg123_title = NULL, *mpg123_filename = NULL;
static int disp_bitrate, skip_frames = 0;
gboolean mpg123_stereo, mpg123_mpeg25;
int mpg123_mode;

const char *mpg123_id3_genres[GENRE_MAX] =
{
	N_("Blues"), N_("Classic Rock"), N_("Country"), N_("Dance"),
	N_("Disco"), N_("Funk"), N_("Grunge"), N_("Hip-Hop"),
	N_("Jazz"), N_("Metal"), N_("New Age"), N_("Oldies"),
	N_("Other"), N_("Pop"), N_("R&B"), N_("Rap"), N_("Reggae"),
	N_("Rock"), N_("Techno"), N_("Industrial"), N_("Alternative"),
	N_("Ska"), N_("Death Metal"), N_("Pranks"), N_("Soundtrack"),
	N_("Euro-Techno"), N_("Ambient"), N_("Trip-Hop"), N_("Vocal"),
	N_("Jazz+Funk"), N_("Fusion"), N_("Trance"), N_("Classical"),
	N_("Instrumental"), N_("Acid"), N_("House"), N_("Game"),
	N_("Sound Clip"), N_("Gospel"), N_("Noise"), N_("AlternRock"),
	N_("Bass"), N_("Soul"), N_("Punk"), N_("Space"),
	N_("Meditative"), N_("Instrumental Pop"),
	N_("Instrumental Rock"), N_("Ethnic"), N_("Gothic"),
	N_("Darkwave"), N_("Techno-Industrial"), N_("Electronic"),
	N_("Pop-Folk"), N_("Eurodance"), N_("Dream"),
	N_("Southern Rock"), N_("Comedy"), N_("Cult"),
	N_("Gangsta Rap"), N_("Top 40"), N_("Christian Rap"),
	N_("Pop/Funk"), N_("Jungle"), N_("Native American"),
	N_("Cabaret"), N_("New Wave"), N_("Psychedelic"), N_("Rave"),
	N_("Showtunes"), N_("Trailer"), N_("Lo-Fi"), N_("Tribal"),
	N_("Acid Punk"), N_("Acid Jazz"), N_("Polka"), N_("Retro"),
	N_("Musical"), N_("Rock & Roll"), N_("Hard Rock"), N_("Folk"),
	N_("Folk/Rock"), N_("National Folk"), N_("Swing"),
	N_("Fast-Fusion"), N_("Bebob"), N_("Latin"), N_("Revival"),
	N_("Celtic"), N_("Bluegrass"), N_("Avantgarde"),
	N_("Gothic Rock"), N_("Progressive Rock"),
	N_("Psychedelic Rock"), N_("Symphonic Rock"), N_("Slow Rock"),
	N_("Big Band"), N_("Chorus"), N_("Easy Listening"),
	N_("Acoustic"), N_("Humour"), N_("Speech"), N_("Chanson"),
	N_("Opera"), N_("Chamber Music"), N_("Sonata"), N_("Symphony"),
	N_("Booty Bass"), N_("Primus"), N_("Porn Groove"),
	N_("Satire"), N_("Slow Jam"), N_("Club"), N_("Tango"),
	N_("Samba"), N_("Folklore"), N_("Ballad"), N_("Power Ballad"),
	N_("Rhythmic Soul"), N_("Freestyle"), N_("Duet"),
	N_("Punk Rock"), N_("Drum Solo"), N_("A Cappella"),
	N_("Euro-House"), N_("Dance Hall"), N_("Goa"),
	N_("Drum & Bass"), N_("Club-House"), N_("Hardcore"),
	N_("Terror"), N_("Indie"), N_("BritPop"), N_("Negerpunk"),
	N_("Polsk Punk"), N_("Beat"), N_("Christian Gangsta Rap"),
	N_("Heavy Metal"), N_("Black Metal"), N_("Crossover"),
	N_("Contemporary Christian"), N_("Christian Rock"),
	N_("Merengue"), N_("Salsa"), N_("Thrash Metal"),
	N_("Anime"), N_("JPop"), N_("Synthpop")
};

double mpg123_compute_tpf(struct frame *fr)
{
	const int bs[4] = {0, 384, 1152, 1152};
	double tpf;

	tpf = bs[fr->lay];
	tpf /= mpg123_freqs[fr->sampling_frequency] << (fr->lsf);
	return tpf;
}

static void set_synth_functions(struct frame *fr)
{
	typedef int (*func) (real *, int, unsigned char *, int *);
	typedef int (*func_mono) (real *, unsigned char *, int *);

	int ds = fr->down_sample;
	int p8 = 0;

	static func funcs[][3] =
	{
		{mpg123_synth_1to1,
		 mpg123_synth_2to1,
		 mpg123_synth_4to1},
		{mpg123_synth_1to1_8bit,
		 mpg123_synth_2to1_8bit,
		 mpg123_synth_4to1_8bit}
	};

	static func_mono funcs_mono[2][4] =
	{
		{mpg123_synth_1to1_mono,
		 mpg123_synth_2to1_mono,
		 mpg123_synth_4to1_mono},
		{mpg123_synth_1to1_8bit_mono,
		 mpg123_synth_2to1_8bit_mono,
		 mpg123_synth_4to1_8bit_mono}
	};

	if (mpg123_cfg.resolution == 8)
		p8 = 1;
	fr->synth = funcs[p8][ds];
	fr->synth_mono = funcs_mono[p8][ds];
	if (p8)
	{
		mpg123_make_conv16to8_table();
	}
}

static void init(void)
{
	ConfigFile *cfg;

	mpg123_make_decode_tables(outscale);

	mpg123_cfg.resolution = 16;
	mpg123_cfg.channels = 2;
	mpg123_cfg.downsample = 0;
	mpg123_cfg.http_buffer_size = 128;
	mpg123_cfg.http_prebuffer = 25;
	mpg123_cfg.proxy_port = 8080;
	mpg123_cfg.proxy_use_auth = FALSE;
	mpg123_cfg.proxy_user = NULL;
	mpg123_cfg.proxy_pass = NULL;
	mpg123_cfg.cast_title_streaming = TRUE;
	mpg123_cfg.use_udp_channel = FALSE;
	mpg123_cfg.title_override = FALSE;
	mpg123_cfg.disable_id3v2 = FALSE;
	mpg123_cfg.detect_by = DETECT_EXTENSION;

	cfg = xmms_cfg_open_default_file();

	xmms_cfg_read_int(cfg, "MPG123", "resolution", &mpg123_cfg.resolution);
	xmms_cfg_read_int(cfg, "MPG123", "channels", &mpg123_cfg.channels);
	xmms_cfg_read_int(cfg, "MPG123", "downsample", &mpg123_cfg.downsample);
	xmms_cfg_read_int(cfg, "MPG123", "http_buffer_size", &mpg123_cfg.http_buffer_size);
	xmms_cfg_read_int(cfg, "MPG123", "http_prebuffer", &mpg123_cfg.http_prebuffer);
	xmms_cfg_read_boolean(cfg, "MPG123", "save_http_stream", &mpg123_cfg.save_http_stream);
	if (!xmms_cfg_read_string(cfg, "MPG123", "save_http_path", &mpg123_cfg.save_http_path))
		mpg123_cfg.save_http_path = g_strdup(g_get_home_dir());
	xmms_cfg_read_boolean(cfg, "MPG123", "cast_title_streaming", &mpg123_cfg.cast_title_streaming);
	xmms_cfg_read_boolean(cfg, "MPG123", "use_udp_channel", &mpg123_cfg.use_udp_channel);

	xmms_cfg_read_boolean(cfg, "MPG123", "use_proxy", &mpg123_cfg.use_proxy);
	if (!xmms_cfg_read_string(cfg, "MPG123", "proxy_host", &mpg123_cfg.proxy_host))
		mpg123_cfg.proxy_host = g_strdup("localhost");
	xmms_cfg_read_int(cfg, "MPG123", "proxy_port", &mpg123_cfg.proxy_port);
	xmms_cfg_read_boolean(cfg, "MPG123", "proxy_use_auth", &mpg123_cfg.proxy_use_auth);
	xmms_cfg_read_string(cfg, "MPG123", "proxy_user", &mpg123_cfg.proxy_user);
	xmms_cfg_read_string(cfg, "MPG123", "proxy_pass", &mpg123_cfg.proxy_pass);

	xmms_cfg_read_boolean(cfg, "MPG123", "title_override", &mpg123_cfg.title_override);
	xmms_cfg_read_boolean(cfg, "MPG123", "disable_id3v2", &mpg123_cfg.disable_id3v2);
	if (!xmms_cfg_read_string(cfg, "MPG123", "id3_format", &mpg123_cfg.id3_format))
		mpg123_cfg.id3_format = g_strdup("%p - %t");
	xmms_cfg_read_int(cfg, "MPG123", "detect_by", &mpg123_cfg.detect_by);

	xmms_cfg_free(cfg);

	if (mpg123_cfg.resolution != 16 && mpg123_cfg.resolution != 8)
		mpg123_cfg.resolution = 16;
	mpg123_cfg.channels = CLAMP(mpg123_cfg.channels, 0, 2);
	mpg123_cfg.downsample = CLAMP(mpg123_cfg.downsample, 0, 2);
}

static int read_n_bytes(FILE * file, guint8 * buf, int n)
{

	if (fread(buf, 1, n, file) != n)
	{
		return FALSE;
	}
	return TRUE;
}

static guint32 convert_to_long(guint8 * buf)
{

	return (buf[3] << 24) + (buf[2] << 16) + (buf[1] << 8) + buf[0];
}

static guint16 read_wav_id(char *filename)
{
	FILE *file;
	guint8 buf[4], head[4];
	long seek = 0;

	if (!(file = fopen(filename, "rb")))
		return 0;

	if (!(read_n_bytes(file, buf, 4)))
		goto out;
	if (strncmp(buf, "RIFF", 4))
		goto out;
	if (fseek(file, 4, SEEK_CUR) != 0)
		goto out;
	if (!(read_n_bytes(file, buf, 4)))
		goto out;
	if (strncmp(buf, "WAVE", 4))
		goto out;
	do
	{

		if (seek != 0)
			if (fseek(file, seek, SEEK_CUR) != 0)
				goto out;
		if (!(read_n_bytes(file, head, 4)))
			goto out;
		if (!(read_n_bytes(file, buf, 4)))
			goto out;
		seek = convert_to_long(buf);
		seek += (seek % 2);
		if (seek >= 2 && !strncmp(head, "fmt ", 4))
		{
			guint16 wavid;
			if (!(read_n_bytes(file, buf, 2)))
				goto out;
			wavid = buf[0] | buf[1] << 8;
			seek -= 2;
			fclose(file);
			return wavid;
		}
	} while (strncmp(head, "data", 4));
 out:
	fclose(file);
	return 0;
}

#define DET_BUF_SIZE 1024

static gboolean mpg123_detect_by_content(char *filename)
{
	FILE *file;
	struct frame fr;
	gboolean ret;

	if ((file = fopen(filename, "rb")) == NULL)
		return FALSE;

	ret = mpg123_get_first_frame(file, &fr, NULL);
	fclose(file);

	return ret;
}

static int is_our_file(char *filename)
{
	char *ext;
	guint16 wavid;

	if (!strncasecmp(filename, "http://", 7))
	{
		ext = strrchr(filename, '.');
		if (ext)
		{
			if (!strncasecmp(ext, ".ogg", 4))
				return FALSE;
			if (!strncasecmp(ext, ".rm", 3) ||
			    !strncasecmp(ext, ".ra", 3)  ||
			    !strncasecmp(ext, ".rpm", 4)  ||
			    !strncasecmp(ext, ".fla", 4)  ||
			    !strncasecmp(ext, ".flac", 5)  ||
			    !strncasecmp(ext, ".ram", 4))
				return FALSE;
		}
		return TRUE;
	}
	if(mpg123_cfg.detect_by == DETECT_CONTENT)
		return (mpg123_detect_by_content(filename));

	ext = strrchr(filename, '.');
	if (ext)
	{
		if (!strncasecmp(ext, ".mp2", 4) || !strncasecmp(ext, ".mp3", 4))
		{
			return TRUE;
		}
		if (!strncasecmp(ext, ".wav", 4))
		{
			wavid = read_wav_id(filename);
			if (wavid == 85 || wavid == 80)
			{
				return TRUE;
			}
		}
	}

	if(mpg123_cfg.detect_by == DETECT_BOTH)
		return (mpg123_detect_by_content(filename));
	return FALSE;
}

static void play_frame(struct frame *fr)
{
	if (fr->error_protection)
	{
		bsi.wordpointer += 2;
	}
	if(!fr->do_layer(fr))
	{
		skip_frames = 2;
		mpg123_info->output_audio = FALSE;
	}
	else
	{
		if(!skip_frames)
			mpg123_info->output_audio = TRUE;
		else
			skip_frames--;
	}
}

const char *mpg123_get_id3_genre(unsigned char genre_code)
{
	if (genre_code < GENRE_MAX)
		return gettext(mpg123_id3_genres[genre_code]);

	return "";
}

static gchar *extname(const char *filename)
{
	gchar *ext = strrchr(filename, '.');

	if (ext != NULL)
		++ext;

	return ext;
}

struct id3v2tag_t* mpg123_id3v1_to_id3v2(struct id3v1tag_t *v1)
{
	char *year;
	struct id3v2tag_t *v2 = g_malloc0(sizeof (struct id3v2tag_t));

	v2->title = g_strstrip(g_strndup(v1->title, 30));
	v2->artist = g_strstrip(g_strndup(v1->artist, 30));
	v2->album = g_strstrip(g_strndup(v1->album, 30));
	v2->comment = g_strstrip(g_strndup(v1->u.v1_0.comment, 30));
	v2->genre = g_strstrip(g_strdup(mpg123_get_id3_genre(v1->genre)));

	year = g_strndup(v1->year, 4);
	v2->year = atoi(year);
	g_free(year);

	if (v1->u.v1_1.__zero == 0)
		v2->track_number = v1->u.v1_1.track_number;
	else
		v2->track_number = 0;

	return v2;
}

static char* mpg123_getstr(char* str)
{
	if (str && strlen(str) > 0)
		return str;
	return NULL;
}

char *mpg123_format_song_title(struct id3v2tag_t *tag, char *filename)
{
	char *ret = NULL, *path, *temp;
	TitleInput *input;

	XMMS_NEW_TITLEINPUT(input);

	if (tag)
	{
		input->performer = mpg123_getstr(tag->artist);
		input->album_name = mpg123_getstr(tag->album);
		input->track_name = mpg123_getstr(tag->title);
		input->year = tag->year;
		input->track_number = tag->track_number;
		input->genre = mpg123_getstr(tag->genre);
		input->comment = mpg123_getstr(tag->comment);
	}
	path = g_strdup(filename);
	temp = strrchr(path, '/');
	if (temp)
		*temp = '\0';
	input->file_name = g_basename(filename);
	input->file_path = g_strdup_printf("%s/", path);
	input->file_ext = extname(filename);
	ret = xmms_get_titlestring(mpg123_cfg.title_override ?
				   mpg123_cfg.id3_format :
				   xmms_get_gentitle_format(), input);
	g_free(input);
	g_free(path);

	if (!ret)
	{
		ret = g_strdup(g_basename(filename));
		if (extname(ret) != NULL)
			*(extname(ret) - 1) = '\0';
	}

	return ret;
}

static int id3v2_get_num(struct id3_tag *id3d, int id)
{
	int r = 0, num;
	struct id3_frame *id3frm = id3_get_frame(id3d, id, 1);
	if (id3frm && (num = id3_get_text_number(id3frm)) > 0)
		r = num;
	return r;
}

static char* id3v2_get_text(struct id3_tag *id3d, int id)
{
	char *c;
	struct id3_frame *id3frm = id3_get_frame(id3d, id, 1);
	if (!id3frm)
		return NULL;
	switch (id)
	{
		case ID3_COMM:
			c = id3_get_comment(id3frm);
			break;
		case ID3_TCON:
			c = id3_get_content(id3frm);
			break;
		default:
			c = id3_get_text(id3frm);
			break;
	}
	return c;
}

struct id3v2tag_t* mpg123_id3v2_get(struct id3_tag *id3d)
{
	struct id3v2tag_t *tag = g_malloc0(sizeof (struct id3v2tag_t));

	tag->title = id3v2_get_text(id3d, ID3_TIT2);
	tag->artist = id3v2_get_text(id3d, ID3_TPE1);
	if (!tag->artist)
		tag->artist = id3v2_get_text(id3d, ID3_TPE2);
	tag->album = id3v2_get_text(id3d, ID3_TALB);
	tag->year = id3v2_get_num(id3d, ID3_TYER);
	if (!tag->year)
		tag->year = id3v2_get_num(id3d, ID3_TDRC);
	tag->track_number = id3v2_get_num(id3d, ID3_TRCK);
	tag->comment = id3v2_get_text(id3d, ID3_COMM);
	tag->genre = id3v2_get_text(id3d, ID3_TCON);

	return tag;
}

void mpg123_id3v2_destroy(struct id3v2tag_t* tag)
{
	g_free(tag->title);
	g_free(tag->artist);
	g_free(tag->album);
	g_free(tag->comment);
	g_free(tag->genre);

	g_free(tag);
}


static gchar *get_song_title(FILE * fd, char *filename)
{
	FILE *file = fd;
	char *ret = NULL;

	if (file || (file = fopen(filename, "rb")) != 0)
	{
		struct id3_tag *id3 = NULL;
		struct id3v1tag_t id3v1tag;
		struct id3v2tag_t *id3tag;

		if (!mpg123_cfg.disable_id3v2)
		{
			fseek(file, 0, SEEK_SET);
			id3 = id3_open_fp(file, 0);
			if (id3)
			{
				id3tag = mpg123_id3v2_get(id3);
				ret = mpg123_format_song_title(id3tag, filename);
				mpg123_id3v2_destroy(id3tag);
				id3_close(id3);
			}
		}

		if (!id3 && (fseek(file, -1 * sizeof (id3v1tag), SEEK_END) == 0) &&
		    (fread(&id3v1tag, 1, sizeof (id3v1tag), file) == sizeof (id3v1tag)) &&
		    (strncmp(id3v1tag.tag, "TAG", 3) == 0))
		{
			id3tag = mpg123_id3v1_to_id3v2(&id3v1tag);
			ret = mpg123_format_song_title(id3tag, filename);
			mpg123_id3v2_destroy(id3tag);
		}

		if (!fd)
			fclose(file);
	}

	if (ret == NULL)
		ret = mpg123_format_song_title(NULL, filename);

	return ret;
}

static long get_song_length(FILE *file)
{
	long len;
	char tmp[4];

	if (fseek(file, 0, SEEK_END))
		return -1;
	len = ftell(file);
	if (len >= 128 && !fseek(file, -128, SEEK_END) &&
	    fread(tmp, 1, 3, file) == 3 && !strncmp(tmp, "TAG", 3))
		len -= 128;
	return len;
}

static int head_read(FILE *f, guint32 *head)
{
	guint8 tmp[4];
	if (fread(tmp, 1, 4, f) != 4)
		return FALSE;
	*head = tmp[0] << 24 | tmp[1] << 16 | tmp[2] << 8 | tmp[3];
	return TRUE;
}

static int head_shift(FILE *f, guint32 *head)
{
	guint8 tmp[1];
	*head <<= 8;
	if (fread(tmp, 1, 1, f) != 1)
		return FALSE;
	*head |= tmp[0];
	return TRUE;
}


static int skip_id3v2(FILE *f, guint32 head)
{
	guint32 id3v2size;
	guint8 tmp[6];

	if (!((head & 0xffffff00) == (('I' << 24) | ('D' << 16) | ('3' << 8))))
		return TRUE;

	if (fread(tmp, 1, 6, f) != 6)
		return FALSE;

	id3v2size = ID3_GET_SIZE28(tmp[2], tmp[3], tmp[4], tmp[5]);

	if (tmp[1] & 0x10)
		id3v2size += 10;
	fseek(f, id3v2size, SEEK_CUR);
	return TRUE;
}


gboolean mpg123_get_first_frame(FILE *fh, struct frame *frm, guint8 **buffer)
{
	guint32 h, h2;
	guint32 mask = 0xFFFE0CC0;
	int skip = 0;

	rewind(fh);
	if (!head_read(fh, &h))
		return FALSE;
	for (;;)
	{
		int offset;
		struct frame tmp;

		while (!mpg123_head_check(h) ||
		       !mpg123_decode_header(frm, h))
		{
			if (!skip_id3v2(fh, h))
				return FALSE;
			if (!head_shift(fh, &h))
				return FALSE;
			if (skip++ > MAX_SKIP_LENGTH)
				return FALSE;
		}

		offset = frm->framesize;
		if (fseek(fh, offset, SEEK_CUR) || !head_read(fh, &h2))
			return FALSE;

		if (fseek(fh, -(offset + 4), SEEK_CUR))
			return FALSE;

		if (mpg123_head_check(h2) &&
		    mpg123_decode_header(&tmp, h2) &&
		    (h & mask) == (h2 & mask))
		{
			if (fseek(fh, -4, SEEK_CUR))
				return FALSE;
			if (buffer)
			{
				*buffer = g_malloc(offset + 4);
				if (fread(*buffer, 1, offset + 4, fh) != offset + 4 ||
				    fseek(fh, -(offset + 4), SEEK_CUR))
				{
					g_free(*buffer);
					return FALSE;
				}
			}

			return TRUE;
		}

		if (!head_shift(fh, &h))
			return FALSE;
		skip++;
	}
}

static gboolean get_frame_time_and_size(guint32 head, double *time,
					guint *size)
{
	const int samples_per_frame[] = {0, 384, 1152, 1152};
	int lsf, mpeg25, layer, bitrate_index, sampling_frequency;
	int bitrate, frequency, padding;

	if (!mpg123_head_check(head))
		return FALSE;

	if (head & (1 << 20))
	{
		lsf = (head & (1 << 19)) ? 0 : 1;
		mpeg25 = 0;
	}
	else
	{
		lsf = 1;
		mpeg25 = 1;
	}
	layer = 4 - ((head >> 17) & 3);
	sampling_frequency = mpeg25 ? 6 + ((head >> 10) & 3) :
		((head >> 10) & 3) + (lsf * 3);
	bitrate_index = (head >> 12) & 0xf;
	bitrate = tabsel_123[lsf][layer - 1][bitrate_index];
	frequency = mpg123_freqs[sampling_frequency];
	padding = (head >> 9) & 1;

	if (layer == 1)
		*size = ((bitrate * 12000 / frequency) + padding) << 2;
	else if (layer == 2)
		*size = (bitrate * 144000 / frequency) + padding;
	else
		*size = (bitrate * 144000 / (frequency << lsf)) + padding;
	*time = (double) samples_per_frame[layer] / (frequency << lsf);
	return *size >= 4;
}

static guint duration_milliseconds(double seconds)
{
	return (guint) MIN((seconds * 1000) + 0.5, G_MAXUINT);
}

#ifdef HAVE_MMAP
static guint scan_mapped_song_time(const guint8 *data, long audio_start,
				   long audio_end)
{
	struct frame_properties
	{
		double time;
		guint size;
	} cache[4096] = {{0}};
	double seconds = 0;
	long position = audio_start;

	while (position <= audio_end - 4)
	{
		guint32 head = ((guint32) data[position] << 24) |
			((guint32) data[position + 1] << 16) |
			((guint32) data[position + 2] << 8) |
			data[position + 3];
		struct frame_properties *properties =
			&cache[(head >> 9) & 0xfff];

		if (mpg123_head_check(head) &&
		    (properties->size ||
		     get_frame_time_and_size(head, &properties->time,
					     &properties->size)) &&
		    position + properties->size <= audio_end)
		{
			seconds += properties->time;
			position += properties->size;
		}
		else
			position++;
	}

	return duration_milliseconds(seconds);
}
#endif

static guint scan_song_time(FILE *file, long audio_start, long audio_end)
{
	guint32 head;
	double frame_time, seconds = 0;
	guint frame_size;
	long frame_start;

#ifdef HAVE_MMAP
	size_t map_length = audio_end;
	guint8 *data = mmap(NULL, map_length, PROT_READ, MAP_PRIVATE,
			    fileno(file), 0);

	if (data != MAP_FAILED)
	{
		guint duration = scan_mapped_song_time(data, audio_start, audio_end);
		munmap(data, map_length);
		return duration;
	}
#endif

	while ((frame_start = ftell(file)) >= 0 &&
	       frame_start <= audio_end - 4 && head_read(file, &head))
	{
		if (get_frame_time_and_size(head, &frame_time, &frame_size) &&
		    frame_start + frame_size <= audio_end)
		{
			seconds += frame_time;
			if (fseek(file, frame_size - 4, SEEK_CUR))
				break;
		}
		else if (fseek(file, frame_start + 1, SEEK_SET))
			break;
	}

	return duration_milliseconds(seconds);
}

guint mpg123_get_file_duration(FILE *file)
{
	guint8 *buf;
	struct frame frm;
	xing_header_t xing_header;
	double tpf;
	long audio_start, audio_end;

	if (!file)
		return -1;

	if (!mpg123_get_first_frame(file, &frm, &buf))
		return 0;

	audio_start = ftell(file);
	tpf = mpg123_compute_tpf(&frm);
	if (mpg123_get_xing_header(&xing_header, buf))
	{
		g_free(buf);
		return (tpf * xing_header.frames * 1000);
	}

	g_free(buf);
	audio_end = get_song_length(file);
	if (audio_start < 0 || audio_end <= audio_start ||
	    fseek(file, audio_start, SEEK_SET))
		return 0;
	return scan_song_time(file, audio_start, audio_end);
}

static void get_song_info(char *filename, char **title_real, int *len_real)
{
	FILE *file;

	(*len_real) = -1;
	(*title_real) = NULL;

	if (strncasecmp(filename, "http://", 7))
	{
		if ((file = fopen(filename, "rb")) != NULL)
		{
			(*len_real) = mpg123_get_file_duration(file);
			(*title_real) = get_song_title(file, filename);
			fclose(file);
		}
	}
}

static int open_output(struct frame fr)
{
	int r;
	AFormat fmt = mpg123_cfg.resolution == 16 ? FMT_S16_NE : FMT_U8;
	int freq = mpg123_freqs[fr.sampling_frequency] >> mpg123_cfg.downsample;
	int channels = mpg123_cfg.channels == 2 ? fr.stereo : 1;
	r = mpg123_ip.output->open_audio(fmt, freq, channels);

	if (r && dopause)
	{
		mpg123_ip.output->pause(TRUE);
		dopause = FALSE;
	}

	return r;
}


static int mpg123_seek(struct frame *fr, xing_header_t *xh, gboolean vbr, int time)
{
	int jumped = -1;

	if (xh)
	{
		gdouble percent = mpg123_seek_percentage(time,
			mpg123_info->num_frames, mpg123_info->tpf);
		int byte = mpg123_seek_point(xh, percent);
		jumped = mpg123_stream_jump_to_byte(fr, byte);
	}
	else if (vbr && mpg123_length > 0)
	{
		int byte = ((guint64)time * 1000 * mpg123_info->filesize) /
			mpg123_length;
		jumped = mpg123_stream_jump_to_byte(fr, byte);
	}
	else
	{
		int frame = time / mpg123_info->tpf;
		jumped = mpg123_stream_jump_to_frame(fr, frame);
	}

	return jumped;
}


static void *decode_loop(void *arg)
{
	struct frame fr = {0}, temp_fr;
	gboolean have_xing_header = FALSE, vbr = FALSE;
	int disp_count = 0, temp_time;
	char *filename = arg;
	xing_header_t xing_header;

	mpg123_bitrate = 0;

	mpg123_pcm_sample = g_malloc0(32768);
	mpg123_pcm_point = 0;
	mpg123_filename = filename;

	mpg123_read_frame_init();

	mpg123_open_stream(filename, -1);
	if (mpg123_info->eof || !mpg123_read_frame(&fr))
		mpg123_info->eof = TRUE;
	if (!mpg123_info->eof && mpg123_info->going)
	{
		if (mpg123_cfg.channels == 2)
			fr.single = -1;
		else
			fr.single = 3;

		fr.down_sample = mpg123_cfg.downsample;
		fr.down_sample_sblimit = SBLIMIT >> mpg123_cfg.downsample;
		set_synth_functions(&fr);
		mpg123_init_layer3(fr.down_sample_sblimit);

		mpg123_info->tpf = mpg123_compute_tpf(&fr);
		if (strncasecmp(filename, "http://", 7))
		{
			if (mpg123_stream_check_for_xing_header(&fr, &xing_header))
			{
				mpg123_info->num_frames = xing_header.frames;
				have_xing_header = TRUE;
				if (xing_header.bytes == 0)
				{
					if (mpg123_info->filesize > 0)
						xing_header.bytes = mpg123_info->filesize;
					else
						have_xing_header = FALSE;
				}
				mpg123_read_frame(&fr);
			}
		}

		for (;;)
		{
			memcpy(&temp_fr, &fr, sizeof(struct frame));
			if (!mpg123_read_frame(&temp_fr))
			{
				mpg123_info->eof = TRUE;
				break;
			}
			if (fr.lay != temp_fr.lay ||
			    fr.sampling_frequency != temp_fr.sampling_frequency ||
	        	    fr.stereo != temp_fr.stereo || fr.lsf != temp_fr.lsf)
				memcpy(&fr,&temp_fr,sizeof(struct frame));
			else
				break;
		}

		if (!have_xing_header && strncasecmp(filename, "http://", 7))
			mpg123_info->num_frames = mpg123_calc_numframes(&fr);

		memcpy(&fr, &temp_fr, sizeof(struct frame));
		mpg123_bitrate = tabsel_123[fr.lsf][fr.lay - 1][fr.bitrate_index];
		disp_bitrate = mpg123_bitrate;
		mpg123_frequency = mpg123_freqs[fr.sampling_frequency];
		mpg123_eq_set_rate(mpg123_frequency);
		mpg123_stereo = fr.stereo;
		mpg123_layer = fr.lay;
		mpg123_lsf = fr.lsf;
		mpg123_mpeg25 = fr.mpeg25;
		mpg123_mode = fr.mode;

		if (strncasecmp(filename, "http://", 7))
		{
			mpg123_length =
				mpg123_info->num_frames * mpg123_info->tpf * 1000;
			if (!mpg123_title)
				mpg123_title = get_song_title(NULL,filename);
		}
		else
		{
			if (!mpg123_title)
				mpg123_title = mpg123_http_get_title(filename);
			mpg123_length = -1;
		}
		playlist_set_info_identity(mpg123_identity, mpg123_title, mpg123_length, mpg123_bitrate * 1000, mpg123_freqs[fr.sampling_frequency], fr.stereo);
		output_opened = TRUE;
		if (!open_output(fr))
		{
			audio_error = TRUE;
			mpg123_info->eof = TRUE;
		}
		else
			play_frame(&fr);
	}

	mpg123_info->first_frame = FALSE;
	while (mpg123_info->going)
	{
		if (mpg123_info->jump_to_time != -1)
		{
			void *xp = NULL;
			if (have_xing_header)
				xp = &xing_header;
			if (mpg123_seek(&fr, xp, vbr,
					mpg123_info->jump_to_time) > -1)
			{
				mpg123_ip.output->flush(mpg123_info->jump_to_time * 1000);
				mpg123_info->eof = FALSE;
			}
			mpg123_info->jump_to_time = -1;
		}
		if (!mpg123_info->eof)
		{
			if (mpg123_read_frame(&fr) != 0)
			{
				if(fr.lay != mpg123_layer || fr.lsf != mpg123_lsf)
				{
					memcpy(&temp_fr, &fr, sizeof(struct frame));
					if(mpg123_read_frame(&temp_fr) != 0)
					{
						if(fr.lay == temp_fr.lay && fr.lsf == temp_fr.lsf)
						{
							mpg123_layer = fr.lay;
							mpg123_lsf = fr.lsf;
							memcpy(&fr,&temp_fr,sizeof(struct frame));
						}
						else
						{
							memcpy(&fr,&temp_fr,sizeof(struct frame));
							skip_frames = 2;
							mpg123_info->output_audio = FALSE;
							continue;
						}

					}
				}
				if(mpg123_freqs[fr.sampling_frequency] != mpg123_frequency || mpg123_stereo != fr.stereo)
				{
					memcpy(&temp_fr,&fr,sizeof(struct frame));
					if(mpg123_read_frame(&temp_fr) != 0)
					{
						if(fr.sampling_frequency == temp_fr.sampling_frequency && temp_fr.stereo == fr.stereo)
						{
							mpg123_ip.output->buffer_free();
							mpg123_ip.output->buffer_free();
							while(mpg123_ip.output->buffer_playing() && mpg123_info->going && mpg123_info->jump_to_time == -1)
								xmms_usleep(20000);
							if(!mpg123_info->going)
								break;
							temp_time = mpg123_ip.output->output_time();
							mpg123_ip.output->close_audio();
							mpg123_frequency = mpg123_freqs[fr.sampling_frequency];
							mpg123_eq_set_rate(mpg123_frequency);
							mpg123_stereo = fr.stereo;
							if (!mpg123_ip.output->open_audio(mpg123_cfg.resolution == 16 ? FMT_S16_NE : FMT_U8,
								mpg123_freqs[fr.sampling_frequency] >> mpg123_cfg.downsample,
				  				mpg123_cfg.channels == 2 ? fr.stereo : 1))
							{
								audio_error = TRUE;
								mpg123_info->eof = TRUE;
							}
							mpg123_ip.output->flush(temp_time);
							playlist_set_info_identity(mpg123_identity, mpg123_title, mpg123_length, mpg123_bitrate * 1000, mpg123_frequency, mpg123_stereo);
							memcpy(&fr,&temp_fr,sizeof(struct frame));
						}
						else
						{
							memcpy(&fr,&temp_fr,sizeof(struct frame));
							skip_frames = 2;
							mpg123_info->output_audio = FALSE;
							continue;
						}
					}
				}

				if (tabsel_123[fr.lsf][fr.lay - 1][fr.bitrate_index] != mpg123_bitrate)
					mpg123_bitrate = tabsel_123[fr.lsf][fr.lay - 1][fr.bitrate_index];

				if (!disp_count)
				{
					disp_count = 20;
					if (mpg123_bitrate != disp_bitrate)
					{
						disp_bitrate = mpg123_bitrate;
						if(!have_xing_header && strncasecmp(filename,"http://",7))
						{
							double rel = mpg123_relative_pos();
							if (rel)
							{
								mpg123_length = mpg123_ip.output->written_time() / rel;
								vbr = TRUE;
							}

							if (rel == 0 || !(mpg123_length > 0))
							{
								mpg123_info->num_frames = mpg123_calc_numframes(&fr);
								mpg123_info->tpf = mpg123_compute_tpf(&fr);
								mpg123_length = mpg123_info->num_frames * mpg123_info->tpf * 1000;
							}


						}
						playlist_set_info_identity(mpg123_identity, mpg123_title, mpg123_length, mpg123_bitrate * 1000, mpg123_frequency, mpg123_stereo);
					}
				}
				else
					disp_count--;
				play_frame(&fr);
			}
			else
			{
				mpg123_ip.output->buffer_free();
				mpg123_ip.output->buffer_free();
				mpg123_info->eof = TRUE;
				xmms_usleep(10000);
			}
		}
		else
		{
			xmms_usleep(10000);
		}
	}
	g_free(mpg123_title);
	mpg123_title = NULL;
	mpg123_stream_close();
	if (output_opened && !audio_error)
		mpg123_ip.output->close_audio();
	g_free(mpg123_pcm_sample);
	mpg123_filename = NULL;
	g_free(filename);
	pthread_exit(NULL);
}

static void play_file(char *filename)
{
	mpg123_info = g_malloc0(sizeof (PlayerInfo));
	mpg123_info->going = 1;
	mpg123_info->first_frame = TRUE;
	mpg123_info->output_audio = TRUE;
	mpg123_info->jump_to_time = -1;
	skip_frames = 0;
	audio_error = FALSE;
	output_opened = FALSE;
	dopause = FALSE;
	mpg123_identity = playlist_notify_playback_identity();

	pthread_create(&decode_thread, NULL, decode_loop, g_strdup(filename));
}

static void stop(void)
{
	if (mpg123_info && mpg123_info->going)
	{
		mpg123_info->going = FALSE;
		pthread_join(decode_thread, NULL);
		g_free(mpg123_info);
		mpg123_info = NULL;
	}
	mpg123_eq_set_rate(0);
}

static void seek(int time)
{
	mpg123_info->jump_to_time = time;

	while (mpg123_info->jump_to_time != -1)
		xmms_usleep(10000);
}

static void do_pause(short p)
{
	if (output_opened)
		mpg123_ip.output->pause(p);
	else
		dopause = p;
}

static int get_time(void)
{
	gint output_time;

	if (audio_error)
		return -2;
	if (!mpg123_info || !mpg123_info->going)
		return -1;

	output_time = mpg123_ip.output->output_time();
	if (mpg123_info->eof && mpg123_output_has_finished(
			mpg123_ip.output->buffer_playing(), output_time,
			mpg123_length))
		return -1;
	return output_time;
}

static void aboutbox_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void aboutbox(void)
{
	static GtkWidget *aboutbox;

	if (aboutbox != NULL)
		return;

	aboutbox = xmms_show_message(
		_("About MPEG Layer 1/2/3 plugin"),
		_("mpg123 decoding engine by Michael Hipp <mh@mpg123.de>\n"
		  "Plugin by The XMMS team"),
		_("OK"), FALSE, NULL, NULL);

	g_signal_connect(aboutbox, "destroy",
			 G_CALLBACK(aboutbox_destroyed), &aboutbox);
}

PlaybackIdentity mpg123_identity;

InputPlugin mpg123_ip =
{
	NULL,
	NULL,
	NULL,
	init,
	aboutbox,
	mpg123_configure,
	is_our_file,
	NULL,
	play_file,
	stop,
	do_pause,
	seek,
	mpg123_set_eq,
	get_time,
	NULL, NULL, NULL,
	NULL, NULL, NULL, NULL,
	get_song_info,
	mpg123_file_info_box,
	NULL
};

InputPlugin *get_iplugin_info(void)
{
	mpg123_ip.description =
		g_strdup_printf(_("MPEG Layer 1/2/3 Player %s"), VERSION);
	return &mpg123_ip;
}
