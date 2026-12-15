/* port: a stand-in for the host's sound server library, for the sound
   headset's test (online_native_test.cpp): build_test.py builds it as
   libpulse-simple.so.0 and the test runs with it in front of the host's,
   so the test never touches a real microphone or loudspeaker. It takes
   the four calls voice_sound.c makes. A recording stream gives the sound
   file PORT_TEST_SERVER_SPOKEN once, then silence; a playing stream
   writes what it gets to the file PORT_TEST_SERVER_HEARD, with no header;
   both keep the pace of a real device. Without those settings there is
   no server (a stream cannot be made). */
#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct format { int format; uint32_t rate; uint8_t channels; };
struct pa_simple { FILE *file; int recording; struct timespec start; unsigned long samples; };

struct pa_simple *pa_simple_new(const char *server, const char *name, int direction, const char *device,
	const char *stream_name, const struct format *format, const void *map, const void *buffer, int *error)
{
	const char *file = getenv(direction == 2 ? "PORT_TEST_SERVER_SPOKEN" : "PORT_TEST_SERVER_HEARD");
	struct pa_simple *stream;
	(void)server; (void)device; (void)map; (void)buffer; (void)error;
	/* 16-bit little-endian samples, 8,000 a second, one channel */
	if (!file || !name || !stream_name || (direction != 1 && direction != 2) || format->format != 3 ||
		format->rate != 8000 || format->channels != 1)
		return NULL;
	stream = (struct pa_simple *)calloc(1, sizeof(*stream));
	stream->file = fopen(file, direction == 2 ? "rb" : "wb");
	if (!stream->file)
	{
		free(stream);
		return NULL;
	}
	if (direction == 2)
		fseek(stream->file, 44, SEEK_SET);
	stream->recording = direction == 2;
	clock_gettime(CLOCK_MONOTONIC, &stream->start);
	return stream;
}

void pa_simple_free(struct pa_simple *stream)
{
	fclose(stream->file);
	free(stream);
}

/* until the stream's clock has reached the samples handled, less those a
   device would hold */
static void keep_pace(struct pa_simple *stream, unsigned long ahead)
{
	for (;;)
	{
		struct timespec now, pause = { 0, 2000000 };
		unsigned long due;
		clock_gettime(CLOCK_MONOTONIC, &now);
		due = (unsigned long)((now.tv_sec - stream->start.tv_sec) * 8000 + (now.tv_nsec - stream->start.tv_nsec) / 125000);
		if (stream->samples <= due + ahead)
			return;
		nanosleep(&pause, NULL);
	}
}

int pa_simple_read(struct pa_simple *stream, void *data, size_t bytes, int *error)
{
	size_t got;
	(void)error;
	if (!stream->recording)
		return -1;
	stream->samples += bytes / 2;
	keep_pace(stream, 0);
	got = fread(data, 1, bytes, stream->file);
	memset((char *)data + got, 0, bytes - got);
	return 0;
}

int pa_simple_write(struct pa_simple *stream, const void *data, size_t bytes, int *error)
{
	(void)error;
	if (stream->recording || fwrite(data, 1, bytes, stream->file) != bytes)
		return -1;
	fflush(stream->file);
	stream->samples += bytes / 2;
	keep_pace(stream, 480);
	return 0;
}

#else

/* an empty file is not valid C */
typedef int port_online_native_test_server_offline;

#endif
