/* port/link/start.cpp: the program's main. It prepares the end of the run, has the
   maps watched that the game gives up, and calls the game's own main function. The
   C library's start-up has run the static constructors of the game by then.

   The end. A console restarts when its game ends, so the destructors of the game's
   static objects never run there, and some of them crash: the network observer's
   does once a system link game was joined. A PC's C library runs all that was registered for
   the end, the latest first. On Linux and Windows, main registers port_link_end
   after the global destructors are registered and before port_link_begin. What
   the port registers later (the sound's end, the stop of the gamepads' motors)
   runs before port_link_end ends the process. The phone app uses the call to
   mark entry to main instead (port/compat/not_x86/app_image.c).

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
   Use the game's table header to check the table's name, size and offset
   of current. A weak declaration alone could leave the table missing. */
struct s_cache_file
{
	unsigned char unread[0x804];
};
#include "cache_file_table.h"
#include "cache_copy_requests.h"
extern __typeof__(g_cache_file_table) g_cache_file_table __attribute__((weak));
/* the game's box that speaks of a dirty or damaged disc, and what is loaded behind it */
#include "disc_error_overlay.h"
#include "main_map_resources.h"
extern __typeof__(g_disc_error_active) g_disc_error_active __attribute__((weak));
extern __typeof__(g_main_map_state) g_main_map_state __attribute__((weak));
extern long g_disc_error_image_buffer __attribute__((weak));
extern void __stdcall disc_error_on_buffer_reclaim(long address, long unused) __attribute__((weak));
extern "C" int __cdecl port_link_map_given_up(char const *path, int ends) __attribute__((weak));
extern "C" void __cdecl port_link_maps_watch(void (__cdecl *look)(void)) __attribute__((weak));
extern "C" int __cdecl port_drive_read_failed(char drive) __attribute__((weak));
/* the graphics device's: has call called on the game's thread before each picture */
extern "C" void __cdecl port_graphics_before_picture(void (__cdecl *call)(void)) __attribute__((weak));

/* standstill.c: gets the picture count after each pass over the maps */
#include "shader_pass_parameters.h"
extern __typeof__(g_render_frame_count) g_render_frame_count __attribute__((weak));
extern "C" void __cdecl port_link_pictures(unsigned long drawn) __attribute__((weak));

#include "program_lifecycle.h"

/* the runtime's: the number of the calling thread */
extern "C" unsigned long __stdcall GetCurrentThreadId(void) __attribute__((weak));

/* the name the start-up code calls, as each object format spells it */
#ifdef __ELF__
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("main");
#else
extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("_main");
#endif

/* On Linux and Windows, on_exit registers a function that gets the exit
   status. _exit ends the process at once, with none of them run. */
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
	/* On Linux use time_limit.c's exit. Returning would use libc's. */
	exit(0);
	return 0;
}
#else
static void port_link_begin() {}
static void port_link_finish() { fflush(0); }
static int port_link_return() { return 0; }
#endif

/* The maps that the game gave up. During play the game's own thread updates the list before each picture
   (hand_over_maps). The watch (look_at_maps) reads the list and none of the game's records, which may be half written.
   The game need not wait for the watch. Given room, a map gets its place when it is first given up and keeps it.
   Its path is written before given_up_count has the place and never again. From then on only the state changes, and
   only the side named beside a state may end it. */
enum e_given_up_state
{
	_given_up_not_now = 0, /* the game's: the map is not given up, or not any more */
	_given_up_now,         /* the report's: it may ask for another try */
	_given_up_try_again    /* the game's: it has to clear the map's count of failed copies */
};

struct s_given_up_map
{
	char path[sizeof(s_map_file_path)];
	long state; /* e_given_up_state */
};

/* The report itself keeps 8 in mind (data_given_up.c). A map without a place is not reported. */
enum { k_given_up_map_count = 64 };
static s_given_up_map given_up_maps[k_given_up_map_count];
static long given_up_count;

/* The count and the states are read and written with these two alone: what the other thread wrote before is there too.
   No __atomic_load_n: the game's flags promise no alignment behind a pointer, and for ARM clang makes a call of it that
   the program lacks. */
static long read_shared(long *value)
{
	return __sync_fetch_and_add(value, 0);
}

/* (only one thread may write it at a time, see e_given_up_state) */
static void write_shared(long *value, long now)
{
	__sync_bool_compare_and_swap(value, read_shared(value), now);
}

static bool is_same_map(char const *path, char const *other)
{
	while (*path && *path == *other)
		path++, other++;
	return *path == *other;
}

