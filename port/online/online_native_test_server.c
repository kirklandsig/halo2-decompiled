/* port: a stand-in for the host's sound library, so that no test touches a real
   microphone or loudspeaker. A recording stream gives a sound file once and then
   silence; a playing stream writes what it gets to a file, with no header. Both
   keep the pace of a real device. The tests of the sound headset use it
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
   - PORT_TEST_WAVE_GONE, on Windows: a device that goes away, while it is set.
     "refuse" is a headset pulled out, "stuck" a driver that hangs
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
