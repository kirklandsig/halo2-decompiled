/* port: the stand-in for a POSIX desktop's sound server library: the four simple
   calls that voice_sound_posix.c makes, and the stream calls of port/sound's output.
   online_native_test_server.c includes this file and nothing else does, and says
   what the settings do. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H

#include <signal.h>

/* the library's numbers for the two directions and for signed 16-bit little-endian
   samples, and its record of a stream's form (voice_sound_posix.c has the same) */
enum { server_play = 1, server_record = 2, server_s16le = 3 };

struct format
{
	int format;
	uint32_t rate;
	uint8_t channels;
};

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

/* at a stream's first read or write, on the thread that makes it: the line for
   PORT_TEST_SERVER_STACKS, then the end of its stack for PORT_TEST_SERVER_OVERFLOW */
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
	if (!name || !stream_name || (direction != server_play && direction != server_record) || format->format != server_s16le)
		return NULL;
	file = stand_in_file(direction == server_record, format->rate, format->channels);
	if (!file)
		return NULL;
	stream = (struct pa_simple *)calloc(1, sizeof(*stream));
	if (!stream)
		return NULL;
	stream->file = fopen(file, direction == server_record ? "rb" : "wb");
	if (!stream->file)
	{
		free(stream);
		return NULL;
	}
	if (direction == server_record)
		fseek(stream->file, SOUND_FILE_HEADER, SEEK_SET);
	stream->recording = direction == server_record;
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

/* the samples that a real device would have played or recorded by now */
static unsigned long samples_due(const struct pa_simple *stream)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long)(((long long)(now.tv_sec - stream->start.tv_sec) * 1000000000 +
		(now.tv_nsec - stream->start.tv_nsec)) * (long long)stream->rate / 1000000000);
}

/* until the stream's clock has reached the samples handled, less the ones that a
   device would hold ahead */
static void keep_pace(struct pa_simple *stream, unsigned long ahead)
{
	const struct timespec pause = { 0, 2000000 };
	while (stream->samples > samples_due(stream) + ahead)
		nanosleep(&pause, NULL);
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

/* ---- the sound output's calls (port/sound's pulse.c): a main loop, a
   connection that is there at once, and one stream, made of the calls above.
   The write keeps the pace and each question is answered as it is asked, so
   a turn of the loop has nothing to do ---- */
static struct
{
	const char *name, *stream_name;
	struct format format;
	struct pa_simple *stream;
} output;
typedef void sink_told(void *connection, const void *sink, int last, void *data);
typedef void stream_told(void *stream, int good, void *data);

void *pa_mainloop_new(void) { return &output; }
void *pa_mainloop_get_api(void *loop) { return loop; }
int pa_mainloop_iterate(void *loop, int wait, int *result) { (void)loop; (void)wait; (void)result; return 0; }
void pa_mainloop_free(void *loop) { (void)loop; }
int pa_context_connect(void *connection, const char *server, int flags, const void *spawn)
{
	(void)connection; (void)server; (void)flags; (void)spawn;
	return 0;
}
int pa_context_get_state(void *connection) { (void)connection; return 4; } /* ready */
void pa_context_disconnect(void *connection) { (void)connection; }
void pa_context_unref(void *connection) { (void)connection; }
void pa_operation_unref(void *question) { (void)question; }

void *pa_context_new(void *calls, const char *name)
{
	output.name = name;
	return calls;
}

/* the speakers' question: no answer, so the output plays the pair */
void *pa_context_get_sink_info_by_name(void *connection, const char *name, sink_told *told, void *data)
{
	(void)name;
	told(connection, NULL, 1, data);
	return connection;
}

void *pa_stream_new(void *connection, const char *name, const struct format *format, const void *map)
{
	(void)map;
	output.stream_name = name;
	output.format = *format;
	return connection;
}

int pa_stream_connect_playback(void *stream, const char *device, const void *buffer, int flags, const void *volume, void *together)
{
	(void)stream; (void)flags; (void)volume; (void)together;
	output.stream = pa_simple_new(NULL, output.name, server_play, device, output.stream_name, &output.format, NULL, buffer, NULL);
	return output.stream ? 0 : -1;
}

int pa_stream_get_state(void *stream) { (void)stream; return 2; } /* ready */
size_t pa_stream_writable_size(void *stream) { (void)stream; return (size_t)output.format.rate * output.stream->step; }

int pa_stream_write(void *stream, const void *data, size_t bytes, void (*release)(void *), int64_t offset, int seek)
{
	(void)stream; (void)release; (void)offset; (void)seek;
	return pa_simple_write(output.stream, data, bytes, NULL);
}

void *pa_stream_update_timing_info(void *stream, stream_told *told, void *data)
{
	told(stream, 1, data);
	return stream;
}

int pa_stream_get_latency(void *stream, uint64_t *us, int *negative)
{
	unsigned long due = samples_due(output.stream), handled = output.stream->samples;
	(void)stream;
	*negative = 0;
	*us = handled > due ? (uint64_t)(handled - due) * 1000000 / output.stream->rate : 0;
	return 0;
}

void *pa_stream_drain(void *stream, stream_told *told, void *data)
{
	keep_pace(output.stream, 0);
	told(stream, 1, data);
	return stream;
}

void pa_stream_unref(void *stream)
{
	(void)stream;
	if (output.stream)
		pa_simple_free(output.stream);
	output.stream = NULL;
}

#endif
