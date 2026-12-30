/* port/link/start.cpp: the program's main. It prepares the end of the run, has the
   maps watched that the game gives up, and calls the game's own main function. The
   C library's start-up has run the static constructors of the game by then.

   The end. A console restarts when its game ends, so the destructors of the game's
   static objects never run there, and some of them crash: the network observer's
   does once a system link game was joined. A PC's C library runs all that was registered for
   the end, the latest first. The destructors were registered before main. So main
   registers port_link_end before anything else, and that ends the process: what the
   port registers later (the sound's end, the stop of the gamepads' motors) runs
   before it, and the destructors never do.

   On Linux time_limit.c has the ways to end a run from outside, and an exit of its
   own that lets one thread alone end the program. thread_start.c lists the threads.
   standstill.c looks whether the game still shows pictures.
   Their functions are weak names here, as the runtime's and the map watcher's are: a
   test's program links without those files, and the part is left out.

   The file is built as a game file is, so what is declared here has the game's
   calling convention unless it says __cdecl. */

#include <stddef.h>
#include <stdio.h>

/* Read the failed copy records from the game's map file table.
   Each file slot before those records takes 0x804 bytes for a handle and a
   map header (include/maps/cache_file_record.h). We need the size to locate the
   records but never read the slots.
   Use the game's table header so a change to its name or layout stops the
   build. A weak declaration alone could leave the table missing. */
struct s_cache_file
{
	unsigned char unread[0x804];
};
#include "cache_file_table.h"
#include "cache_copy_requests.h"
extern __typeof__(g_cache_file_table) g_cache_file_table __attribute__((weak));
extern "C" int __cdecl port_link_map_given_up(char const *path, int ends) __attribute__((weak));
extern "C" void __cdecl port_link_maps_watch(void (__cdecl *look)(void)) __attribute__((weak));

/* standstill.c: is told once a second how many pictures the game has finished */
#include "shader_pass_parameters.h"
extern __typeof__(g_render_frame_count) g_render_frame_count __attribute__((weak));
extern "C" void __cdecl port_link_pictures(unsigned long drawn) __attribute__((weak));

#include "program_lifecycle.h"

/* the name the start-up code calls, as each object format spells it */
#ifdef __ELF__
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("main");
#else
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("_main");
#endif

/* the C library's: on_exit registers a function for the end that is given the
   status, and _exit ends the process at once, with none of them run */
extern "C" int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);
extern "C" void __cdecl _exit(int status);
#ifdef __ELF__
extern "C" void __cdecl exit(int status);

/* time_limit.c: begins to take the time limit and the signals from outside; ends the
   process by the signal that asked for the end, if one did */
extern "C" void __cdecl port_link_time_ready(void) __asm__("port_link_time_ready") __attribute__((weak));
extern "C" void __cdecl port_link_signal_end(void) __asm__("port_link_signal_end") __attribute__((weak));
/* thread_start.c: writes the main thread into the threads' table */
extern "C" void __cdecl port_link_thread_main(void) __asm__("port_link_thread_main") __attribute__((weak));
/* Return the number of SSE instructions the runtime completes for the game,
   including moves and packed arithmetic (host_faults.h). Store the number of
   distinct instruction addresses in *places, up to 64.
   Use write for the report because the game's headers have no standard error. */
extern "C" unsigned long __cdecl port_link_fixup_count(unsigned long *places) __asm__("port_sse_fixup_count")
	__attribute__((weak));
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);

/* these two put a text, and a number in decimal digits, at *at and move it on */
static void port_link_put(char **at, const char *text)
{
	while (*text)
		*(*at)++ = *text++;
}

static void port_link_put_number(char **at, unsigned long value)
{
	char digits[16];
	int n = 0;
	do
		digits[n++] = (char)('0' + value % 10);
	while ((value /= 10) != 0);
	while (n > 0)
		*(*at)++ = digits[--n];
}

static void port_link_begin()
{
	if (port_link_thread_main)
		port_link_thread_main();
	if (port_link_time_ready)
		port_link_time_ready();
}

static void port_link_finish()
{
	if (port_link_fixup_count)
	{
		/* port/link.py puts these counts into its note of the run */
		char line[128], *at = line;
		unsigned long places = 0, moves = port_link_fixup_count(&places);
		port_link_put(&at, "port link: sse fix-up: ");
		port_link_put_number(&at, moves);
		port_link_put(&at, " moves made unaligned in the run, at ");
		port_link_put_number(&at, places);
		port_link_put(&at, places == 1 ? " place\n" : " places\n");
		write(2, line, (unsigned long)(at - line));
	}
	fflush(0);
	if (port_link_signal_end)
		port_link_signal_end();
}

static int port_link_return()
{
	/* Use time_limit.c's exit. Returning would call the C library's own exit. */
	exit(0);
	return 0;
}
#else
static void port_link_begin() {}
static void port_link_finish() { fflush(0); }
static int port_link_return() { return 0; }
#endif

/* Report each map the game gave up copying. The game plays from its own
   copy and stops retrying at the limit in map_location_get without naming
   the file. Pass ends through so the report can distinguish shutdown.
   Where the answer is that the game should try again, clear its count.
   The game checks which map to request every frame. The game
   itself no longer writes to a record at the limit unless it needs the place
   for another map, whose count may then be one too low. */
static void look_at_maps(int ends)
{
	if (!&g_cache_file_table || !port_link_map_given_up)
		return;
	for (int i = 0; i < k_cache_copy_failure_record_count; i++)
	{
		s_cache_copy_failure *failure = &g_cache_file_table.failures[i];
		bool const given_up = failure->path[0] && failure->failure_count >= k_maximum_map_copy_failures;
		if (given_up && port_link_map_given_up(failure->path, ends))
			failure->failure_count = 0;
	}
}

/* Check for maps the game gives up copying and pass the renderer's frame counter
   to the standstill watch. The map watcher waits a second before each call.
   On a phone it also waits for a paused game to resume or receive a stop request. */
static void __cdecl look_while_it_runs(void)
{
	look_at_maps(0);
	if (&g_render_frame_count && port_link_pictures)
		port_link_pictures((unsigned long)g_render_frame_count);
}

/* Ends the process with STATUS, or on Linux by the signal that asked for the end. It runs after what the port
   registered and before the game's destructors, which never run (the head of this file). First it reports the maps
   that the game gave up. On ELF builds it also reports the SSE fix-up's counts if available.
   It flushes the streams and does not return. */
static void __cdecl port_link_end(int status, void *data)
{
	(void)data;
	look_at_maps(1);
	port_link_finish();
	_exit(status);
}

extern "C" int __cdecl port_link_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	on_exit(port_link_end, 0);
	port_link_begin();
	if (&g_cache_file_table && port_link_maps_watch)
		port_link_maps_watch(look_while_it_runs);
	program_run();
	return port_link_return();
}
