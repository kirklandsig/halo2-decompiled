/* port: a stand-in for the client library of a desktop's sound server, for
   headset_server_test.c: the server is not there at first, comes, goes away
   and comes back. The microphone hears a room that hums and nobody who
   speaks, so nothing is ever to be sent. It gives what it hears in pieces that are
   no multiple of the headset's blocks, now and then with a hole between them. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* the server's times in seconds, from the first time it was asked for; and
   how long it takes over an answer until it has come. The microphone's and the
   earpiece's threads may ask at the same moment */
static const double comes = 1, goes = 4, comes_back = 5;
enum { first_answer_us = 600000 };
static double begun;
static pthread_once_t asked_first = PTHREAD_ONCE_INIT;
int stand_in_milliseconds[2][2];     /* [play, record][before it went, after it came back] */
int stand_in_open, stand_in_asked;

/* eight samples a millisecond, of two bytes; the device holds 60 ms to play, and
   records in pieces of 30, every tenth of which is a hole */
enum { bytes_a_millisecond = 16, ahead = 60, piece = 30, piece_samples = piece * 8, hole_every = 10 };

/* the hum, 38 decibels: no two samples in a row are the same (headset_server_test.c
   looks for the order) */
const short stand_in_hum[7] = { 75, -75, 80, -80, 70, -70, 0 };

/* a main loop, its connection and its stream are the same record */
struct stand_in
{
	int connection, stream;      /* how far each is, in the library's numbers */
	int record;
	double opened;
	long handled;                /* milliseconds played or recorded so far */
	int pieces;
	int given;                   /* a piece is at hand and not dropped yet */
	unsigned long hummed;
	short samples[piece_samples];
};
enum { connecting = 1, connected = 4, connection_failed = 5 };
enum { stream_ready = 2 };

static void begin(void)
{
	begun = now();
}

static int gone(const struct stand_in *s)
{
	return now() - begun > goes && s->opened - begun < comes_back;
}

static void count(const struct stand_in *s, long milliseconds)
{
	__sync_fetch_and_add(&stand_in_milliseconds[s->record][now() - begun > goes], (int)milliseconds);
}

struct stand_in *pa_mainloop_new(void) { return calloc(1, sizeof(struct stand_in)); }
struct stand_in *pa_mainloop_get_api(struct stand_in *s) { return s; }
void pa_mainloop_free(struct stand_in *s) { free(s); }
struct stand_in *pa_context_new(struct stand_in *s, const char *name) { (void)name; return s; }
int pa_context_get_state(struct stand_in *s) { return s->connection; }
void pa_context_disconnect(struct stand_in *s) { (void)s; }
void pa_context_unref(struct stand_in *s) { (void)s; }

int pa_context_connect(struct stand_in *s, const char *server, int flags, const void *spawn)
{
	(void)server; (void)flags; (void)spawn;
	__sync_fetch_and_add(&stand_in_asked, 1);
	pthread_once(&asked_first, begin);
	s->connection = connecting;
	return 0;
}

/* runs one turn of the main loop. It updates the connection when the server
   answers a connection attempt or goes away. */
int pa_mainloop_iterate(struct stand_in *s, int wait, int *result)
{
	(void)result;
	if (s->connection == connecting)
	{
		if (now() - begun < comes)
		{
			usleep(first_answer_us);
			s->connection = connection_failed;
			return 1;
		}
		s->opened = now();
		s->connection = gone(s) ? connection_failed : connected;
		return 1;
	}
	if (gone(s))
	{
		s->connection = connection_failed;
		return 1;
	}
	if (wait)
		usleep(5000);
	return wait;
}

struct stand_in *pa_stream_new(struct stand_in *s, const char *name, const void *format, const void *map)
{
	(void)name; (void)format; (void)map;
	__sync_fetch_and_add(&stand_in_open, 1);
	return s;
}

void pa_stream_unref(struct stand_in *s)
{
	(void)s;
	__sync_fetch_and_sub(&stand_in_open, 1);
}

int pa_stream_get_state(struct stand_in *s) { return s->stream; }

int pa_stream_connect_playback(struct stand_in *s, const char *device, const void *buffer, int flags, const void *volume,
	void *together)
{
	(void)device; (void)buffer; (void)flags; (void)volume; (void)together;
	s->stream = stream_ready;
	return 0;
}

int pa_stream_connect_record(struct stand_in *s, const char *device, const void *buffer, int flags)
{
	(void)device; (void)buffer; (void)flags;
	s->record = 1;
	s->stream = stream_ready;
	return 0;
}

/* how many milliseconds the device's clock is past what was handled */
static long due(const struct stand_in *s)
{
	return (long)((now() - s->opened) * 1000) - s->handled;
}

size_t pa_stream_writable_size(struct stand_in *s)
{
	long room = due(s) + ahead;
	return room > 0 ? (size_t)(room < ahead ? room : ahead) * bytes_a_millisecond : 0;
}

int pa_stream_write(struct stand_in *s, const void *data, size_t size, void (*release)(void *), int64_t offset, int seek)
{
	(void)data; (void)release; (void)offset; (void)seek;
	s->handled += (long)size / bytes_a_millisecond;
	count(s, (long)size / bytes_a_millisecond);
	return 0;
}

int pa_stream_peek(struct stand_in *s, const void **data, size_t *size)
{
	int hole = s->pieces % hole_every == hole_every - 1;
	int i;
	*data = NULL;
	*size = 0;
	if (!s->given && (due(s) < piece || gone(s)))
		return 0;
	if (!s->given && !hole)
		for (i = 0; i < piece_samples; i++)
			s->samples[i] = stand_in_hum[s->hummed++ % 7];
	s->given = 1;
	*data = hole ? NULL : s->samples;
	*size = sizeof(s->samples);
	return 0;
}

int pa_stream_drop(struct stand_in *s)
{
	if (!s->given)
		return -1;
	s->given = 0;
	s->pieces++;
	s->handled += piece;
	count(s, piece);
	return 0;
}