/* The place of a map in the list, a new one if it has none, or NULL when all are taken. For the game's thread alone. */
static s_given_up_map *given_up_place(char const *path)
{
	long const count = read_shared(&given_up_count);
	for (long i = 0; i < count; i++)
		if (is_same_map(given_up_maps[i].path, path))
			return &given_up_maps[i];
	if (count == k_given_up_map_count)
		return NULL;
	s_given_up_map *map = &given_up_maps[count];
	for (size_t i = 0; i < sizeof(map->path) - 1; i++)
		map->path[i] = path[i];
	write_shared(&given_up_count, count + 1);
	return map;
}

/* 1 if the last picture had the box about the disc and no menu behind it. The game opens the menu there after a level that
   could not be loaded. Where the menu itself could not be loaded as the game started, nothing comes. */
static long is_box_alone;

/* Takes the box down. The game itself never does, and A or Start on it ends the program: a console can only start again.
   Its picture is 0 until the game has unpacked it, and after the game took that memory back. */
static void close_disc_box(void)
{
	if (g_disc_error_image_buffer)
		disc_error_on_buffer_reclaim(g_disc_error_image_buffer, 0);
	g_disc_error_active = false;
}

/* The graphics device calls this on the game's thread before each picture (port_graphics_before_picture).
   First it clears the failure count for each requested retry that still has a record. This lets the game try the
   map again if it requests it. The box about the disc goes then too, so a retry waits until the menu is behind it. Last it
   puts the maps that are given up into the list. The game itself stops retrying at the limit in map_location_get and names
   no file. */
static void __cdecl hand_over_maps(void)
{
	if (!&g_cache_file_table)
		return;
	bool const is_box_up = &g_disc_error_active && &g_main_map_state && g_disc_error_active;
	bool const is_alone = is_box_up && g_main_map_state != _main_map_caches_active;
	write_shared(&is_box_alone, is_alone);
	long const count = read_shared(&given_up_count);
	for (long i = 0; i < count; i++)
	{
		if (is_alone || read_shared(&given_up_maps[i].state) != _given_up_try_again)
			continue;
		for (int k = 0; k < k_cache_copy_failure_record_count; k++)
			if (is_same_map(given_up_maps[i].path, g_cache_file_table.failures[k].path))
				g_cache_file_table.failures[k].failure_count = 0;
		if (is_box_up)
			close_disc_box();
		write_shared(&given_up_maps[i].state, _given_up_not_now);
	}
	for (int i = 0; i < k_cache_copy_failure_record_count; i++)
	{
		s_cache_copy_failure const *failure = &g_cache_file_table.failures[i];
		bool const given_up = failure->path[0] && failure->failure_count >= k_maximum_map_copy_failures;
		s_given_up_map *map = given_up ? given_up_place(failure->path) : NULL;
		if (map && read_shared(&map->state) == _given_up_not_now)
			write_shared(&map->state, _given_up_now);
	}
}

/* Check the states in the shared list, passing ends through so the report can distinguish shutdown.
   Checking a file can take seconds. A retry request stays in the list until the game's thread takes it,
   and the map is not reported again before that.
   While nothing is behind the box, no map is looked at once a read of the drive has failed: the game loads neither its menu
   nor its fonts again, so no line may say that it goes on. The player has to start it anew. */
static void look_at_maps(int ends)
{
	if (!port_link_map_given_up)
		return;
	long const count = read_shared(&given_up_count);
	for (long i = 0; i < count; i++)
	{
		long const state = read_shared(&given_up_maps[i].state);
		char const drive = given_up_maps[i].path[0] == 't' ? 't' : 'd';
		if ((state == _given_up_now || (ends && state == _given_up_try_again)) &&
			(ends || !read_shared(&is_box_alone) || !port_drive_read_failed || !port_drive_read_failed(drive)) &&
			port_link_map_given_up(given_up_maps[i].path, ends) && !ends)
			write_shared(&given_up_maps[i].state, _given_up_try_again);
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

static unsigned long game_thread; /* the thread that runs main, which is the game's own */

/* Ends the process with STATUS, or on Linux by the signal that asked for the end. It runs after what the port
   registered later and before the global destructors, which never run (the head of this file). It checks the
   shared list for maps the game gave up, refreshing it first only if it can tell this is the game's own thread.
   On ELF builds it also reports the SSE fix-up's counts if available. It flushes the
   streams and does not return. */
static void __cdecl port_link_end(int status, void *data)
{
	(void)data;
	if (GetCurrentThreadId && GetCurrentThreadId() == game_thread)
		hand_over_maps();
	look_at_maps(1);
	port_link_finish();
	_exit(status);
}

extern "C" int __cdecl port_link_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	if (GetCurrentThreadId)
		game_thread = GetCurrentThreadId();
	on_exit(port_link_end, 0);
	port_link_begin();
	if (&g_cache_file_table && port_graphics_before_picture)
		port_graphics_before_picture(hand_over_maps);
	if (&g_cache_file_table && port_link_maps_watch)
		port_link_maps_watch(look_while_it_runs);
	program_run();
	return port_link_return();
}
