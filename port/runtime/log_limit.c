/* port/runtime/log_limit.c: keeps the game's own log below a length. A thread
   looks at it once a second, also while the game hangs, and past the limit
   takes the middle out, in place: the first lines (what the game began with)
   and the last ones (how it ended) stay. The programs that read the log count
   how often the sound's device went and came back. If the lines taken out
   have one of the two once more than the other, its last line stays too
   (port_log_sound_left_out). Before reporting a crash, the program prevents
   new cuts and waits up to two seconds for a cut already in progress.

   Start at port_log_watch. It reads the limit. If the program owns the log
   and the limit is nonzero, it tries once to start port_log_look,
   the thread that checks the file size. port_log_cut trims the file. */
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
#include "windows/log_words.h"

/* the size in MB above which the thread trims the log, where HALO2_PORT_LOG_MB
   says nothing else (0: no limit) */
#define PORT_LOG_MB 8
#define PORT_LOG_MB_MOST 2000
#define PORT_LOG_PART 262144 /* bytes kept at most of the beginning, and of the end */
#define PORT_LOG_STACK_BYTES 262144
#define PORT_LOG_SETTLE_MS 2000 /* maximum wait for a cut before reporting a crash */
#define PORT_LOG_WORDS 200   /* room for the line that says how much is left out, */
#define PORT_LOG_SOUND 400   /* and for one on the sound's device */
/* the log's line on the player's copy of the game's files. The two programs
   that make the file for a helper look for these words */
#define PORT_LOG_COPY "port runtime: your copy of the game: "

static int port_log_file = 2, port_log_reads = 2; /* the log to write, and to read */
static long long port_log_most; /* the log's limit in bytes */
static int port_log_busy, port_log_settled;

/* Tries to take the lock shared by the log trimmer and the code that moves
   the log from memory to a file. Returns 1 with the lock held or 0 if the
   wait reaches the limit in milliseconds. Release it with port_log_give.
   The crash handler calls this function, so it avoids C library locks. */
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

/* Takes the lock that the port's texts for the standard error take, so that
   they wait while the middle is cut out. Returns 1 with the lock held, and the
   caller gives it back with port_log_lines_free. Returns 0 when it cannot be
   had. The lock is the C library's on Linux and host_windows.c's on Windows. */
#ifdef _WIN32
static int port_log_lines_hold(void) { return port_host_errors_hold(); }
static void port_log_lines_free(void) { port_host_errors_free(); }
static int port_log_own(void) { return port_host_own_log("log.txt", &port_log_file, &port_log_reads); }
#else
static int port_log_lines_hold(void)
{
	flockfile(stderr);
	return 1;
}

static void port_log_lines_free(void) { funlockfile(stderr); }
#endif

/* Returns the number of bytes to keep at the start of the log, or 0 if
   the first block cannot be read. Keeps whole lines up to PORT_LOG_PART
   bytes. If no newline fits, keeps the entire block. Every later cut
   keeps the same beginning. */
static long long port_log_beginning(char *part)
{
	static long long kept;
	if (!kept && pread(port_log_reads, part, PORT_LOG_PART, 0) == PORT_LOG_PART)
	{
		kept = PORT_LOG_PART;
		while (kept > 0 && part[kept - 1] != '\n')
			kept--;
		if (!kept)
			kept = PORT_LOG_PART; /* one line, longer than all of it */
	}
	return kept;
}

/* Looks through the lines of the log that are left out, from FROM to TO, for those that say that the sound's device went or
   came. Who reads the log afterwards counts both kinds, which take turns. If one kind is there once more than the other,
   copies its last line to LINE, which has PORT_LOG_SOUND bytes, for the log to have it again. Returns the line's length, or
   0 for none. */
static int port_log_sound_left_out(long long from, long long to, char *line)
{
	static const char *const said[2] = {LOG_LOST_SOUND, LOG_SOUND_BACK};
	char lines[2][PORT_LOG_SOUND] = {"", ""}, *const block = (char *)malloc(PORT_LOG_PART + 1);
	int losses_ahead = 0, kind; /* the losses among these lines less the returns */
	while (block && from < to)
	{
		const size_t wanted = to - from < PORT_LOG_PART ? (size_t)(to - from) : PORT_LOG_PART;
		char *at = block, *end;
		if (pread(port_log_reads, block, wanted, from) != (ssize_t)wanted)
			break;
		block[wanted] = 0;
		for (; (end = (char *)memchr(at, '\n', (size_t)(block + wanted - at))) != NULL; at = end + 1)
		{
			if (strncmp(at, "sound: ", 7) != 0)
				continue;
			*end = 0;
			for (kind = 0; kind < 2; kind++)
				if (strstr(at, said[kind]))
				{
					snprintf(lines[kind], PORT_LOG_SOUND, "%.*s\n", PORT_LOG_SOUND - 2, at);
					losses_ahead += kind ? -1 : 1;
				}
		}
		from += at > block ? at - block : (long long)wanted;
	}
	free(block);
	return losses_ahead ? snprintf(line, PORT_LOG_SOUND, "%s", lines[losses_ahead < 0]) : 0;
}

