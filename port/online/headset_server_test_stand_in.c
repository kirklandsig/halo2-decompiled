/* port: a stand-in for the client library of a desktop's sound server, for
   headset_server_test.c: the server is not there at first, comes, goes away
   and comes back, each when both of the headset's threads have done with what was
   before, so a busy PC changes nothing. The microphone hears a room that hums and nobody who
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

/* The server changes state as the microphone and earpiece threads make progress.
   It appears after both threads fail to connect. It goes away after each stream
   handles at least a second of sound. It returns after both threads notice
   that it is gone. The threads can reach each point at different times. */
enum { not_there, there, went, back };
static pthread_mutex_t server_lock = PTHREAD_MUTEX_INITIALIZER;
static int server;
static int in_vain, found_gone;      /* of the two threads */
enum { long_enough = 1000 };         /* milliseconds */
int stand_in_milliseconds[2][2];     /* [play, record][before it went, after it came back] */
int stand_in_open, stand_in_asked;
/* Delays the first connection replies until headset_server_test.c sets
   stand_in_game_goes_on or 20 seconds pass. The test checks stand_in_answers
   before it sets the signal. A reply by then shows that the game waited
   for the server. */
int stand_in_game_goes_on, stand_in_answers;
static const double answers_after = 20;

/* eight samples a millisecond, of two bytes; the device holds 60 ms to play, and
   records in pieces of 30, every tenth of which is a hole */
enum { bytes_a_millisecond = 16, ahead = 60, piece = 30, piece_samples = piece * 8, hole_every = 10 };

/* the hum, 38 decibels: no two samples in a row are the same (headset_server_test.c
   looks for the order) */
const short stand_in_hum[] = { 75, -75, 80, -80, 70, -70, 0 };

/* a main loop, its connection and its stream are the same record */
struct stand_in
{
	int connection, stream;      /* how far each is, in the library's numbers */
	int record;
	double opened;
	int found;                   /* where the server was when it opened */
	long handled;                /* milliseconds played or recorded so far */
	int pieces;
	int given;                   /* a piece is at hand and not dropped yet */
	unsigned long hummed;
	short samples[piece_samples];
};
enum { connecting = 1, connected = 4, connection_failed = 5 };
enum { stream_ready = 2 };

static int server_is(void)
{
	return __atomic_load_n(&server, __ATOMIC_ACQUIRE);
}

/* Counts a thread that reaches this stage of the test.
   The second arrival changes the server state to next. */
static void one_of_two(int *threads, int next)
{
	pthread_mutex_lock(&server_lock);
	if (++*threads == 2)
		__atomic_store_n(&server, next, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&server_lock);
}

static int gone(const struct stand_in *s)
{
	return s->found == there && server_is() != there;
}

static void count(const struct stand_in *s, long milliseconds)
{
	pthread_mutex_lock(&server_lock);
	stand_in_milliseconds[s->record][s->found == back] += (int)milliseconds;
	if (server == there && stand_in_milliseconds[0][0] >= long_enough && stand_in_milliseconds[1][0] >= long_enough)
		__atomic_store_n(&server, went, __ATOMIC_RELEASE);
	pthread_mutex_unlock(&server_lock);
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
		if (server_is() == not_there)
		{
			double asked = now();
			while (!__atomic_load_n(&stand_in_game_goes_on, __ATOMIC_ACQUIRE) && now() - asked < answers_after)
				usleep(2000);
			__sync_fetch_and_add(&stand_in_answers, 1);
			s->connection = connection_failed;
			one_of_two(&in_vain, there);
			return 1;
		}
		s->opened = now();
		s->found = server_is();
		s->connection = s->found == went ? connection_failed : connected;
		return 1;
	}
	if (gone(s))
	{
		if (s->connection != connection_failed)
			one_of_two(&found_gone, back);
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
	const size_t hum_samples = sizeof(stand_in_hum) / sizeof(stand_in_hum[0]);
	int hole = s->pieces % hole_every == hole_every - 1;
	int i;
	*data = NULL;
	*size = 0;
	if (!s->given && (due(s) < piece || gone(s)))
		return 0;
	if (!s->given && !hole)
		for (i = 0; i < piece_samples; i++)
			s->samples[i] = stand_in_hum[s->hummed++ % hum_samples];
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
