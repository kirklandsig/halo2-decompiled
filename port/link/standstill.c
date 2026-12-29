/* port/link/standstill.c: what the log says of a game that shows no new picture any more.

   A crash has its report (port/runtime/docs/crashes.md). A game that waits for ever or goes round in a loop has none:
   the player ends it by hand, and nobody would know where it was. So start.cpp hands the count of the game's pictures
   to port_link_pictures once a second. When it has stood still for STANDSTILL_SECONDS the log gets the places of the
   game's threads, while there is still a game to ask. A slow PC may take as long to load a level: then a second line
   says that the game went on.

   On x86 Linux the main thread and the threads the program starts write their own lines when they receive a signal.
   The watch skips itself and threads that libraries start. On Windows the startup code stops one thread at a time
   to read its position. It resumes the thread before writing its line (port/runtime/windows/start_watch.h).
   On ARM the log reports when pictures
   stop and when they resume, without thread positions. The watch skips a paused phone game (data_given_up.c's watch_maps). */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../runtime/host_faults.h"

/* Longer than a level's start takes on a busy PC, and shorter than most players wait before they end the program. */
#define STANDSTILL_SECONDS 10
/* So many are written of one run. A slow PC has one at the start of each level, and the last may be the one that the
   player asks about; a PC that needs so long for every picture would fill its log. */
#define STANDSTILLS_SAID 20

/* Write a line to the log. WORDS is a printf format with one %d, for SECONDS. The line goes past the C library's
   stream, whose lock the thread that stands still may hold. */
static void say(const char *words, int seconds)
{
	char line[160];
	const int length = snprintf(line, sizeof(line), words, seconds);
	if (write(2, line, (size_t)length) < 0)
		return; /* nobody reads the log */
}

#if defined(__linux__) && defined(__i386__)

#include <signal.h>

/* thread_start.c's; a weak name, null in a program without it, as sse_fixup.c's port_fault_thread_place is here */
void port_link_threads_signal(int signal_number) __attribute__((weak));
#pragma weak port_fault_thread_place

/* The signal's handler: the thread that got it writes its place. */
static void asked_for_place(int signal_number, siginfo_t *information, void *context)
{
	(void)signal_number;
	(void)information;
	port_fault_thread_place(context);
}

/* Ask the main thread and the program's other recorded threads to log where they are.
   thread_start.c skips the calling thread and threads that libraries start.
   Use SIGURG because the system ignores it by default and few programs use it.
   Leave the signal alone if a library already handles it or ignores it explicitly. */
static void say_places(void)
{
	struct sigaction now, ours;
	if (!port_fault_thread_place || !port_link_threads_signal || sigaction(SIGURG, NULL, &now) != 0)
		return;
	if (now.sa_handler != SIG_DFL && now.sa_sigaction != asked_for_place)
		return;
	memset(&ours, 0, sizeof(ours));
	ours.sa_sigaction = asked_for_place;
	ours.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
	sigemptyset(&ours.sa_mask);
	if (sigaction(SIGURG, &ours, NULL) == 0)
		port_link_threads_signal(SIGURG);
}

#elif defined(_WIN32)

#pragma weak port_windows_threads_places

/* Have the start-up write the places of the game's threads. */
static void say_places(void)
{
	if (port_windows_threads_places)
		port_windows_threads_places();
}

#else

/* On ARM nothing reads the threads' places. */
static void say_places(void)
{
}

#endif

/* Tell the watch how many pictures the game has finished so far (DRAWN), and have it write to the log when they stop and
   when they come again. Call it once a second, always from the same thread. */
void port_link_pictures(unsigned long drawn);
void port_link_pictures(unsigned long drawn)
{
	static unsigned long before;
	static int seconds, said;
	if (drawn == before)
	{
		if (++seconds == STANDSTILL_SECONDS && ++said <= STANDSTILLS_SAID)
		{
			say("port link: no new picture for %d s\n", seconds);
			say_places();
		}
		return;
	}
	if (seconds >= STANDSTILL_SECONDS && said <= STANDSTILLS_SAID)
		say("port link: a new picture again, after %d s\n", seconds);
	before = drawn;
	seconds = 0;
}
