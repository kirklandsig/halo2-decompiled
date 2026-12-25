/* port/link/start.cpp: the port's start-up for a run on the host.

   The image's entry point is the host's own start-up code: it prepares the
   C library and runs every game file's static constructors, then calls
   main. main calls the game's own main function, retail 0x12190, the one
   the console's start-up code enters (src/program_lifecycle.cpp). That
   function never returns on the console: it ends by handing the memory
   back and rebooting. A run under the host stops at the first name the
   image still lacks: port/link.py gives every missing function a stand-in
   that says which name was called and from where, then ends the process.

   The end of a run. The console never runs the game's exit-time
   destructors: its game ends by rebooting. On the host the C library runs
   every exit-time function when the process exits (the port's dashboard
   launch ends the program that way, and so does a return from main), and
   the game's static objects register their destructors there while the
   static constructors run, before main (29 of them in 22 files, the
   network observer among them, whose destructor faults after a system link
   join). So main first registers port_link_end, which ends the process at
   once with the exit status. The C library calls exit-time functions in
   the reverse order of their registration: the port's own ones, registered
   later (the sound device's output, the push buffer recorder), still run
   first; the game's destructors, registered earlier, never run. Before it
   ends the process, port_link_end writes out the C library's streams.

   The time limit. port/link.py ends a timed run with a signal, which the
   stand-ins' handler reports; the handler then hands the
   run's end to port/link/time_limit.c, whose thread calls exit, so a timed
   run ends this way too: the port's exit-time functions run (the sound
   device's output drains and closes), then port_link_end. main starts that
   thread (port_link_time_ready) once port_link_end is registered, so a
   time limit before then ends the run at the handler. A weak
   name: an image without time_limit.c (a test's) links and starts none.
   Only in an ELF object: the port's Windows start-up has its own time
   limit.

   A signal from outside: Ctrl+C, a termination request or the
   terminal's hang-up, each taken by time_limit.c's handler where its
   action is still the default when main starts, ends the run through
   exit the same way; port_link_end then ends the process by that same
   signal (time_limit.c's port_link_signal_end, also weak), so whoever
   started the run sees the signal's end, after the port's exit-time
   functions have run.

   One end: time_limit.c defines the image's exit, which lets
   the first thread that calls it end the run and holds any other there.
   So main ends in a call of exit, not in a return: after a return the C
   library's start-up calls its own exit, past that one.

   The threads' table: main writes the main thread's row into
   port/link/thread_start.c's table first (port_link_thread_main, weak:
   an image without that file writes none), after the static
   constructors, so the row says whether the runtime's constructor gave
   the main thread its alternate stack.

   The SSE fix-up's count: at the end of a run port_link_end
   writes how many of the game's aligned moves the port runtime's fix-up
   made unaligned in the whole run, and at how many places, one line on
   the standard error (port_sse_fixup_moves, weak: an image without the
   runtime writes none); the runtime itself says the count only at 1,000
   moves and each power of ten after. port/link.py adds it to the run's
   note.

   A map the game gave up. The game's table of the maps it copies to its own
   drive counts the tries that failed, and a map that failed three times is not
   tried again (map_location_get). Once a second, and once more as the program
   ends, each such file's name goes to port/link/data_folder.c, which finds out what
   is wrong with the file and says it, each file once (weak names all: a test's
   image has neither the table nor that file).

   The gamepad's motors need no call here. The runtime stops them itself
   from an exit-time function of its own, which the game's first input
   start-up call registers: later than port_link_end, so it has run by
   the time port_link_end ends the process, on every way into the C
   library's exit. Before that first call no motor has been set.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so the declarations below take the game's calling
   convention and object name on every compiler and target, and the two
   host C library functions and the callback are C calls by their plain
   names. main itself is a C call under the name the start-up code calls:
   the plain label main in an ELF object, and main's C name as the object
   format spells it elsewhere (an underscore first in a COFF object, where
   the port's Windows start-up calls it). */

