#include "io.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct
{
	FfIoBase base;
	int fd;
	gint64 size, position;
} LocalFile;

static int local_read(void *opaque, uint8_t *buffer, int size)
{
	LocalFile *file = opaque;

	if (ff_interrupted(file->base.cancel))
		return AVERROR_EXIT;
	if (file->base.remaining == 0)
		return AVERROR_EOF;
	if (file->base.remaining > 0)
		size = MIN(size, file->base.remaining);
	ssize_t count = pread(file->fd, buffer, size, file->position);

	if (count < 0)
		return AVERROR(errno);
	file->position += count;
	if (file->base.remaining > 0)
		file->base.remaining -= count;
	return count ? count : AVERROR_EOF;
}

static int64_t local_seek(void *opaque, int64_t offset, int whence)
{
	LocalFile *file = opaque;
	int64_t target;

	if (ff_interrupted(file->base.cancel))
		return AVERROR_EXIT;
	if (whence == AVSEEK_SIZE)
		return file->size;
	whence &= ~AVSEEK_FORCE;
	switch (whence)
	{
	case SEEK_SET:
		target = offset;
		break;
	case SEEK_CUR:
		target = file->position + offset;
		break;
	case SEEK_END:
		target = file->size + offset;
		break;
	default:
		return AVERROR(EINVAL);
	}
	if (target < 0 || target > file->size)
		return AVERROR(EINVAL);
	file->position = target;
	return target;
}

static void local_close(void *opaque)
{
	LocalFile *file = opaque;

	if (!file)
		return;
	close(file->fd);
	g_free(file);
}

int ff_local_open(const char *path, FfCancel *cancel, AVIOContext **io_out,
		  void (**free_out)(void *))
{
	struct stat st;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);

	if (fd < 0)
		return AVERROR(errno);
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0)
	{
		close(fd);
		return AVERROR(EINVAL);
	}
	LocalFile *file = g_new0(LocalFile, 1);
	uint8_t *buffer = av_malloc(FF_IO_BUFFER);

	file->fd = fd;
	file->size = st.st_size;
	file->base.remaining = FF_DEFAULT_PROBE_LIMIT;
	file->base.cancel = cancel;
	AVIOContext *io = buffer ? avio_alloc_context(
		buffer, FF_IO_BUFFER, 0, file, local_read, NULL, local_seek) : NULL;

	if (!io)
	{
		av_free(buffer);
		close(fd);
		g_free(file);
		return AVERROR(ENOMEM);
	}
	*io_out = io;
	*free_out = local_close;
	return 0;
}
