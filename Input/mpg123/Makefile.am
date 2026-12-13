lib_LTLIBRARIES = libmpg123.la

libdir = $(plugindir)/$(INPUT_PLUGIN_DIR)


COMMON_SRC = \
mpg123.c mpg123.h \
common.c stream-position.c stream-position.h \
tabinit.c l2tables.h \
configure.c fileinfo.c id3v2-write.c id3v2-write.h \
decode_2to1.c decode_4to1.c \
layer1.c layer2.c layer3.c \
equalizer.c http.c \
huffman.h getbits.h \
dxhead.c dxhead.h \
id3.c id3.h \
id3_frame.c id3_frame_content.c id3_frame_text.c id3_frame_url.c \
id3_header.h id3_tag.c unicode.c

EXTRA_SRC = decode.c dct64.c

EXTRA_DIST = decode.c dct64.c getbits.c

libmpg123_la_SOURCES = $(COMMON_SRC) $(EXTRA_SRC)
libmpg123_la_LDFLAGS = @PLUGIN_LDFLAGS@
libmpg123_la_LIBADD = @GTK_LIBS@ @PTHREAD_LIBS@ @Z_LIBS@ $(top_builddir)/libxmms/libxmms.la -lm
INCLUDES = @GTK_CFLAGS@ -I$(top_builddir)/intl -I$(top_srcdir)
