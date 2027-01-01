/* port/runtime/windows/host_layer_test.c tests the C and POSIX calls that
   host_windows.h provides for the port's host code on Windows.

   Start at main at the end of this file for the order of the tests.
   test_files groups the file tests. test_strict_system groups the extra
   file tests that simulate Windows behavior under Wine. With
   HALO2_PORT_TEST_MODE set to "message", the regular Windows build runs
   only test_message, which checks the system's own message window.

   Its parts, each included below:
     host_layer_test_c_library.h  numbers, prints, strings, the time
     host_layer_test_files.h      files and folders: names of every kind
                                  (test_unusual_folder_names), reads, writes, times
     host_layer_test_names.h      full tables, streams, renames, threads at
                                  one name
     host_layer_test_threads.h    threads, mutexes, conditions, waits, clocks
     host_layer_test_libraries.h  libraries loaded at run time
     host_layer_test_windows.h    Windows's paths, thread ids, message window
     host_layer_test_strict.h     what a real Windows refuses

   It is plain host C, as the graphics and sound devices' files are, and
   includes the same headers they do: on Linux those are the system's, so
   the run there shows that each check asks for what C and POSIX really do;
   on Windows this folder follows port/platform on the include path, so each
   header is the stand-in that leads to host_windows.h, and the same checks
   run on the host layer (port/runtime/test.py builds and runs both; the
   Windows one under Wine). TEST_CHECK prints "PASS <call> <what>" or
   "FAIL <call> <what> (line <number>)". HALO2_PORT_ROOT names a folder the
   test may write in, with test.py's files of known times in its times folder.

   For Windows this one file is also a small library of its own: built
   with PORT_HOST_LAYER_LIBRARY (test.py links that as
   port_host_layer_library.dll, beside the test program) it holds a
   standard call exported under its plain name, as a Windows library's
   calls usually are, and a word in which its entry point keeps the error
   mode of the thread that loaded it, and a stand-in for one of the
   system's wave calls (waveOutOpen), through which the test checks the
   host layer's wave loader (host_wave.h) with a library that has only
   that one wave call. The test loads it with dlopen by its file name.

   The Windows program is built twice. The second one, with
   PORT_STRICT_SYSTEM, has the host layer built over strict_system.c: a
   Windows that refuses what the real one refuses and Wine lets pass (long
   paths, a file another program holds). It also ends waits early. Every
   check must pass there too, and a few more ask how the layer met them. */

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <dirent.h> /* on Windows host_windows.h has the folder calls */
#include <sys/resource.h>
#endif

#if defined(_WIN32) && defined(PORT_HOST_LAYER_LIBRARY)

/* ---- the test's own library ---- */

__declspec(dllimport) unsigned long __stdcall GetThreadErrorMode(void);

unsigned long port_library_mode = 0xfffffffful;

int __stdcall port_library_sum(int a, int b)
{
	return a + b;
}

/* the stand-in wave call: a device named 0x1234 and the result 7 */
unsigned int __stdcall port_library_wave_open(void **device, unsigned int which, const void *format,
	unsigned long notice, unsigned long word, unsigned long flags)
{
	(void)which;
	(void)format;
	(void)notice;
	(void)word;
	(void)flags;
	*device = (void *)0x1234;
	return 7;
}

/* Save the loading thread's error mode when the library loads into
   a program (reason 1). Always return 1 for success. */
int __stdcall port_library_entry(void *library, unsigned long reason, void *reserved)
{
	(void)library;
	(void)reserved;
	if (reason == 1)
		port_library_mode = GetThreadErrorMode();
	return 1;
}

#else

#ifdef _WIN32
int __cdecl _access(const char *path, int mode); /* test_root.h's */
int __cdecl _dup(int handle);
#define dup(handle) _dup(handle)
#endif
#include "../test_root.h"

static int test_failures;

#define TEST_CHECK(call, what, condition) \
	do { \
		if (condition) \
			printf("PASS %s %s\n", call, what); \
		else \
		{ \
			printf("FAIL %s %s (line %d)\n", call, what, __LINE__); \
			test_failures++; \
		} \
	} while (0)

/* values the compiler cannot fold away */
static volatile double g_half = 0.5, g_two = 2.0, g_zero = 0.0;
static volatile float g_halff = 0.5f, g_twof = 2.0f;

/* a lock for shared data in several thread and file tests */
static pthread_mutex_t g_guard = PTHREAD_MUTEX_INITIALIZER;

/* Start count threads and wait for all the threads that start to finish.
   The caller must request at most eight threads. The first, third and
   subsequent odd-numbered attempts use routine. The others use other.
   Return the number of threads that started. */
static int run_threads(int count, void *(*routine)(void *), void *(*other)(void *))
{
	pthread_t threads[8];
	int i, started = 0;
	for (i = 0; i < count; i++)
		if (pthread_create(&threads[started], NULL, i % 2 ? other : routine, NULL) == 0)
			started++;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	return started;
}

