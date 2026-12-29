/* port: This file stands in for a POSIX desktop's sound server library.
   It implements the calls in port/sound/pulse_server.h used by the headset
   (voice_sound_posix.c) and the sound output (port/sound/pulse.c).
   Start with stand_in_open. Follow pa_stream_peek for recording and
   pa_stream_write for playback. On the first read or write,
   stand_in_thread_stack can log the alternate signal stack size or cause
   a stack overflow for a test.
   Only online_native_test_server.c includes this file. It explains the settings. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SERVER_POSIX_H

#include <signal.h>

/* the library's number for signed 16-bit little-endian samples, and its records of a
   stream's form and of its buffer (pulse_server.h has the same) */
enum { server_s16le = 3 };

struct format
{
	int format;
	uint32_t rate;
	uint8_t channels;
};

struct buffer
{
	uint32_t largest, target, start, request, fragment;
};

/* a main loop, its connection and the one stream on it are the same record here. The
   connection is there at once, a write and a look for a recording's next piece keep
   the pace, and each question is answered as it is asked: so a turn of the loop has
   nothing to do */
struct stand_in
{
	const char *stream_name;
	struct format format;
	FILE *file;                        /* of a stream that is open */
	int recording;
	long long start;                   /* by the streams' clock */
	unsigned long samples;             /* of every channel, read or written so far */
	unsigned long ahead;               /* how many samples per channel the device may hold ahead */
	int waits;                         /* in keep_pace */
	unsigned long rate, step;          /* samples a second, bytes of one sample of every channel */
	unsigned long taken;               /* bytes written, for the log */
	int number;
	int looked;                        /* the first read or write has asked about the stack settings */
	char *piece;                       /* a recording's, of the size that it asked for */
	size_t piece_size;
	int piece_given;                   /* and not dropped yet */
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

/* Logs the calling thread's alternate signal stack size at a stream's first read
   or write if PORT_TEST_SERVER_STACKS names a file. Then runs the thread out of
   stack if PORT_TEST_SERVER_OVERFLOW names this kind of stream. */
static void stand_in_thread_stack(struct stand_in *stream)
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

/* the samples that a real device would have played or recorded by now */
static unsigned long samples_due(const struct stand_in *stream)
{
	return (unsigned long)((stand_in_time() - stream->start) * (long long)stream->rate / 1000000000);
}

static int is_ahead(const struct stand_in *stream)
{
	return stream->samples > samples_due(stream) + stream->ahead;
}

/* of each stream's samples, ahead and waits: its own thread changes them, and a test's asks for them (has_kept_pace) */
static pthread_mutex_t stand_in_pace_lock = PTHREAD_MUTEX_INITIALIZER;

/* whether the stream waits in keep_pace for a later time */
static int has_kept_pace(void *asked)
{
	const struct stand_in *stream = (const struct stand_in *)asked;
	int waits;
	pthread_mutex_lock(&stand_in_pace_lock);
	waits = stream->waits && is_ahead(stream);
	pthread_mutex_unlock(&stand_in_pace_lock);
	return waits;
}

/* Advances the stream's sample count and waits for its clock to catch up.
   Playback calls this after writing. The device may hold up to ahead
   samples per channel in advance. Recording calls this before reading
   and passes zero because the samples must already be available. */
static void keep_pace(struct stand_in *stream, unsigned long samples, unsigned long ahead)
{
	const struct timespec pause = { 0, 2000000 };
	pthread_mutex_lock(&stand_in_pace_lock);
	stream->samples += samples;
	stream->ahead = ahead;
	stream->waits = 1;
	pthread_mutex_unlock(&stand_in_pace_lock);
	while (is_ahead(stream))
		nanosleep(&pause, NULL);
	pthread_mutex_lock(&stand_in_pace_lock);
	stream->waits = 0;
	pthread_mutex_unlock(&stand_in_pace_lock);
}

static int stand_in_open(struct stand_in *stream, int recording)
{
	const struct format *format = &stream->format;
	const char *file = stand_in_file(recording, format->rate, format->channels);
	if (!file || !stream->stream_name || format->format != server_s16le)
		return -1;
	stream->file = fopen(file, recording ? "rb" : "wb");
	if (!stream->file)
		return -1;
	if (recording)
		fseek(stream->file, SOUND_FILE_HEADER, SEEK_SET);
	stream->recording = recording;
	stream->rate = format->rate;
	stream->step = 2 * (unsigned long)format->channels;
	stream->start = stand_in_time();
	stream->number = stand_in_number();
	stand_in_log(stream->number, "opened", stream->recording, stream->rate, stream->step, 0, 0);
	stand_in_listed(stream, has_kept_pace);
	return 0;
}

/* ---- the loop and the connection ---- */

void *pa_mainloop_new(void) { return calloc(1, sizeof(struct stand_in)); }
void *pa_mainloop_get_api(void *loop) { return loop; }
int pa_mainloop_iterate(void *loop, int wait, int *result) { (void)loop; (void)wait; (void)result; return 0; }
void pa_mainloop_free(void *loop) { free(loop); }
void *pa_context_new(void *calls, const char *name) { return name ? calls : NULL; }
int pa_context_connect(void *connection, const char *server, int flags, const void *spawn)
{
	(void)connection; (void)server; (void)flags; (void)spawn;
	return 0;
}
int pa_context_get_state(void *connection) { (void)connection; return 4; } /* ready */
void pa_context_disconnect(void *connection) { (void)connection; }
void pa_context_unref(void *connection) { (void)connection; }

/* ---- a stream of either kind ---- */

void *pa_stream_new(void *connection, const char *name, const struct format *format, const void *map)
{
	struct stand_in *stream = (struct stand_in *)connection;
	(void)map;
	stream->stream_name = name;
	stream->format = *format;
	return stream;
}

int pa_stream_get_state(void *stream) { (void)stream; return 2; } /* ready */

void pa_stream_unref(void *unwanted)
{
	struct stand_in *stream = (struct stand_in *)unwanted;
	stand_in_listed(stream, NULL);
	if (stream->file)
	{
		stand_in_log(stream->number, "closed", stream->recording, stream->rate, stream->step, stream->taken, 0);
		fclose(stream->file);
	}
	free(stream->piece);
	stream->file = NULL;
	stream->piece = NULL;
}

/* ---- playing ---- */

int pa_stream_connect_playback(void *stream, const char *device, const void *buffer, int flags, const void *volume, void *together)
{
	(void)device; (void)buffer; (void)flags; (void)volume; (void)together;
	return stand_in_open((struct stand_in *)stream, 0);
}

size_t pa_stream_writable_size(void *stream)
{
	return ((struct stand_in *)stream)->rate * ((struct stand_in *)stream)->step;
}

int pa_stream_write(void *playing, const void *data, size_t bytes, void (*release)(void *), int64_t offset, int seek)
{
	struct stand_in *stream = (struct stand_in *)playing;
	(void)release; (void)offset; (void)seek;
	if (stream->recording)
		return -1;
	stand_in_thread_stack(stream);
	if (fwrite(data, 1, bytes, stream->file) != bytes)
		return -1;
	fflush(stream->file);
	stream->taken += bytes;
	/* a device holds 60 ms ahead */
	keep_pace(stream, bytes / stream->step, stream->rate * 60 / 1000);
	return 0;
}

/* ---- recording: pieces of the size that the stream asked for, each once it has been
   heard, first of the file and then of silence ---- */

int pa_stream_connect_record(void *recording, const char *device, const struct buffer *buffer, int flags)
{
	struct stand_in *stream = (struct stand_in *)recording;
	(void)device; (void)flags;
	stream->piece_size = buffer->fragment;
	stream->piece = (char *)malloc(stream->piece_size);
	return stream->piece ? stand_in_open(stream, 1) : -1;
}

int pa_stream_peek(void *recording, const void **piece, size_t *bytes)
{
	struct stand_in *stream = (struct stand_in *)recording;
	if (!stream->recording)
		return -1;
	if (!stream->piece_given)
	{
		size_t got;
		stand_in_thread_stack(stream);
		keep_pace(stream, stream->piece_size / stream->step, 0);
		got = fread(stream->piece, 1, stream->piece_size, stream->file);
		memset(stream->piece + got, 0, stream->piece_size - got);
		stream->piece_given = 1;
	}
	*piece = stream->piece;
	*bytes = stream->piece_size;
	return 0;
}

int pa_stream_drop(void *recording)
{
	struct stand_in *stream = (struct stand_in *)recording;
	int given = stream->piece_given;
	stream->piece_given = 0;
	return given ? 0 : -1;
}

/* ---- the sound output's questions ---- */

typedef void sink_told(void *connection, const void *sink, int last, void *data);
typedef void stream_told(void *stream, int good, void *data);

void pa_operation_unref(void *question) { (void)question; }

/* Answers the question which speakers the default device has. The stand-in
   describes no device and ends the answer at once (last is 1), so automatic
   speaker detection selects stereo. */
void *pa_context_get_sink_info_by_name(void *connection, const char *name, sink_told *told, void *data)
{
	(void)name;
	told(connection, NULL, 1, data);
	return connection;
}

void *pa_stream_update_timing_info(void *stream, stream_told *told, void *data)
{
	told(stream, 1, data);
	return stream;
}

int pa_stream_get_latency(void *playing, uint64_t *us, int *negative)
{
	const struct stand_in *stream = (const struct stand_in *)playing;
	unsigned long due = samples_due(stream), handled = stream->samples;
	*negative = 0;
	*us = handled > due ? (uint64_t)(handled - due) * 1000000 / stream->rate : 0;
	return 0;
}

void *pa_stream_drain(void *stream, stream_told *told, void *data)
{
	keep_pace((struct stand_in *)stream, 0, 0);
	told(stream, 1, data);
	return stream;
}

#endif
