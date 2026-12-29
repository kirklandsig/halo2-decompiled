/* port: a stand-in for the host's sound library, so that no test touches a real
   microphone or loudspeaker. A recording stream gives a sound file once and then
   silence; a playing stream writes what it gets to a file, with no header. Both
   keep the pace of a real device, by the PC's clock or by a test's own
   (stand_in_go_on). The tests of the sound headset use it
   (online_native_test.cpp, online_windows_test.c). It also stands in for the
   sound output of a whole game.

   Each host's part is in a file of its own:
   - online_native_test_server_posix.h: the sound server's client library, with the
     calls that voice_sound_posix.c and port/sound's output make. A test runs with it
     in front of the host's library of the same name, or names it in the settings of
     the headset and of the sound output.
   - online_native_test_server_windows.h: the multimedia library's wave devices.
     It is a library of its own name, which a test names in the same settings.

   What the tests set, in the environment:
   - PORT_TEST_SERVER_SPOKEN: the file a recording stream gives.
   - PORT_TEST_SERVER_HEARD: where a playing stream of the headset's form (8,000
     samples a second, one channel) writes.
   - PORT_TEST_SERVER_PLAYED: where one of any other form writes, which is the sound
     output's. A stream whose file is not named cannot be made.
   - PORT_TEST_SERVER_LOG: a file that gets a line for each stream opened and one
     for each closed. One count numbers them all, so the file shows which users
     one copy of the library served.
   - PORT_TEST_SERVER_STACKS, on a POSIX host: a file that gets a line for each
     stream at its first read or write, with the size of the alternate signal stack
     of the thread that made it: what that thread has for a fault's report.
   - PORT_TEST_SERVER_OVERFLOW, on a POSIX host: "recording" or "playing". A stream
     of that kind runs its thread's stack out at its first read or write, which shows
     how a stack overflow on that thread ends the program.
   - PORT_TEST_WAVE_GONE, on Windows: no new device opens while it is set.
     "refuse" is a headset pulled out, "stuck" a driver that hangs.
     A device that hangs stays hung after the setting clears
     (online_native_test_server_windows.h says what each does). */
#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SOUND_FILE_HEADER 44           /* bytes in front of the samples of the file that is spoken */

/* one count of the streams or devices opened in the process, and the lock of the
   count and of the log */
static pthread_mutex_t stand_in_count_lock = PTHREAD_MUTEX_INITIALIZER;
static int stand_in_opened;

static int stand_in_number(void)
{
	int number;
	pthread_mutex_lock(&stand_in_count_lock);
	number = ++stand_in_opened;
	pthread_mutex_unlock(&stand_in_count_lock);
	return number;
}

/* one line of the log: the number, opened or closed, the kind, the form (step: the
   bytes of one sample of every channel), the bytes handed over (writes only on
   POSIX) and the pauses */
static void stand_in_log(int number, const char *what, int recording, unsigned long rate, unsigned long step,
	unsigned long taken, unsigned long pauses)
{
	const char *name = getenv("PORT_TEST_SERVER_LOG");
	FILE *log;
	if (!name || !*name)
		return;
	pthread_mutex_lock(&stand_in_count_lock);
	log = fopen(name, "a");
	if (log)
	{
		fprintf(log, "device %d %s: %s, %lu a second, %lu channel%s, %lu bytes, %lu pauses\n", number, what,
			recording ? "recording" : "playing", rate, step / 2, step == 2 ? "" : "s", taken, pauses);
		fclose(log);
	}
	pthread_mutex_unlock(&stand_in_count_lock);
}

/* ---- the streams' clock ----
   The streams follow the PC's clock until a test takes control.
   Then only stand_in_go_on advances the clock. It waits for exactly
   the requested number of streams to finish everything due or for
   a minute to pass. This lets a test time its blocks even on a busy PC. */

#define STAND_IN_STREAMS 4

/* whether a stream has handled all that is due and waits for a later time */
typedef int stand_in_waits(void *stream);

