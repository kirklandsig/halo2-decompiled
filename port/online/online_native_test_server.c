/* port: a stand-in for the host's sound library, for the sound headset's
   test (online_native_test.cpp), so the test never touches a real
   microphone or loudspeaker. A recording stream gives the sound file
   PORT_TEST_SERVER_SPOKEN once, then silence; a playing stream writes
   what it gets to the file PORT_TEST_SERVER_HEARD, with no header; both
   keep the pace of a real device. Without those settings there is no
   sound (a stream cannot be made).
   - On a POSIX host it stands in for the sound server's library:
     build_test.py builds it as libpulse-simple.so.0 and the test runs
     with it in front of the host's. It takes the four calls voice_sound.c
     makes, and the drain port/sound's pulse.c makes as well.
   - On Windows it stands in for the multimedia library's wave devices
     (the 13 calls voice_sound_windows.c makes): build_test.py builds it
     as a library of its own name, which the test's run names in
     PORT_ONLINE_HEADSET_LIBRARY. A thread marks each block as done when
     its time has come, as the system does.
   - On Windows it also takes the sound device's output (port/sound's
     output_windows.c: its six playing calls and the pause and restart,
     16-bit samples of one or two channels at any rate), so that one copy
     of this library can serve the sound output and the headset of one
     program at once (system_link_game_test.py --host-sound names it in
     both settings). A paused device's clock stands still.
   - On Windows its devices can go away as real ones do, while
     PORT_TEST_WAVE_GONE is set (online_windows_test.c sets and clears it
     as it goes): "refuse", the headset pulled out: no device opens, and an
     open one refuses the next block; "stuck", a driver that hangs: no
     device opens, no block comes back, and the reset, the unprepare and
     the close fail. The blocks a stuck device kept are written to and
     marked as done once the setting is cleared, long after its user let it
     go: a user that had freed them shows it.
   - On both hosts, a playing stream of any other form than the
     headset's (the sound output's: port/sound's pulse.c on a POSIX host,
     output_windows.c on Windows) writes what it gets to the file
     PORT_TEST_SERVER_PLAYED, with no header. With PORT_TEST_SERVER_LOG
     set, every stream or device opened in the process is numbered by one
     count and listed in that file, a line at its open and one at its
     close, so the file shows which users one copy of the library
     served.
   - On a POSIX host the stream calls run on the threads
     voice_sound.c starts, so here a test sees what such a thread has for
     a fault's report. With PORT_TEST_SERVER_STACKS naming a file, each
     stream adds a line to it at its first read or write: the size of the
     alternate signal stack its calling thread has then (0 for none). With
     PORT_TEST_SERVER_OVERFLOW set to "recording" or "playing", a stream
     of that kind runs its calling thread's stack out at its first read
     or write, so a run can show how a stack overflow on that thread ends
     the program. */
#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- both hosts: one count of the streams or devices opened in the
   process, and their log (PORT_TEST_SERVER_LOG) ---- */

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

/* one line: the number, opened or closed, the kind, the form, the bytes
   handed over and the pauses */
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