#include <stddef.h>
#include <stdio.h>

/* the game's table of its map files, of which only the maps it copied are
   read here. (By the game's own header, so that a table that gets another name
   or form there stops the build: the weak name alone would go unnoticed.) */
struct s_cache_file
{
	unsigned char unread[0x804];
};
#include "cache_file_table.h"
extern __typeof__(g_cache_file_table) g_cache_file_table __attribute__((weak));
extern "C" void __cdecl port_link_map_given_up(char const *path, int ends) __attribute__((weak));
extern "C" void __cdecl port_link_maps_watch(void (__cdecl *look)(void)) __attribute__((weak));

#include "program_lifecycle.h"

#ifdef __ELF__
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("main");
#else
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("_main");
#endif

/* the host C library's exit-time registration that passes the exit status,
   and its immediate exit, which runs no exit-time function */
extern "C" int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);
extern "C" void __cdecl _exit(int status);
#ifdef __ELF__
extern "C" void __cdecl exit(int status);
#endif

#ifdef __ELF__
/* port/link/time_limit.c's thread that ends a timed run through exit, and
   its end by the signal from outside that asked the run's end */
extern "C" void __cdecl port_link_time_ready(void) __asm__("port_link_time_ready") __attribute__((weak));
extern "C" void __cdecl port_link_signal_end(void) __asm__("port_link_signal_end") __attribute__((weak));
/* port/link/thread_start.c's row for the main thread in its threads' table */
extern "C" void __cdecl port_link_thread_main(void) __asm__("port_link_thread_main") __attribute__((weak));
/* the port runtime's count of the moves its SSE fix-up made (host_faults.h),
   and the host's write, which the line goes out by (the game's headers
   declare no standard error stream) */
extern "C" unsigned long __cdecl port_link_fixup_moves(unsigned long *places) __asm__("port_sse_fixup_moves")
	__attribute__((weak));
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);

/* text and a decimal number, appended at *at */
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
#endif

/* the tries after which the game takes a map for one it cannot have */
#define COPIES_TRIED 3

static void look_at_maps(int ends)
{
	if (!&g_cache_file_table || !port_link_map_given_up)
		return;
	for (int i = 0; i < MAXIMUM_CACHE_COPIES; i++)
	{
		s_cache_copy const *copy = &g_cache_file_table.copies[i];
		if (copy->path[0] && copy->failure_count >= COPIES_TRIED)
			port_link_map_given_up(copy->path, ends);
	}
}

static void __cdecl look_while_it_runs(void)
{
	look_at_maps(0);
}

static void __cdecl port_link_end(int status, void *data)
{
	(void)data;
	look_at_maps(1);
#ifdef __ELF__
	if (port_link_fixup_moves)
	{
		char line[128], *at = line;
		unsigned long places = 0, moves = port_link_fixup_moves(&places);
		port_link_put(&at, "port link: sse fix-up: ");
		port_link_put_number(&at, moves);
		port_link_put(&at, " moves made unaligned in the run, at ");
		port_link_put_number(&at, places);
		port_link_put(&at, places == 1 ? " place\n" : " places\n");
		write(2, line, (unsigned long)(at - line));
	}
#endif
	fflush(0);
#ifdef __ELF__
	if (port_link_signal_end)
		port_link_signal_end();
#endif
	_exit(status);
}

extern "C" int __cdecl port_link_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	on_exit(port_link_end, 0);
#ifdef __ELF__
	if (port_link_thread_main)
		port_link_thread_main();
	if (port_link_time_ready)
		port_link_time_ready();
#endif
	if (&g_cache_file_table && port_link_maps_watch)
		port_link_maps_watch(look_while_it_runs);
	program_run();
#ifdef __ELF__
	/* not a return: the C library's start-up would call its own exit, past
	   time_limit.c's, which lets one thread alone end the run */
	exit(0);
#endif
	return 0;
}