static pthread_mutex_t stand_in_clock_lock = PTHREAD_MUTEX_INITIALIZER;
static int stand_in_tests_clock;       /* a test moves the clock */
static long long stand_in_moment;      /* nanoseconds: the test's time, or how far the PC's clock is ahead of the streams' */
static struct { void *stream; stand_in_waits *waits; } stand_in_streams[STAND_IN_STREAMS];

static long long stand_in_pc_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000000000 + now.tv_nsec;
}

/* the streams' time, in nanoseconds */
static long long stand_in_time(void)
{
	long long now;
	pthread_mutex_lock(&stand_in_clock_lock);
	now = stand_in_tests_clock ? stand_in_moment : stand_in_pc_time() - stand_in_moment;
	pthread_mutex_unlock(&stand_in_clock_lock);
	return now;
}

/* puts an open stream in the list if there is room, or with waits NULL takes it out */
static void stand_in_listed(void *stream, stand_in_waits *waits)
{
	int i;
	pthread_mutex_lock(&stand_in_clock_lock);
	for (i = 0; i < STAND_IN_STREAMS && stand_in_streams[i].stream != (waits ? NULL : stream); i++)
		;
	if (i < STAND_IN_STREAMS)
	{
		stand_in_streams[i].stream = waits ? stream : NULL;
		stand_in_streams[i].waits = waits;
	}
	pthread_mutex_unlock(&stand_in_clock_lock);
}

/* Gives the streams' clock to the test (1) or back to the PC (0). With 1 it stands
   still from now on, for stand_in_go_on to move. With 0 it goes on from there with
   the PC's, so that a stream which is to end does not wait for ever. */
void stand_in_clock(int own)
{
	long long now = stand_in_time();
	pthread_mutex_lock(&stand_in_clock_lock);
	stand_in_moment = own ? now : stand_in_pc_time() - now;
	stand_in_tests_clock = own;
	pthread_mutex_unlock(&stand_in_clock_lock);
}

static int stand_in_waiting_count_matches(int streams)
{
	int i, waiting = 0;
	for (i = 0; i < STAND_IN_STREAMS; i++)
	{
		void *stream;
		stand_in_waits *waits;
		pthread_mutex_lock(&stand_in_clock_lock);
		stream = stand_in_streams[i].stream;
		waits = stand_in_streams[i].waits;
		pthread_mutex_unlock(&stand_in_clock_lock);
		waiting += stream && waits(stream);
	}
	return waiting == streams;
}

/* Advances the test clock by milliseconds. Returns 0 when exactly the
   requested number of streams report that they have handled everything due.
   Other open streams may still be working. Returns -1 after a minute if
   the count never matches. */
int stand_in_go_on(int milliseconds, int streams)
{
	const struct timespec pause = { 0, 300000 };       /* 0.3 ms between checks */
	const long long deadline = stand_in_pc_time() + 60000000000LL;
	pthread_mutex_lock(&stand_in_clock_lock);
	stand_in_moment += (long long)milliseconds * 1000000;
	pthread_mutex_unlock(&stand_in_clock_lock);
	while (!stand_in_waiting_count_matches(streams))
	{
		if (stand_in_pc_time() > deadline)
			return -1;
		nanosleep(&pause, NULL);
	}
	return 0;
}

/* the file a stream of this form reads or writes: the headset's form
   (8,000 a second, one channel) the headset's files, any other the sound
   output's (playing only); NULL when the form is not one of those or the
   file is not named */
static const char *stand_in_file(int recording, unsigned long rate, unsigned long channels)
{
	const char *name;
	int headset = channels == 1 && rate == 8000;
	if (channels < 1 || channels > 2 || rate < 8000 || rate > 192000 || (!headset && recording))
		return NULL;
	name = getenv(recording ? "PORT_TEST_SERVER_SPOKEN" : headset ? "PORT_TEST_SERVER_HEARD" : "PORT_TEST_SERVER_PLAYED");
	return name && *name ? name : NULL;
}

#ifdef _WIN32
#include "online_native_test_server_windows.h"
#else
#include "online_native_test_server_posix.h"
#endif

#else

/* an empty file is not valid C */
typedef int port_online_native_test_server_offline;

#endif
