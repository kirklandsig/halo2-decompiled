/* port: the stand-in for a POSIX desktop's sound server library
   (online_native_test_server.c) */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H

#include <signal.h>


struct format { int format; uint32_t rate; uint8_t channels; };
struct pa_simple
{
	FILE *file;
	int recording;
	struct timespec start;
	unsigned long samples;             /* of every channel, read or written so far */
	unsigned long rate, step;          /* samples a second, bytes of one sample of every channel */
	unsigned long taken;               /* bytes written, for the log */
	int number;
	int looked;                        /* its calling thread's stack has been looked at */
};

/* a function that calls itself, with frames of over 1,000 bytes, until
   its thread's stack is gone (the sum after the call keeps each frame) */
static volatile int stand_in_never;
static char *volatile stand_in_frame;

static int stand_in_deeper(int depth)
{
	char frame[1000];
	frame[0] = (char)depth;
	frame[999] = (char)(depth >> 8);
	stand_in_frame = frame;
	if (stand_in_never)
		return 0;
	return stand_in_deeper(depth + 1) + stand_in_frame[0] + frame[999];
}

/* at a stream's first read or write, on the thread that makes it: the
   line for PORT_TEST_SERVER_STACKS, then PORT_TEST_SERVER_OVERFLOW's end
   of the thread's stack (the top of the file) */
static void stand_in_thread_stack(struct pa_simple *stream)
{
	const char *name = getenv("PORT_TEST_SERVER_STACKS"), *overflow = getenv("PORT_TEST_SERVER_OVERFLOW");
	const char *kind = stream->recording ? "recording" : "playing";
	if (stream->looked)
		return;
	stream->looked = 1;
	if (name && *name)
	{
		stack_t now;
		unsigned long bytes = 0;
		FILE *file;
		if (sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE))
			bytes = (unsigned long)now.ss_size;
		pthread_mutex_lock(&stand_in_count_lock);
		file = fopen(name, "a");
		if (file)
		{
			fprintf(file, "stream %d %s: alternate signal stack %lu bytes\n", stream->number, kind, bytes);
			fclose(file);
		}
		pthread_mutex_unlock(&stand_in_count_lock);
	}
	if (overflow && !strcmp(overflow, kind))
		stand_in_never = stand_in_deeper(0);
}

struct pa_simple *pa_simple_new(const char *server, const char *name, int direction, const char *device,
	const char *stream_name, const struct format *format, const void *map, const void *buffer, int *error)
{
	const char *file;
	struct pa_simple *stream;
	(void)server; (void)device; (void)map; (void)buffer; (void)error;
	/* 16-bit little-endian samples: the headset's 8,000 a second of one
	   channel, or the sound output's form */
	if (!name || !stream_name || (direction != 1 && direction != 2) || format->format != 3)
		return NULL;
	file = stand_in_file(direction == 2, format->rate, format->channels);
	if (!file)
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
	stream->rate = format->rate;
	stream->step = 2 * (unsigned long)format->channels;
	clock_gettime(CLOCK_MONOTONIC, &stream->start);
	stream->number = stand_in_number();
	stand_in_log(stream->number, "opened", stream->recording, stream->rate, stream->step, 0, 0);
	return stream;
}

void pa_simple_free(struct pa_simple *stream)
{
	stand_in_log(stream->number, "closed", stream->recording, stream->rate, stream->step, stream->taken, 0);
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
		due = (unsigned long)(((long long)(now.tv_sec - stream->start.tv_sec) * 1000000000 +
			(now.tv_nsec - stream->start.tv_nsec)) * (long long)stream->rate / 1000000000);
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
	stand_in_thread_stack(stream);
	stream->samples += bytes / stream->step;
	keep_pace(stream, 0);
	got = fread(data, 1, bytes, stream->file);
	memset((char *)data + got, 0, bytes - got);
	return 0;
}

int pa_simple_write(struct pa_simple *stream, const void *data, size_t bytes, int *error)
{
	(void)error;
	if (!stream->recording)
		stand_in_thread_stack(stream);
	if (stream->recording || fwrite(data, 1, bytes, stream->file) != bytes)
		return -1;
	fflush(stream->file);
	stream->samples += bytes / stream->step;
	stream->taken += bytes;
	/* a device holds 60 ms ahead */
	keep_pace(stream, stream->rate * 60 / 1000);
	return 0;
}

/* the sound output's drain: until what was written has played */
int pa_simple_drain(struct pa_simple *stream, int *error)
{
	(void)error;
	if (stream->recording)
		return -1;
	keep_pace(stream, 0);
	return 0;
}

#endif