/* Set a deadline 60 ms ahead on the clock the wait uses. */
static struct timespec wait_deadline(clockid_t clock)
{
	struct timespec deadline;
	clock_gettime(clock, &deadline);
	deadline.tv_nsec += 60 * 1000000L;
	if (deadline.tv_nsec >= 1000000000L)
	{
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000L;
	}
	return deadline;
}

/* Returns the seconds between two readings of the steady clock. */
static double seconds_between(const struct timespec *from, const struct timespec *to)
{
	return (double)(to->tv_sec - from->tv_sec) + (double)(to->tv_nsec - from->tv_nsec) / 1e9;
}

/* Return true once the chosen clock reaches the deadline. */
static int is_past(clockid_t clock, const struct timespec *deadline)
{
	struct timespec now;
	clock_gettime(clock, &now);
	return now.tv_sec > deadline->tv_sec || (now.tv_sec == deadline->tv_sec && now.tv_nsec >= deadline->tv_nsec);
}

#include "host_layer_test_c_library.h"
#include "host_layer_test_files.h"
#include "host_layer_test_names.h"
#include "host_layer_test_threads.h"
#include "host_layer_test_libraries.h"
#ifdef _WIN32
#include "host_layer_test_windows.h"
#endif
#ifdef PORT_STRICT_SYSTEM
#include "host_layer_test_strict.h"
#endif

/* Report that the exit handler runs. Use write so the line does not
   wait in a buffer that the C library empties after this handler returns. */
static void at_exit(void)
{
	static const char line[] = "PASS atexit the routine runs on the way out\n";
	fflush(NULL);
	if (write(1, line, sizeof(line) - 1) < 0)
		return;
}

static void test_files(const char *root)
{
	char first[1024], second[1024], folder[1024];
	snprintf(first, sizeof(first), "%s/host_layer_first.txt", root);
	snprintf(second, sizeof(second), "%s/host_layer_second.txt", root);
	test_long_text(first);
	test_bytes(first);
	test_moved_file(first, second);
	test_write_at(second);
	test_read_at(second);
#ifdef _WIN32
	test_host_read_at(second);
#endif
	test_file_kinds(root, second);
	test_file_times(root);
	TEST_CHECK("remove", "deletes a file", remove(second) == 0 && fopen(second, "r") == NULL);
	TEST_CHECK("remove", "fails for a file that is not there", remove(second) != 0);
	test_unusual_folder_names(root);
	test_deleted_open_file(root);
	test_write_protected_file(root);
	test_file_length(root);
	/* these in a folder of their own, so what they leave shows */
	snprintf(folder, sizeof(folder), "%s/in_use", root);
	mkdir(folder, 0777);
	test_full_tables(folder);
	test_streams(folder);
	test_renames(folder);
	test_names_from_threads(folder);
	TEST_CHECK("rmdir", "nothing is left of all these in their folder", count_names(folder) == 0 && rmdir(folder) == 0);
}

int main(void)
{
	const char *root = getenv("HALO2_PORT_ROOT");
	static const struct timespec moment = {0, 50 * 1000000L};
#if defined(_WIN32) && !defined(PORT_STRICT_SYSTEM)
	if (getenv("HALO2_PORT_TEST_MODE") && strcmp(getenv("HALO2_PORT_TEST_MODE"), "message") == 0)
		return test_message();
#endif
	test_own_root();
	atexit(at_exit);
	if (strlen(root) > 900)
	{
		printf("FAIL rename HALO2_PORT_ROOT is too long for the names of this test\n");
		return 1;
	}
	test_math();
	test_standard_output();
	test_standard_error();
	test_float_environment();
	test_strings();
	test_environment();
	test_time();
	test_prints();
	test_files(root);
#ifdef PORT_STRICT_SYSTEM
	test_strict_system(root);
	test_strict_text_window();
	test_strict_language();
	test_strict_clock();
	test_strict_message();
#endif
#ifdef _WIN32
	test_wide_names();
#endif
#ifdef PORT_STRICT_SYSTEM
	port_strict_early = 1;
#endif
	test_timed_wait();
	test_steady_waits();
	test_sleeps();
#ifdef PORT_STRICT_SYSTEM
	port_strict_early = 0;
#endif
	test_mutex();
#ifdef _WIN32
	test_thread_ids();
	test_joined_threads();
	test_no_clock_without_thread();
#endif
	test_condition();
	test_items_of_eight_threads();
	test_first_call_of_eight_threads();
	test_joined_and_detached_threads();
	test_clock_of_a_gone_thread();
	test_system_numbers();
	test_thread_clocks();
	test_library();
	test_no_library(root);
#ifdef _WIN32
	test_own_library();
	test_wave_calls();
#endif
	/* the detached thread's last steps before the way out */
	nanosleep(&moment, NULL);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

#endif
