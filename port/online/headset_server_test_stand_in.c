/* port: Simulates the desktop sound server's client library for headset_server_test.c.
   Start at pa_mainloop_iterate for connection changes, count for outages
   and pa_stream_peek for microphone input.

   The server starts late, goes away, comes back, stops answering and resumes.
   The test uses the headset threads' progress to time these changes so it
   can run on a busy PC. The microphone picks up a hum and no speech, so
   the headset should send nothing. Each piece of sound spans a fractional
   number of headset blocks. Some pieces contain no samples. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "headset_server_test_states.h"

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* The server changes state as the microphone and earpiece threads make progress.
   It appears after two failed connection attempts. It goes away after each
   stream handles at least a second of sound. It returns after both threads
   notice that it is gone. After each stream handles another second of sound,
   the server keeps its connections but stops answering. It resumes once both
   threads release their streams. The threads can reach each point at different
   times. */
static pthread_mutex_t server_lock = PTHREAD_MUTEX_INITIALIZER;
int stand_in_server;                 /* headset_server_test.c lets it stand still once more */
static int in_vain, found_gone, let_go;      /* of the two threads */
enum { long_enough = 1000 };         /* milliseconds */
int stand_in_milliseconds[DIRECTIONS][PERIODS];
/* A wait without an end for the server that stands still ends after 20 seconds all the same,
   so that the test does. It is noted here. */
int stand_in_waited_without_end;
static const double stands_still_most = 20;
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

/* the hum, about 37 decibels: no two samples in a row are the same (headset_server_test.c
   looks for the order) */
const short stand_in_hum[] = { 75, -75, 80, -80, 70, -70, 0 };

/* a main loop, its connection and its stream are the same record */
struct stand_in
{
	int connection, stream;      /* how far each is, in the library's numbers */
	int record;                  /* PLAYBACK or RECORDING */
	double asked, opened, told;  /* told: the server's last word of new sound or of room */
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
	return __atomic_load_n(&stand_in_server, __ATOMIC_ACQUIRE);
}

static void server_becomes(int next)
{
	__atomic_store_n(&stand_in_server, next, __ATOMIC_RELEASE);
}

/* Counts a thread that reaches this stage of the test.
   The second arrival changes the server state to next. */
static void one_of_two(int *threads, int next)
{
	pthread_mutex_lock(&server_lock);
	if (++*threads == 2)
		server_becomes(next);
	pthread_mutex_unlock(&server_lock);
}

static int gone(const struct stand_in *s)
{
	return s->found == THERE && server_is() != THERE;
}

/* Counts sound by the period in which its stream was opened. Once both threads have enough of one period,
   the server goes away in the first and stands still in the second. */
static void count(const struct stand_in *s, long milliseconds)
{
	const int period = s->found == THERE ? BEFORE_OUTAGE : s->found == BACK ? AFTER_OUTAGE : AFTER_STANDSTILL;
	int enough;
	pthread_mutex_lock(&server_lock);
	stand_in_milliseconds[s->record][period] += (int)milliseconds;
	enough = stand_in_milliseconds[PLAYBACK][period] >= long_enough &&
		stand_in_milliseconds[RECORDING][period] >= long_enough;
	if (enough && server_is() == THERE)
		server_becomes(WENT);
	else if (enough && server_is() == BACK && period == AFTER_OUTAGE)
		server_becomes(STANDS_STILL);
	pthread_mutex_unlock(&server_lock);
}

/* A turn of the loop while the server stands still. Returns WAIT. Without WAIT there is nothing to do.
   With it the turn waits until the server goes on, as the real library does. After stands_still_most
   seconds it gives up, notes that in stand_in_waited_without_end and lets the server go on. */
static int turn_in_standstill(int wait)
{
	double began = now();
	while (wait && server_is() == STANDS_STILL && now() - began < stands_still_most)
		usleep(2000);
	if (wait && server_is() == STANDS_STILL)
	{
		__atomic_store_n(&stand_in_waited_without_end, 1, __ATOMIC_RELEASE);
		server_becomes(GOES_ON);
	}
	return wait;
}

struct stand_in *pa_mainloop_new(void) { return calloc(1, sizeof(struct stand_in)); }
struct stand_in *pa_mainloop_get_api(struct stand_in *s) { return s; }
/* Frees the record. Counts a thread that lets go of the connection it had when the server first stood still.
   After the second thread the server goes on. */
void pa_mainloop_free(struct stand_in *s)
{
	if (s->found == BACK && server_is() == STANDS_STILL)
		one_of_two(&let_go, GOES_ON);
	free(s);
}
struct stand_in *pa_context_new(struct stand_in *s, const char *name) { (void)name; return s; }
int pa_context_get_state(struct stand_in *s) { return s->connection; }
void pa_context_disconnect(struct stand_in *s) { (void)s; }
void pa_context_unref(struct stand_in *s) { (void)s; }

int pa_context_connect(struct stand_in *s, const char *server, int flags, const void *spawn)
{
	(void)server; (void)flags; (void)spawn;
	__sync_fetch_and_add(&stand_in_asked, 1);
	s->connection = connecting;
	s->asked = now();
	return 0;
}

/* Returns 1 to simulate a server event. The caller checks separately
   for microphone input or room for playback.
   If wait is set, the call sleeps for 5 ms first. Otherwise it returns
   0 if less than 5 ms has passed since the last event. */
static int turn_with_server(struct stand_in *s, int wait)
{
	static const double word_every = 0.005;
	if (wait)
		usleep(5000);
	else if (now() - s->told < word_every)
		return 0;
	s->told = now();
	return 1;
}

/* runs one turn of the main loop. It updates the connection when the server
   answers a connection attempt or goes away. */
int pa_mainloop_iterate(struct stand_in *s, int wait, int *result)
{
	(void)result;
	if (server_is() == STANDS_STILL)
		return turn_in_standstill(wait);
	if (s->connection == connecting)
	{
		if (server_is() == NOT_THERE)
		{
			while (!__atomic_load_n(&stand_in_game_goes_on, __ATOMIC_ACQUIRE) && now() - s->asked < answers_after)
			{
				if (!wait)
					return 0;
				usleep(2000);
			}
			__sync_fetch_and_add(&stand_in_answers, 1);
			s->connection = connection_failed;
			one_of_two(&in_vain, THERE);
			return 1;
		}
		s->opened = now();
		s->found = server_is();
		s->connection = s->found == WENT ? connection_failed : connected;
		return 1;
	}
	if (gone(s))
	{
		if (s->connection != connection_failed)
			one_of_two(&found_gone, BACK);
		s->connection = connection_failed;
		return 1;
	}
	return turn_with_server(s, wait);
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
	s->record = RECORDING;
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
	long room = server_is() == STANDS_STILL ? 0 : due(s) + ahead;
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
	if (!s->given && (due(s) < piece || gone(s) || server_is() == STANDS_STILL))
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
