/* port/runtime/windows/host_layer_test.c: tests of the C and POSIX calls the port's
   host code is written against, as host_windows.h gives them on Windows.
   It is plain host C, as the graphics and sound devices' files are, and
   includes the same headers they do: on Linux those are the system's, so
   the run there shows that each check asks for what C and POSIX really do;
   on Windows this folder comes first on the include path, so each
   header is the stand-in that leads to host_windows.h, and the same checks
   run on the host layer (port/runtime/test.py builds and runs both; the
   Windows one under Wine). Each check prints "PASS <call> <what>" or
   "FAIL <call> <what>". HALO2_PORT_ROOT names a folder the test may write
   in, with test.py's files of known times in its times folder.

   For Windows this one file is also a small library of its own: built
   with PORT_HOST_LAYER_LIBRARY (test.py links that as
   port_host_layer_library.dll, beside the test program) it holds a
   standard call exported under its plain name, as a Windows library's
   calls usually are, and a word in which its entry point keeps the error
   mode of the thread that loaded it, and a stand-in for one of the
   system's wave calls (waveOutOpen), through which the test checks the
   host layer's wave loader (host_wave.h) with a library that has only
   that call. The test loads it with dlopen by its file name. */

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

/* the library's entry point: reason 1 is the load into a program */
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
/* the calling thread's error mode, for the checks of dlopen */
__declspec(dllimport) unsigned long __stdcall GetThreadErrorMode(void);
__declspec(dllimport) int __stdcall SetThreadErrorMode(unsigned long mode, unsigned long *before);
/* a thread by its id, and a look at whether it has ended (a wait of no
   time), for the check of pthread_join */
__declspec(dllimport) void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
__declspec(dllimport) long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable,
	const long long *timeout);
__declspec(dllimport) long __stdcall NtClose(void *handle);
unsigned long port_host_thread_id(void);
int port_host_thread_id_source(void);
/* the id of the current thread's handle: what port_host_thread_id gave
   before it took the system's current-thread-id call, the reference here */
__declspec(dllimport) void *__stdcall GetCurrentThread(void);
__declspec(dllimport) unsigned long __stdcall GetThreadId(void *thread);
#include "../host_wave.h"
#endif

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

/* ---- threads ---- */

static pthread_mutex_t g_again = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t g_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_ready = PTHREAD_COND_INITIALIZER;
static int g_stage, g_try_result = -1;

static void *try_from_another_thread(void *argument)
{
	g_try_result = pthread_mutex_trylock(&g_again);
	if (g_try_result == 0)
		pthread_mutex_unlock(&g_again);
	return (char *)argument + 1;
}

#ifdef _WIN32
/* the joined thread's id, for the check that pthread_join waits for its
   end */
static void *say_its_id(void *argument)
{
	*(unsigned long *)argument = port_host_thread_id();
	return NULL;
}

/* a thread's two ids: the host layer's and its handle's */
struct thread_ids
{
	unsigned long layer, handle;
};

static void *say_both_ids(void *argument)
{
	struct thread_ids *ids = (struct thread_ids *)argument;
	ids->layer = port_host_thread_id();
	ids->handle = GetThreadId(GetCurrentThread());
	return NULL;
}

/* seconds between two readings of the steady clock */
static double seconds_between(const struct timespec *from, const struct timespec *to)
{
	return (double)(to->tv_sec - from->tv_sec) + (double)(to->tv_nsec - from->tv_nsec) / 1e9;
}
#endif

static void *wake_the_waiter(void *argument)
{
	(void)argument;
	pthread_mutex_lock(&g_guard);
	g_stage = 1;
	pthread_cond_signal(&g_ready);
	pthread_mutex_unlock(&g_guard);
	return NULL;
}

/* ---- the way out ---- */

/* written with write, not printf: the line must not wait in a buffer the
   C library empties after this */
static void at_exit(void)
{
	static const char line[] = "PASS atexit the routine runs on the way out\n";
	fflush(NULL);
	if (write(1, line, sizeof(line) - 1) < 0)
		return;
}

/* ---- a thread's processor time ---- */

static pthread_mutex_t g_clock_guard = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_clock_changed = PTHREAD_COND_INITIALIZER;
/* 1: the busy thread has done its work; 2: it may end; 3: it is ending */
static int g_clock_stage;
/* the busy thread's own clock once its work was done, in seconds */
static double g_clock_own;
/* 1: the sleeping thread's clock has been read, so it may end */
static int g_idle_read;
static volatile unsigned long g_spin;