/* Writes size bytes at the current log position and truncates the log
   there. Returns 1 if both operations succeed. The new end must be at
   or beyond beginning, the size of the part kept at the start.
   On failure, tries to move the write position to the end and returns 0. */
static int port_log_write_last(const char *bytes, size_t size, long long beginning)
{
	long long end;
	while (size)
	{
		const ssize_t n = write(port_log_file, bytes, size);
		if (n <= 0)
			break;
		bytes += n;
		size -= (size_t)n;
	}
	if (!size && (end = lseek(port_log_file, 0, SEEK_CUR)) >= beginning && ftruncate(port_log_file, end) == 0)
		return 1;
	(void)lseek(port_log_file, 0, SEEK_END);
	return 0;
}

/* Takes the middle out, in place: with no second file it works on a full disk,
   and while a start file holds the log. All of the program's writes share the
   descriptor's one position. That is set back to the end of the first part, the
   line on what is left out, perhaps one on the sound's device and the last part
   are written there, and the rest is cut off.
   The standard error lock holds back writers during the cut. A line written
   just before the file is shortened could otherwise disappear. On Windows
   a writer proceeds if it cannot get the lock within two seconds.
   Crash reports and the final messages from Windows startup use
   port_log_settle instead. It prevents new cuts and waits up to two
   seconds for a cut in progress. */
static void port_log_cut(void)
{
	static long long left_out;
	struct stat status;
	/* the last part, with room before it for the lines about what is gone */
	char *const room = (char *)malloc(PORT_LOG_WORDS + PORT_LOG_SOUND + PORT_LOG_PART), *last;
	long long beginning;
	if (!room)
		return;
	last = room + PORT_LOG_WORDS + PORT_LOG_SOUND;
	beginning = port_log_beginning(last);
	if (!beginning || !port_log_lines_hold())
	{
		free(room);
		return;
	}
	/* Leave the write position alone until both parts are accounted for. */
	if (fstat(port_log_reads, &status) == 0 && status.st_size > port_log_most &&
		pread(port_log_reads, last, PORT_LOG_PART, status.st_size - PORT_LOG_PART) == PORT_LOG_PART &&
		lseek(port_log_file, beginning, SEEK_SET) == beginning)
	{
		const char *line_end = (const char *)memchr(last, '\n', PORT_LOG_PART);
		const size_t from = line_end ? (size_t)(line_end + 1 - last) : 0; /* Skip through the first newline. Keep the whole block if there is none. */
		const long long tail_start = status.st_size - PORT_LOG_PART + (long long)from;
		const long long omitted = left_out + tail_start - beginning;
		char words[PORT_LOG_WORDS + PORT_LOG_SOUND];
		int length = snprintf(words, PORT_LOG_WORDS, "port runtime: the log had grown past %lld MB: %lld KB of lines are "
			"left out here (HALO2_PORT_LOG_MB says how long it may get)\n", port_log_most >> 20, (omitted + 1023) >> 10);
		char *begin;
		length += port_log_sound_left_out(beginning, tail_start, words + length);
		begin = last + from - length;
		memcpy(begin, words, (size_t)length);
		if (port_log_write_last(begin, (size_t)(last + PORT_LOG_PART - begin), beginning))
			left_out = omitted;
	}
	port_log_lines_free();
	free(room);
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
	if (port_log_take(PORT_LOG_SETTLE_MS))
		port_log_give();
}

/* Logs the path to the player's copy of the game once at startup if the path is set.
   Keep this line near the start of the log. The Windows report looks for it only in the first part.
   The programs that prepare a report for a helper use this line to find and
   remove the path (windows/report.c, linux/check-pc.sh). The Windows report
   can leave a relative path in the text.
   The settings come next (port_player_settings). */
static void port_log_say_folder(void)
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
	if (!port_log_own())
		return;
	port_log_say_folder();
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
	pthread_attr_setstacksize(&attributes, PORT_LOG_STACK_BYTES);
	pthread_create(&thread, &attributes, port_log_look, NULL); /* without it the log has no limit */
	pthread_attr_destroy(&attributes);
}
