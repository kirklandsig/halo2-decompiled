/* Limit the game's own log in place, preserving its first and last lines.
   The watcher runs even if the game stalls. Crash reporting first waits for
   a cut in progress and prevents another. */
#ifdef _WIN32
#include "host_windows.h"
#else
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "log_limit.h"
#include "monotonic.h"

/* The most the log may grow to, in MB: HALO2_PORT_LOG_MB, 0 for no limit.
   Past it the middle goes: the first lines say what the game began with
   (the graphics card, the settings), the last ones how it ended, and one
   line between them how much is left out. The log's size is looked at once
   a second, by a thread of its own, since a game that hangs may write
   too. */
#define PORT_LOG_MB 8
#define PORT_LOG_MB_MOST 2000
#define PORT_LOG_PART 262144 /* bytes kept of the beginning, and of the end */
#define PORT_LOG_WORDS 200
/* the log's line on the player's copy of the game; the two that make the file
   for a helper look for these words */
#define PORT_LOG_COPY "port runtime: your copy of the game: "

static int port_log_file = 2, port_log_reads = 2; /* the log to write, and to read */
static long long port_log_most;
static int port_log_busy, port_log_settled;

/* one at a time: the cut, and the lines' way from the memory to the log. 0
   when it is another's for longer than this; no lock of the C library's,
   since the crash's handler comes here */
int port_log_take(int milliseconds)
{
	/* by the clock and not by the turns: a moment may take 16 ms on Windows */
	long long until = -1;
	while (__atomic_exchange_n(&port_log_busy, 1, __ATOMIC_ACQUIRE))
	{
		const struct timespec moment = {0, 1000000};
		long long at = port_monotonic_ms();
		if (until < 0)
			until = at + milliseconds;
		if (at >= until)
			return 0;
		nanosleep(&moment, NULL);
	}
	return 1;
}

void port_log_give(void)
{
	__atomic_store_n(&port_log_busy, 0, __ATOMIC_RELEASE);
}

/* The middle taken out, in place: no second file, so it works on a full
   disk, and while a start file holds the log. Every write of the program's
   goes where the last one ended (the descriptor's one position), so that
   is set back to the end of the first part; a line of another thread's then
   goes there and is not lost, and this one's own, with the last part behind
   it, comes after. What lies past that is cut off.
   The lines wait meanwhile, by the lock the port's texts for the standard
   error have (the C library's on Linux, host_windows.c's on Windows). One
   written between the last two calls would be cut off, and leave zeros in its
   place at the next one. A line written past the lock (a crash's, and the
   others the Windows start-up ends the program with) waits for the whole cut
   instead, two seconds at most: port_log_settle. */
static void port_log_cut(void)
{
	static long long first, left_out;
	struct stat status;
	long long at;
	ssize_t got, from = 0, words;
	char line[PORT_LOG_WORDS], *part = (char *)malloc(PORT_LOG_WORDS + PORT_LOG_PART);
#ifdef _WIN32
	int held;
#endif
	if (!part)
		return;
	if (!first)
	{
		/* whole lines: the first part stays the same from here on */
		got = pread(port_log_reads, part, PORT_LOG_PART, 0);
		if (got != PORT_LOG_PART)
		{
			free(part);
			return;
		}
		while (got > 0 && part[got - 1] != '\n')
			got--;
		first = got > 0 ? got : PORT_LOG_PART;
	}
#ifdef _WIN32
	held = port_host_errors_hold();
	if (!held)
	{
		free(part);
		return;
	}
#else
	flockfile(stderr);
#endif
	/* Leave the write position alone until both parts are accounted for. */
	if (fstat(port_log_reads, &status) == 0 && status.st_size > port_log_most &&
		(got = pread(port_log_reads, part + PORT_LOG_WORDS, PORT_LOG_PART,
			status.st_size - PORT_LOG_PART)) == PORT_LOG_PART &&
		lseek(port_log_file, first, SEEK_SET) == first)
	{
		long long omitted;
		while (from < got && part[PORT_LOG_WORDS + from] != '\n')
			from++;
		from = from < got ? from + 1 : 0;
		omitted = left_out + status.st_size - got + from - first;
		words = snprintf(line, sizeof(line), "port runtime: the log had grown past %lld MB: %lld KB of lines are left out here "
			"(HALO2_PORT_LOG_MB says how long it may get)\n", port_log_most >> 20, (omitted + 1023) >> 10);
		memcpy(part + PORT_LOG_WORDS + from - words, line, (size_t)words);
		at = PORT_LOG_WORDS + from - words;
		while (at < PORT_LOG_WORDS + got)
		{
			const ssize_t n = write(port_log_file, part + at, (size_t)(PORT_LOG_WORDS + got - at));
			if (n <= 0)
				break;
			at += n;
		}
		if (at == PORT_LOG_WORDS + got && (at = lseek(port_log_file, 0, SEEK_CUR)) >= first &&
			ftruncate(port_log_file, at) == 0)
			left_out = omitted;
		else
			(void)lseek(port_log_file, 0, SEEK_END);
	}
#ifdef _WIN32
	port_host_errors_free();
#else
	funlockfile(stderr);
#endif
	free(part);
}

static void *port_log_look(void *argument)
{
	const struct timespec second = {1, 0};
	struct stat status;
	(void)argument;
	for (;;)
	{
		nanosleep(&second, NULL);
		if (fstat(port_log_reads, &status) == 0 && status.st_size > port_log_most && port_log_take(0))
		{
			if (!__atomic_load_n(&port_log_settled, __ATOMIC_SEQ_CST))
				port_log_cut();
			port_log_give();
		}
	}
	return NULL;
}

void port_log_settle(void)
{
	__atomic_store_n(&port_log_settled, 1, __ATOMIC_SEQ_CST);
	if (port_log_take(2000))
		port_log_give();
}

/* what whoever reads the log asks first: which folder the game reads, whose
   name the file for a helper then leaves out (windows/report.c,
   linux/check-pc.sh). The settings come next (port_player_settings) */
static void port_log_head(void)
{
	static int written;
	const char *copy = port_setting("HALO2_PORT_DRIVE_D");
	if (__atomic_exchange_n(&written, 1, __ATOMIC_ACQ_REL))
		return;
	if (copy)
		fprintf(stderr, PORT_LOG_COPY "%s\n", copy);
}

void port_log_watch(void)
{
	static int watched;
	const char *setting = port_setting("HALO2_PORT_LOG_MB");
	char *end;
	long most = PORT_LOG_MB;
	pthread_attr_t attributes;
	pthread_t thread;
#ifdef _WIN32
	if (!port_host_own_log("log.txt", &port_log_file, &port_log_reads))
		return;
#else
	if (!port_log_own())
		return;
#endif
	port_log_head();
	if (setting)
	{
		most = strtol(setting, &end, 10);
		if (*end || most < 0 || most > PORT_LOG_MB_MOST)
		{
			fprintf(stderr, "port runtime: HALO2_PORT_LOG_MB is no whole number from 0 to %d: the log may get %d MB long\n",
				PORT_LOG_MB_MOST, PORT_LOG_MB);
			most = PORT_LOG_MB;
		}
	}
	if (!most || __atomic_exchange_n(&watched, 1, __ATOMIC_ACQ_REL))
		return;
	port_log_most = (long long)most << 20;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 262144);
	pthread_create(&thread, &attributes, port_log_look, NULL); /* without it the log has no limit */
	pthread_attr_destroy(&attributes);
}