/* a clock's time in seconds, or -1 when it cannot be read */
static double clock_seconds(clockid_t clock)
{
	struct timespec now;
	if (clock_gettime(clock, &now) != 0)
		return -1.0;
	return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

/* works until the calling thread's processor time has grown by AMOUNT
   seconds (20 s on the steady clock at most); its processor time then */
static double work_for(double amount)
{
	double start = clock_seconds(CLOCK_MONOTONIC), from = clock_seconds(CLOCK_THREAD_CPUTIME_ID), now;
	do
	{
		int i;
		for (i = 0; i < 100000; i++)
			g_spin++;
		now = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
	} while (from >= 0 && now >= 0 && now - from < amount && clock_seconds(CLOCK_MONOTONIC) - start < 20.0);
	return now;
}

/* works for 0.2 s of its own processor time, says so, and waits to be
   let go */
static void *work_then_wait(void *argument)
{
	double own = work_for(0.2);
	(void)argument;
	pthread_mutex_lock(&g_clock_guard);
	g_clock_own = own;
	g_clock_stage = 1;
	pthread_cond_broadcast(&g_clock_changed);
	while (g_clock_stage < 2)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	g_clock_stage = 3;
	pthread_cond_broadcast(&g_clock_changed);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

/* sleeps 0.4 s, then waits (asleep) until its clock has been read: a
   thread that has ended has no clock to read, and on a loaded machine the
   busy thread's 0.2 s of work can take longer than the sleep (round 296:
   the second read failed at a load of 83 on 32 processors) */
static void *sleep_a_while(void *argument)
{
	struct timespec moment = {0, 400 * 1000000L};
	(void)argument;
	nanosleep(&moment, NULL);
	pthread_mutex_lock(&g_clock_guard);
	while (!g_idle_read)
		pthread_cond_wait(&g_clock_changed, &g_clock_guard);
	pthread_mutex_unlock(&g_clock_guard);
	return NULL;
}

int main(void)
{
	const char *root = getenv("HALO2_PORT_ROOT");
	char first[1024], second[1024], line[64];
	FILE *file;
	int fd;

	atexit(at_exit);

	/* ---- math ---- */
	TEST_CHECK("floorf", "rounds down", floorf(-g_halff) == -1.0f && floorf(g_twof + g_halff) == 2.0f);
	TEST_CHECK("fabsf", "drops the sign", fabsf(-g_twof) == 2.0f);
	{
		/* stored as floats before they are compared: an x87 register
		   holds more digits than a float */
		volatile float root = sqrtf(g_twof), nearest = (float)sqrt(2.0), four = sqrtf(g_twof * 8.0f);
		TEST_CHECK("sqrtf", "is the float nearest the root", root == nearest && four == 4.0f);
	}
	TEST_CHECK("lrintf", "rounds a tie to the even integer", lrintf(g_twof + g_halff) == 2 && lrintf(3.0f + g_halff) == 4 &&
		lrintf(-g_halff) == 0);
	TEST_CHECK("lrint", "rounds a tie to the even integer", lrint(g_two + g_half) == 2 && lrint(-g_two - g_half) == -2 &&
		lrint(g_two + 0.75) == 3);
	TEST_CHECK("exp2", "is 2 to the power", exp2(g_two * 5.0) == 1024.0 && exp2(-g_two / 2.0) == 0.5);
	TEST_CHECK("exp2f", "is 2 to the power", exp2f(g_twof * 5.0f) == 1024.0f && exp2f(-1.0f) == 0.5f);
	TEST_CHECK("log2f", "is the power of 2", log2f(g_twof * 4.0f) == 3.0f && log2f(g_halff) == -1.0f);
	TEST_CHECK("powf", "raises to a power", powf(g_twof, 10.0f) == 1024.0f &&
		fabsf(powf(g_twof, g_halff) - 1.41421356f) < 2e-7f);
	{
		/* within a float's last digit (the Windows forms go through
		   double); stored as floats first, as sqrtf's are */
		volatile float sixth = asinf(g_halff), less = asinf(-g_halff), quarter = asinf(-g_halff * g_twof),
			zero = asinf(g_zero), outside = asinf(g_twof);
		TEST_CHECK("asinf", "is the arc sine, an odd function",
			fabsf(sixth - 0.523598776f) <= 6e-8f && fabsf(quarter + 1.57079633f) <= 1.2e-7f && zero == 0.0f &&
			less == -sixth);
		TEST_CHECK("asinf", "is not a number outside -1 to 1", isnan(outside));
	}
	{
		volatile float thousand = log10f(g_twof * 500.0f), one = log10f(g_twof / 2.0f),
			tenth = log10f(g_halff / 5.0f), level = log10f(g_twof * 0.5f + 1.0f), nothing = log10f(g_zero);
		TEST_CHECK("log10f", "is the power of 10",
			fabsf(thousand - 3.0f) <= 2.4e-7f && one == 0.0f && fabsf(tenth + 1.0f) <= 1.2e-7f &&
			fabsf(level - 0.301029996f) <= 3e-8f);
		TEST_CHECK("log10f", "is minus infinity for 0", isinf(nothing) && nothing < 0.0f);
	}
	TEST_CHECK("fmin", "the smaller, and the number when the other is not one",
		fmin(g_two, g_half) == 0.5 && fmin(g_zero / g_zero, g_two) == 2.0 && fmin(g_two, g_zero / g_zero) == 2.0);
	TEST_CHECK("fmax", "the larger, and the number when the other is not one",
		fmax(g_two, g_half) == 2.0 && fmax(g_zero / g_zero, g_half) == 0.5 && fmax(g_half, g_zero / g_zero) == 0.5);
	TEST_CHECK("isfinite", "tells numbers from infinity and not-a-number",
		isfinite(g_two) && !isfinite(g_two / g_zero) && !isfinite(g_zero / g_zero) && !isfinite((double)INFINITY));
	TEST_CHECK("sin", "the C library's double functions", sin(g_zero) == 0.0 && cos(g_zero) == 1.0 && tan(g_zero) == 0.0 &&
		fabs(asin(g_two / 2.0) * 2.0 - 3.14159265358979) < 1e-12 && exp(g_zero) == 1.0 && pow(g_two, 10.0) == 1024.0 &&
		sqrt(g_two * 8.0) == 4.0 && fabs(-g_half) == 0.5);

	/* ---- the standard output ---- */
	{
		/* printf's own stream: the middle one of these three lines is made
		   with fputs, fprintf and fputc to stdout, and the three must come
		   out whole and in this order (test.py looks for them) */
		int put, printed, first_mark, second_mark;
		printf("STDOUT one: printf\n");
		put = fputs("STDOUT two: fputs, ", stdout);
		printed = fprintf(stdout, "fprintf %d, fputc", 2);
		first_mark = fputc('!', stdout);
		second_mark = fputc('\n', stdout);
		printf("STDOUT three: printf\n");
		TEST_CHECK("stdout", "fputs, fprintf and fputc to it give their results",
			put >= 0 && printed == 16 && first_mark == '!' && second_mark == '\n');
		TEST_CHECK("fflush", "empties the standard output", fflush(stdout) == 0);
	}

	/* ---- the floating-point environment ---- */
	{
		fenv_t saved;
		volatile double third;
		unsigned short narrow = 0x007f, restored = 0; /* x87 control word: 24-bit results, all exceptions masked */
		int kept;
		fegetenv(&saved);
		__asm__ volatile("fldcw %0" : : "m"(narrow));
		fesetenv(&saved);
		__asm__ volatile("fnstcw %0" : "=m"(restored));
		kept = restored != narrow;
		third = g_two / 3.0;
		TEST_CHECK("fesetenv", "puts back the environment fegetenv stored", kept && third > 0.66 && third < 0.67);
	}

	/* ---- strings and memory ---- */
	{
		char text[16] = "abcdefgh";
		memmove(text + 2, text, 6);
		TEST_CHECK("memmove", "copies overlapping bytes", memcmp(text, "ababcdef", 8) == 0);
		TEST_CHECK("strstr", "finds a part, or NULL", strstr("gamepad library", "pad") != NULL &&
			strcmp(strstr("gamepad library", "pad"), "pad library") == 0 && strstr("gamepad", "x") == NULL);
		TEST_CHECK("strtol", "reads a signed number", strtol("-42z", NULL, 10) == -42 && strtol("0x10", NULL, 0) == 16);
	}

	/* ---- time ---- */
	{
		struct timespec now, until, after;
		time_t seconds = time(NULL);
		long long difference;
		clock_gettime(CLOCK_REALTIME, &now);
		difference = (long long)seconds - (long long)now.tv_sec;
		TEST_CHECK("time", "is the real-time clock's seconds", difference >= -2 && difference <= 2 && sizeof(time_t) == 8);
		clock_gettime(CLOCK_MONOTONIC, &until);
		until.tv_nsec += 60 * 1000000L;
		if (until.tv_nsec >= 1000000000L)
		{
			until.tv_sec++;
			until.tv_nsec -= 1000000000L;
		}
		TEST_CHECK("clock_nanosleep", "returns 0", clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == 0);
		clock_gettime(CLOCK_MONOTONIC, &after);
		TEST_CHECK("clock_nanosleep", "sleeps until the time given",
			after.tv_sec > until.tv_sec || (after.tv_sec == until.tv_sec && after.tv_nsec >= until.tv_nsec));
		clock_gettime(CLOCK_MONOTONIC, &now);
		clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
		clock_gettime(CLOCK_MONOTONIC, &after);
		difference = (after.tv_sec - now.tv_sec) * 1000LL + (after.tv_nsec - now.tv_nsec) / 1000000;
		TEST_CHECK("clock_nanosleep", "returns at once for a time already past", difference < 40);
	}

	/* ---- prints into a buffer: C99's rule (the whole length back, the
	   text cut to the buffer and ended) ---- */
	{
		char small[8];
		char *wide = (char *)malloc(3001);
		TEST_CHECK("snprintf", "prints a text that fits",
			snprintf(small, sizeof(small), "%d-%s", 42, "ab") == 5 && strcmp(small, "42-ab") == 0);
		TEST_CHECK("snprintf", "a text one shorter than the buffer fits",
			snprintf(small, sizeof(small), "%s", "abcdefg") == 7 && strcmp(small, "abcdefg") == 0);
		TEST_CHECK("snprintf", "cuts a longer text, ends it and gives its whole length",
			snprintf(small, sizeof(small), "%s", "0123456789") == 10 && strcmp(small, "0123456") == 0);
		TEST_CHECK("snprintf", "with size 0 writes nothing and gives the length", snprintf(NULL, 0, "%05d", 7) == 5);
		if (wide)
		{
			memset(wide, 'w', 3000);
			wide[3000] = 0;
		}
		TEST_CHECK("snprintf", "gives the whole length of a text of 3,000 characters",
			wide && snprintf(small, sizeof(small), "%s!", wide) == 3001 && strcmp(small, "wwwwwww") == 0);
		free(wide);
	}

	/* ---- files ---- */
	if (!root || !*root || strlen(root) > 900)
	{
		printf("FAIL rename HALO2_PORT_ROOT names no folder to write in\n");
		test_failures++;
	}
	else
	{
		snprintf(first, sizeof(first), "%s/host_layer_first.txt", root);
		snprintf(second, sizeof(second), "%s/host_layer_second.txt", root);
		remove(first);
		remove(second);
		file = fopen(first, "w");
		TEST_CHECK("fputs", "writes to a file's stream", file && fputs("line one\n", file) >= 0);
		TEST_CHECK("fprintf", "writes to a file's stream", file && fprintf(file, "value %d %s\n", 42, "text") == 14);
		if (file)
			fclose(file);
		{
			/* a text longer than any small buffer arrives whole */
			static char wide[3001];
			long length = -1;
			memset(wide, 'w', sizeof(wide) - 1);
			wide[sizeof(wide) - 1] = 0;
			remove(second);
			file = fopen(second, "w");
			TEST_CHECK("fprintf", "writes a text of 3,000 characters whole", file && fprintf(file, "%s!", wide) == 3001);
			if (file)
				fclose(file);
			file = fopen(second, "r");
			if (file && fseek(file, 0, SEEK_END) == 0)
				length = ftell(file);
			TEST_CHECK("fprintf", "the file is as long as the text", length == 3001);
			if (file)
				fclose(file);
			remove(second);
		}
		fputs("host_layer_test: a line for the standard error\n", stderr);
		TEST_CHECK("fputs", "writes to the standard error", 1);
		TEST_CHECK("fputc", "writes to the standard error and gives the character back",
			fputc('-', stderr) == '-' && fputc('\n', stderr) == '\n');
		{
			/* bytes of every kind, as a sound file's samples are written;
			   the value given back is the byte written */
			unsigned char bytes[8];
			size_t got = 0;
			int given;
			remove(second);
			file = fopen(second, "wb");
			given = file ? fputc('a', file) : -2;
			TEST_CHECK("fputc", "writes a character to a file's stream and gives it back", given == 'a');
			given = file ? fputc(0xff, file) : -2;
			TEST_CHECK("fputc", "gives back 255 as 255, not as -1", given == 0xff);
			given = file ? fputc(0, file) : -2;
			TEST_CHECK("fputc", "writes a zero byte", given == 0);
			given = file ? fputc(0x141, file) : -2;
			TEST_CHECK("fputc", "writes the low byte of a larger value and gives that back", given == 0x41);
			if (file)
				fclose(file);
			file = fopen(second, "rb");
			if (file)
			{
				got = fread(bytes, 1, sizeof(bytes), file);
				fclose(file);
			}
			TEST_CHECK("fputc", "the file holds the four bytes", got == 4 && memcmp(bytes, "a\xff\0A", 4) == 0);
			remove(second);
		}
		TEST_CHECK("rename", "moves a file", rename(first, second) == 0);
		file = fopen(first, "r");
		TEST_CHECK("rename", "the old name is gone", file == NULL);
		if (file)
			fclose(file);
		file = fopen(second, "r");
		TEST_CHECK("fprintf", "the file holds both lines", file && fgets(line, sizeof(line), file) && strcmp(line, "line one\n") == 0 &&
			fgets(line, sizeof(line), file) && strcmp(line, "value 42 text\n") == 0);
		if (file)
			fclose(file);
		/* a rename over a file already there replaces it (POSIX's rule) */
		file = fopen(first, "w");
		if (file)
		{
			fputs("newer\n", file);
			fclose(file);
		}
		file = NULL;
		if (rename(second, first) == 0 && rename(first, second) == 0)
		{
			/* the file moved back holds what it held */
			file = fopen(second, "r");
		}
		TEST_CHECK("rename", "replaces a file already at the new name", file && fgets(line, sizeof(line), file) &&
			strcmp(line, "line one\n") == 0 && fopen(first, "r") == NULL);
		if (file)
			fclose(file);

		/* a write at an offset leaves the file's position where it was */
		fd = open(second, O_RDWR);
		{
			char bytes[32];
			int moved = fd >= 0 && lseek(fd, 5, SEEK_SET) == 5;
			int wrote = fd >= 0 && pwrite(fd, "LINE", 4, 0) == 4;
			int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 5;
			int got = fd >= 0 && lseek(fd, 0, SEEK_SET) == 0 && read(fd, bytes, 8) == 8 && memcmp(bytes, "LINE one", 8) == 0;
			TEST_CHECK("pwrite", "writes at the offset and leaves the file's position", moved && wrote && stayed && got);
			if (fd >= 0)
				close(fd);
		}
		/* a read at an offset, the same way (port/library/startup.c reads
		   the executable so) */
		fd = open(second, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
		TEST_CHECK("O_NONBLOCK", "an open of a plain file with it succeeds", fd >= 0);
		{
			char bytes[8] = {0};
			int moved = fd >= 0 && lseek(fd, 2, SEEK_SET) == 2;
			int got = fd >= 0 && pread(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0;
			int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 2;
			/* the file's lines end as its text stream wrote them (CR LF
			   on Windows), so the end is found, not counted, and the last
			   bytes are compared with a plain read's */
			char tail[4] = {0};
			off_t length = fd >= 0 ? lseek(fd, 0, SEEK_END) : -1;
			int short_read = length > 3 && lseek(fd, length - 3, SEEK_SET) == length - 3 && read(fd, tail, 3) == 3 &&
				pread(fd, bytes, 8, length - 3) == 3 && memcmp(bytes, tail, 3) == 0 && tail[2] == '\n';
			int at_end = length > 0 && pread(fd, bytes, 8, length + 100) == 0;
			TEST_CHECK("pread", "reads at the offset and leaves the file's position", moved && got && stayed);
			TEST_CHECK("pread", "gives fewer bytes at the file's end, 0 past it", short_read && at_end);
			if (fd >= 0)
				close(fd);
		}
		{
			struct stat file_status, folder_status;
			int file_ok = stat(second, &file_status) == 0, folder_ok = stat(root, &folder_status) == 0;
			TEST_CHECK("S_ISREG", "is true for a plain file and false for a folder",
				file_ok && folder_ok && S_ISREG(file_status.st_mode) && !S_ISREG(folder_status.st_mode) &&
				S_ISDIR(folder_status.st_mode));
		}
		/* a file's write time to 100 ns (the Windows C library's own is a
		   whole second): test.py makes the files and sets their times, in
		   nanoseconds, so both hosts' programs must read the same units; a
		   link has the time of the file it names */
		{
			static const struct { const char *name; long long seconds; long units; } kept[4] = {
				{"one.bin", 1766454400, 1234567}, {"two.bin", 1766454400, 9999999}, {"old.bin", 946684800, 1},
				{"link.bin", 1766454400, 1234567}};
			int i, by_name = 0, by_handle = 0;
			for (i = 0; i < 4; i++)
			{
				char path[1024];
				struct stat status;
				snprintf(path, sizeof(path), "%s/times/%s", root, kept[i].name);
				if (stat(path, &status) == 0 && status.st_mtim.tv_sec == kept[i].seconds &&
					status.st_mtim.tv_nsec / 100 == kept[i].units && status.st_size == 5)
					by_name++;
				fd = open(path, O_RDONLY | O_CLOEXEC);
				if (fd >= 0 && fstat(fd, &status) == 0 && status.st_mtim.tv_sec == kept[i].seconds &&
					status.st_mtim.tv_nsec / 100 == kept[i].units && status.st_size == 5)
					by_handle++;
				if (fd >= 0)
					close(fd);
			}
			TEST_CHECK("stat", "gives a file's write time to 100 ns, a link the time of its file (4 names)", by_name == 4);
			TEST_CHECK("fstat", "gives an open file's write time to 100 ns (4 files)", by_handle == 4);
		}
		{
			static const char block[] = "name\0value\0";
			TEST_CHECK("memchr", "finds the first byte of a value, the zero byte too, or NULL",
				memchr(block, 0, sizeof(block)) == block + 4 && memchr(block, 'v', sizeof(block)) == block + 5 &&
				memchr(block, 'x', sizeof(block)) == NULL && memchr(block, 'v', 4) == NULL);
		}
		TEST_CHECK("remove", "deletes a file", remove(second) == 0 && fopen(second, "r") == NULL);
		TEST_CHECK("remove", "fails for a file that is not there", remove(second) != 0);
	}

	/* ---- threads ---- */
	{
		pthread_t thread;
		void *result = NULL;
		int made;
		TEST_CHECK("pthread_mutex_trylock", "takes a free mutex", pthread_mutex_trylock(&g_again) == 0);
		TEST_CHECK("pthread_mutex_trylock", "its owner takes a recursive mutex again",
			pthread_mutex_trylock(&g_again) == 0 && pthread_mutex_unlock(&g_again) == 0);
		made = pthread_create(&thread, NULL, try_from_another_thread, line) == 0;
		TEST_CHECK("pthread_join", "returns the routine's result when it has ended",
			made && pthread_join(thread, &result) == 0 && result == (void *)(line + 1));
		TEST_CHECK("pthread_mutex_trylock", "is refused (EBUSY) while another thread holds the mutex", g_try_result == EBUSY);
		pthread_mutex_unlock(&g_again);
		made = pthread_create(&thread, NULL, try_from_another_thread, line) == 0;
		TEST_CHECK("pthread_mutex_trylock", "and succeeds once it is free", made && pthread_join(thread, NULL) == 0 && g_try_result == 0);
#ifdef _WIN32
		/* the thread id the mutexes and conditions use: the system's
		   current-thread-id call (looked up by name; it reads the id in
		   user mode), the same id as the current thread's handle gives
		   (that call asks the system: under Wine a request to the Wine
		   server), on the main thread and 8 more, each its own */
		{
			struct thread_ids ids[9];
			pthread_t threads[8];
			struct timespec from, to;
			double layer_seconds, handle_seconds, lock_seconds;
			volatile unsigned long sink = 0;
			int i, j, same = 1, distinct = 1, started = 0;
			TEST_CHECK("port_host_thread_id", "comes from the system's current-thread-id call, looked up by name",
				port_host_thread_id_source() == 1);
			say_both_ids(&ids[0]);
			for (i = 0; i < 8; i++)
				if (pthread_create(&threads[i], NULL, say_both_ids, &ids[i + 1]) == 0)
					started++;
				else
					ids[i + 1].layer = ids[i + 1].handle = 0;
			for (i = 0; i < 8; i++)
				pthread_join(threads[i], NULL);
			for (i = 0; i < 9; i++)
			{
				same = same && ids[i].layer != 0 && ids[i].layer == ids[i].handle;
				for (j = 0; j < i; j++)
					distinct = distinct && ids[i].layer != ids[j].layer;
			}
			TEST_CHECK("port_host_thread_id", "is the id of the thread's own handle, on the main thread and 8 more, each its own",
				started == 8 && same && distinct);
			/* the time a call takes: the system's call reads memory, the
			   handle's id is a request; 100,000 of the first and 1,000 of
			   the second, and 100,000 lock and unlock pairs */
			clock_gettime(CLOCK_MONOTONIC, &from);
			for (i = 0; i < 100000; i++)
				sink += port_host_thread_id();
			clock_gettime(CLOCK_MONOTONIC, &to);
			layer_seconds = seconds_between(&from, &to);
			clock_gettime(CLOCK_MONOTONIC, &from);
			for (i = 0; i < 1000; i++)
				sink += GetThreadId(GetCurrentThread());
			clock_gettime(CLOCK_MONOTONIC, &to);
			handle_seconds = seconds_between(&from, &to);
			clock_gettime(CLOCK_MONOTONIC, &from);
			for (i = 0; i < 100000; i++)
			{
				pthread_mutex_lock(&g_guard);
				pthread_mutex_unlock(&g_guard);
			}
			clock_gettime(CLOCK_MONOTONIC, &to);
			lock_seconds = seconds_between(&from, &to);
			printf("NOTE port_host_thread_id: %.1f ns a call (100,000 calls); the handle's id %.1f us a call (1,000 calls); "
				"a mutex lock and unlock %.1f ns (100,000 pairs)\n", layer_seconds * 1e4, handle_seconds * 1e3,
				lock_seconds * 1e4);
			TEST_CHECK("port_host_thread_id", "asks the system nothing: 100,000 calls take under half a second",
				layer_seconds < 0.5);
		}

		/* pthread_join returns once the thread has ended, not only its
		   routine (as glibc's join): 200 threads, each looked at at once
		   after its join. A thread that has ended can no longer be opened
		   by its id, or its handle is signalled */
		{
			int i, joined = 0, running = 0;
			for (i = 0; i < 200; i++)
			{
				unsigned long id = 0;
				void *handle;
				long long now = 0;
				if (pthread_create(&thread, NULL, say_its_id, &id) != 0 || pthread_join(thread, NULL) != 0)
					continue;
				joined++;
				handle = OpenThread(0x00100000ul, 0, id);
				if (handle && NtWaitForSingleObject(handle, 0, &now) != 0)
					running++;
				if (handle)
					NtClose(handle);
			}
			printf("NOTE pthread_join: %d of %d joined threads still running when it returned\n", running, joined);
			TEST_CHECK("pthread_join", "returns once the thread itself has ended (200 threads)",
				joined == 200 && running == 0);
		}
#endif

		/* a condition from a static initializer, and a thread detached after its start */
		pthread_mutex_lock(&g_guard);
		made = pthread_create(&thread, NULL, wake_the_waiter, NULL) == 0;
		TEST_CHECK("pthread_detach", "detaches a running thread", made && pthread_detach(thread) == 0);
		while (made && !g_stage)
			pthread_cond_wait(&g_ready, &g_guard);
		pthread_mutex_unlock(&g_guard);
		TEST_CHECK("pthread_cond_wait", "a statically initialized condition wakes its waiter", g_stage == 1);
	}

	/* ---- the system's numbers by name ---- */
	{
		long page = sysconf(_SC_PAGESIZE), processors = sysconf(_SC_NPROCESSORS_ONLN), other;
		const char *count = getenv("NUMBER_OF_PROCESSORS");
		errno = 0;
		other = sysconf(12345);
		TEST_CHECK("sysconf", "the page is 4096 bytes", page == 4096);
		TEST_CHECK("sysconf", "the processors online: one at least, and not the page's 4096",
			processors >= 1 && processors < 4096);
		printf("NOTE sysconf: %ld processors online\n", processors);
		if (count && *count)
			TEST_CHECK("sysconf", "the processors as the system's environment counts them",
				processors == strtol(count, NULL, 10));
		TEST_CHECK("sysconf", "-1 with errno EINVAL for a name it does not know", other == -1 && errno == EINVAL);
	}

	/* ---- a thread's processor time: the calling thread's clock, and
	   another thread's through pthread_getcpuclockid (the graphics
	   device's drawing threads are detached at their start and their
	   clocks read later) ---- */
	{
		pthread_t busy, idle;
		clockid_t busy_clock = 0, idle_clock = 0;
		int made_busy, made_idle, have_busy, have_idle;
		double start, worked, slept, before, after, used, own;
		struct timespec rest = {0, 300 * 1000000L};
		start = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
		worked = work_for(0.1);
		nanosleep(&rest, NULL);
		slept = clock_seconds(CLOCK_THREAD_CPUTIME_ID);
		TEST_CHECK("clock_gettime", "the calling thread's processor time grows while it works (0.1 s)",
			start >= 0 && worked - start >= 0.1);
		TEST_CHECK("clock_gettime", "and by little while it sleeps (0.3 s)", slept >= worked && slept - worked < 0.1);
		made_busy = pthread_create(&busy, NULL, work_then_wait, NULL) == 0;
		made_idle = pthread_create(&idle, NULL, sleep_a_while, NULL) == 0;
		TEST_CHECK("pthread_detach", "detaches a thread whose clock is read later", made_busy && pthread_detach(busy) == 0);
		have_busy = made_busy && pthread_getcpuclockid(busy, &busy_clock) == 0;
		have_idle = made_idle && pthread_getcpuclockid(idle, &idle_clock) == 0;
		TEST_CHECK("pthread_getcpuclockid", "a clock for a running thread, detached or not", have_busy && have_idle);
		TEST_CHECK("pthread_getcpuclockid", "each thread's its own, not the calling thread's clock",
			have_busy && have_idle && busy_clock != idle_clock && busy_clock != CLOCK_THREAD_CPUTIME_ID &&
			idle_clock != CLOCK_THREAD_CPUTIME_ID);
		before = have_idle ? clock_seconds(idle_clock) : -1.0;
		pthread_mutex_lock(&g_clock_guard);
		while (made_busy && g_clock_stage < 1)
			pthread_cond_wait(&g_clock_changed, &g_clock_guard);
		own = g_clock_own;
		pthread_mutex_unlock(&g_clock_guard);
		used = have_busy ? clock_seconds(busy_clock) : -1.0;
		after = have_idle ? clock_seconds(idle_clock) : -1.0;
		printf("NOTE pthread_getcpuclockid: the busy thread's clock %.3f s (its own reading %.3f s), the sleeping "
			"thread's %.3f s to %.3f s\n", used, own, before, after);
		TEST_CHECK("clock_gettime", "a detached busy thread's clock, read from another: its work (0.2 s)",
			own >= 0.2 && used >= own);
		TEST_CHECK("clock_gettime", "a sleeping thread's clock grows by little", before >= 0 && after >= before &&
			after < 0.1);
		pthread_mutex_lock(&g_clock_guard);
		g_idle_read = 1;
		pthread_cond_broadcast(&g_clock_changed);
		pthread_mutex_unlock(&g_clock_guard);
		TEST_CHECK("pthread_join", "joins the thread whose clock was read", made_idle && pthread_join(idle, NULL) == 0);
		/* the busy thread let go; it ends on its own */
		pthread_mutex_lock(&g_clock_guard);
		g_clock_stage = made_busy ? 2 : 3;
		pthread_cond_broadcast(&g_clock_changed);
		while (g_clock_stage < 3)
			pthread_cond_wait(&g_clock_changed, &g_clock_guard);
		pthread_mutex_unlock(&g_clock_guard);
#ifdef _WIN32
		TEST_CHECK("pthread_getcpuclockid", "ESRCH for a thread made detached (no pthread_t)",
			pthread_getcpuclockid(0, &idle_clock) == ESRCH);
#endif
	}

	/* ---- a library loaded at run time: the C library's own cos ---- */
	{
#ifdef _WIN32
		const char *name = "msvcrt.dll";
#else
		const char *name = "libm.so.6";
#endif
		void *library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
		double (*cosine)(double) = library ? (double (*)(double))dlsym(library, "cos") : NULL;
		TEST_CHECK("dlopen", "loads a library", library != NULL);
		TEST_CHECK("dlsym", "finds a call by name", cosine != NULL && cosine(g_zero) == 1.0);
		TEST_CHECK("dlsym", "NULL for a name the library lacks", library && dlsym(library, "port_no_such_call") == NULL);
		TEST_CHECK("dlclose", "returns 0", library && dlclose(library) == 0);
		TEST_CHECK("dlopen", "NULL for a library that is not there", dlopen("port_no_such_library.so", RTLD_NOW) == NULL);

		/* loaded twice: it stays until its second close */
		{
			void *once = dlopen(name, RTLD_NOW | RTLD_LOCAL), *twice = dlopen(name, RTLD_NOW | RTLD_LOCAL);
			int closed = once && dlclose(once) == 0;
			cosine = twice ? (double (*)(double))dlsym(twice, "cos") : NULL;
			TEST_CHECK("dlclose", "a library loaded twice stays until its second close",
				closed && cosine != NULL && cosine(g_zero) == 1.0 && dlclose(twice) == 0);
		}
	}

	/* ---- a file that is there and is not a library ---- */
	if (root && *root && strlen(root) <= 900)
	{
		char path[1024], *at;
		int written;
#ifdef _WIN32
		snprintf(path, sizeof(path), "%s/host_layer_not_a_library.dll", root);
		/* Windows's loader wants a path's own separators */
		for (at = path; *at; at++)
			if (*at == '/')
				*at = '\\';
#else
		snprintf(path, sizeof(path), "%s/host_layer_not_a_library.so", root);
		at = path;
#endif
		file = fopen(path, "wb");
		written = file && fputs("this file is not a library\n", file) >= 0;
		if (file)
			fclose(file);
		TEST_CHECK("dlopen", "NULL for a file that is not a library", written && at && dlopen(path, RTLD_NOW | RTLD_LOCAL) == NULL);
		remove(path);
	}

#ifdef _WIN32
	/* ---- the test's own library, beside the program: a standard call by
	   its plain name, and the error mode while it loaded ---- */
	{
		unsigned long original = 0, after;
		void *library;
		int (__stdcall *sum)(int, int);
		unsigned long *mode;
		SetThreadErrorMode(0, &original);
		library = dlopen("port_host_layer_library.dll", RTLD_NOW | RTLD_LOCAL);
		after = GetThreadErrorMode();
		SetThreadErrorMode(original, NULL);
		sum = library ? (int (__stdcall *)(int, int))dlsym(library, "port_library_sum") : NULL;
		mode = library ? (unsigned long *)dlsym(library, "port_library_mode") : NULL;
		TEST_CHECK("dlopen", "loads a library beside the program by its file name", library != NULL);
		TEST_CHECK("dlsym", "finds a standard call by its plain name, and the call works",
			sum != NULL && sum((int)g_two * 9 + 1, 23) == 42);
		TEST_CHECK("dlopen", "the loader's error windows are off while a library loads",
			mode != NULL && (*mode & 0x8001ul) == 0x8001ul);
		TEST_CHECK("dlopen", "and the thread's error mode is as before afterwards", after == 0);
		if (library)
			dlclose(library);
	}

	/* ---- the wave loader (host_wave.h): the system's library, one that
	   is not there, and the test's own with one call (no device is
	   opened in the system's) ---- */
	{
		const struct port_wave_calls *system = port_host_wave_calls(NULL);
		const struct port_wave_calls *named = port_host_wave_calls("winmm.dll");
		const struct port_wave_calls *own = port_host_wave_calls("port_host_layer_library.dll");
		void *device = NULL;
		TEST_CHECK("port_host_wave_calls", "loads the system's library and finds its seven input and six output calls",
			system != NULL && system->input && system->output && system->in_open && system->in_add &&
			system->out_open && system->out_write && system->out_close);
		TEST_CHECK("port_host_wave_calls", "and the output's pause and restart",
			system != NULL && system->out_pause && system->out_restart);
		TEST_CHECK("port_host_wave_calls", "loads a library once: the same table for the system's name and NULL",
			system != NULL && named == system && port_host_wave_calls("") == system);
		TEST_CHECK("port_host_wave_calls", "NULL for a library that is not there",
			port_host_wave_calls("port_no_such_wave.dll") == NULL);
		TEST_CHECK("port_host_wave_calls", "a stand-in with one call: that call, the rest NULL, neither set whole",
			own != NULL && own != system && own->out_open && !own->out_write && !own->in_open && !own->input &&
			!own->output && !own->out_pause && !own->out_restart);
		TEST_CHECK("port_host_wave_calls", "and the call is the stand-in's",
			own != NULL && own->out_open && own->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, NULL, 0, 0, 0) == 7 &&
			device == (void *)0x1234);
	}
#endif

	/* give the detached thread its last steps before the way out */
	{
		struct timespec moment = {0, 50 * 1000000L};
		nanosleep(&moment, NULL);
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

#endif
