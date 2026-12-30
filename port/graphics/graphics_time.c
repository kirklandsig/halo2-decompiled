/* port/graphics/graphics_time.c measures where a frame's time goes.
   Start with port_time_enter and port_time_leave to see how a thread
   charges time to a part. Follow port_time_frame to see how the sums
   become a report and a row in the times file.

   The game thread's time is split into the parts of enum port_time_part
   (graphics_time.h): the push words the game wrote itself, the vertex stage, a
   draw's triangles, the backend's recording, its texture comparisons, uploads
   and pipelines, the game's memory to and from the backend's images, the waits
   for the host device, the software rasterizer, the clears, the present, the
   check, the frame file, the wait for the presentation interval and the wait
   for the second thread. The time in no part
   is the game's own (its code, and the device's calls too small to have a
   part). Each timed part gets its own time. A nested part takes time
   from the enclosing part only when the nested part is timed. A frame runs
   between pace waits, the first from the first part entered.
   A queued frame also pays for the wait to take
   the device back, excluding the next tick that ran before that wait.

   The thread measured is the first to enter a part (the game's main
   thread, which creates the device and draws every frame). With a second
   thread for the drawing (graphics_second.h) its parts are timed as well:
   they join the same sums, and once more those of what ran beside the
   game, so a frame's parts may add up to more than the frame. Another
   thread's parts are counted, not timed. The notes (graphics_frame_notes.c) give the totals;
   with HALO2_PORT_GRAPHICS_TIMES naming a file, a row per presented frame is
   written to it (a header line first, then each frame's number, its time and
   each part's, in microseconds, its waits for the host device, its draws and
   triangles, and what the backend recorded: render passes, framebuffer switches
   (the first framebuffer of the run counts), pipeline barriers and copies, which a host
   device may have to finish one by one). The last column gives the game
   thread's processor time in microseconds. Each timed part costs two steady
   clock reads. The game thread also reads its processor clock at transitions
   between rare and other parts when the slow frame log or Android report needs it.

   Two clock reads for each part of each draw are 4% of the Vulkan path's main
   thread, so all parts are timed only when something reads their times: the
   Android report, the log for a rate that stays low, the frame times file or
   the frame notes (HALO2_PORT_FRAME_FILE, whose "time:" lines give the totals). Else only the
   rare and long steps are (port_time_is_rare: a shader made, a texture made ready,
   a wait for the card), some tens of clock reads in a frame, for the log's
   lines about slow frames (graphics_slow.c). An untimed part counts toward
   the innermost timed part around it. Outside all timed parts, time on the
   game thread counts toward the game. Time on the second thread is left out.
   With HALO2_PORT_SLOW_FRAMES=0 too, no clock is read. The notes' other
   counts (passes, pipeline barriers, copies) are kept in any case. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_cores.h"
#include "graphics_target.h"
#include "graphics_thread_id.h"
#include "graphics_time.h"
#include "../runtime/monotonic.h"
#ifdef PORT_ANDROID_APP
#include "graphics_shapes.h"
#include "../android/host/pictures.h"
#endif

/* the parts' names in the file's header and the notes, in their order */
static char const *const port_time_names[PORT_TIME_PARTS] = {
	"game", "push", "vertex", "draw", "record", "compared", "texture", "pipeline", "memory", "wait", "raster", "clear",
	"present", "check", "file", "pace", "second"
};

/* A measured thread keeps its parts on a stack, innermost last, and its last clock reading.
   Only the thread that claims the record writes the id. Readers use it only in PORT_TIME_READY. */
enum { PORT_TIME_UNCLAIMED, PORT_TIME_CLAIMING, PORT_TIME_READY };
#define PORT_TIME_DEPTH 16
struct port_time_thread
{
	port_thread_id id;
	int volatile claimed;
	int stack[PORT_TIME_DEPTH];
	uint64_t since[PORT_TIME_DEPTH];
	int depth;
	uint64_t last;
};
static struct port_time_thread port_time_game, port_time_second;
static unsigned long volatile port_time_entries_on_other_threads;

static uint64_t port_time_frame_start;
/* the measured thread's processor time: at its last look, and what it had since
   the last frame outside the rare parts */
static uint64_t port_time_last_worked, port_time_worked_outside;
static unsigned long port_time_blank_waits; /* since the last frame */
static uint64_t port_time_first;

static struct port_time_totals port_time_all;
static struct port_time_totals port_time_at_frame;

/* While the reader can still write frame notes, only it updates the totals.
   The game keeps its pace and later wait here. Time under GAME after the
   pace and any new blank waits belong to the next picture. */
static struct
{
	int queued;
	uint64_t ns[PORT_TIME_PARTS];
	uint64_t game_at_pace, pace_at_pace;
} port_time_swap;

static struct
{
	uint64_t cpu, worked;
	struct port_game_waits waits;
	unsigned long held;
} port_time_sample;

enum { PORT_TIME_UNASKED = -1, PORT_TIME_OFF, PORT_TIME_RARE, PORT_TIME_ALL };
#ifdef PORT_ANDROID_APP
/* The Android report (android/host/pictures.h) needs the vertex and drawing times even without a file. */
static int volatile port_time_wanted = PORT_TIME_ALL;
#else
static int volatile port_time_wanted = PORT_TIME_UNASKED;
#endif

/* Return which parts to time. Test OFF first so a draw with timing disabled
   can return before saving registers. Two threads reading the settings at
   once find the same answer. */
static int port_time_asked(void)
{
	int wanted;
	if (port_time_wanted == PORT_TIME_OFF)
		return PORT_TIME_OFF;
	wanted = port_time_wanted;
	if (wanted == PORT_TIME_UNASKED)
	{
		char const *times = getenv("HALO2_PORT_GRAPHICS_TIMES");
		char const *frames = getenv("HALO2_PORT_FRAME_FILE");
		if ((times && *times) || (frames && *frames))
			wanted = PORT_TIME_ALL;
		else
			wanted = port_slow_over() ? PORT_TIME_RARE : PORT_TIME_OFF;
		port_time_wanted = wanted;
	}
	return wanted;
}

/* whether somebody reads what the thread worked and waited: the lines about
   slow frames, or the app's report */
#ifdef PORT_ANDROID_APP
static int port_slow_wanted(void) { return 1; }
#else
static int port_slow_wanted(void) { return port_slow_over() != 0; }
#endif

#define PORT_TIME_UNTIMED (-1)           /* on the stack: a part entered and not timed */

/* the clock in nanoseconds where any times are read, else 0 */
uint64_t port_time_clock(void)
{
	return port_time_asked() ? port_monotonic_ns() : 0;
}

/* Return this thread's processor time in nanoseconds, or 0 if the clock is unavailable or fails.
   The frame report needs that fallback. The census clock port_thread_ns in graphics_threads.c assumes success.
   Windows counts in steps of about 16 ms, so a single frame's time is approximate. */
static uint64_t port_time_worked(void)
{
#ifdef CLOCK_THREAD_CPUTIME_ID
	struct timespec own;
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &own) == 0)
		return (uint64_t)own.tv_sec * 1000000000ull + (uint64_t)own.tv_nsec;
#endif
	return 0;
}

/* the part the time belongs to now: the innermost timed one, else the
   game's */
static int port_time_part_now(struct port_time_thread const *thread)
{
	int i = thread->depth < PORT_TIME_DEPTH ? thread->depth : PORT_TIME_DEPTH;
	while (i > 0 && thread->stack[i - 1] == PORT_TIME_UNTIMED)
		i--;
	return i ? thread->stack[i - 1] : PORT_TIME_GAME;
}

/* Charge the time since the last clock reading to the current part and
   return the new reading in nanoseconds. Always advance the thread's clock.
   Outside timed parts the second thread runs small calls or has nothing
   to do, so that time does not count toward a frame.
   The two threads never add to the same sum at once because only one
   thread owns the device at a time. */
static uint64_t port_time_look(struct port_time_thread *thread)
{
	uint64_t const now = port_monotonic_ns(), took = now - thread->last;
	int const part = port_time_part_now(thread);
	thread->last = now;
	if (thread == &port_time_second && part == PORT_TIME_GAME)
		return now;
	if (thread == &port_time_game && port_time_swap.queued)
	{
		port_time_swap.ns[part] += took;
		return now;
	}
	port_time_all.ns[part] += took;
	if (thread == &port_time_second)
		port_time_all.beside_ns[part] += took;
	return now;
}

/* Count processor time outside rare parts. In the rare ones the thread may sleep, or
   a driver works for it. What it works in the others is asked for only where
   it comes to a rare one or leaves it, some tens of times in a frame: the
   system's call for it takes longer than a look at the clock, and a frame has
   thousands of draws' parts */
static void port_time_account_cpu_transition(int from, int to)
{
	uint64_t worked;
	if (port_time_is_rare(from) == port_time_is_rare(to) || !port_slow_wanted())
		return;
	worked = port_time_worked();
	if (!port_time_is_rare(from))
		port_time_worked_outside += worked - port_time_last_worked;
	port_time_last_worked = worked;
}

void port_time_blank_wait(void)
{
	port_time_blank_waits++;
}

/* Return 1 if the calling thread owns this timing record. */
static int port_time_is(struct port_time_thread const *thread)
{
	return thread->claimed == PORT_TIME_READY && port_same_thread(thread->id, port_this_thread());
}

/* Return 1 on the game thread. The first caller with timing enabled claims that role. */
static int port_time_on_game_thread(void)
{
	/* A caller that finds the winner still writing its id is another thread. */
	if (port_time_game.claimed == PORT_TIME_UNCLAIMED &&
		__sync_bool_compare_and_swap(&port_time_game.claimed, PORT_TIME_UNCLAIMED, PORT_TIME_CLAIMING))
	{
		port_time_game.id = port_this_thread();
		port_time_first = port_time_game.last = port_time_frame_start = port_monotonic_ns();
		port_time_last_worked = port_time_worked();
		__sync_synchronize();
		port_time_game.claimed = PORT_TIME_READY;
		return 1;
	}
	return port_time_is(&port_time_game);
}

void port_time_second_thread(void)
{
	port_time_second.claimed = PORT_TIME_CLAIMING;
	port_time_second.id = port_this_thread();
	port_time_second.depth = 0;
	__sync_synchronize();
	port_time_second.claimed = PORT_TIME_READY;
}

void port_time_enter(int part)
{
	struct port_time_thread *thread = &port_time_game;
	uint64_t now = 0;
	if (!port_time_asked())
		return;
	if (!port_time_on_game_thread())
	{
		if (!port_time_is(&port_time_second))
		{
			port_time_entries_on_other_threads++;
			return;
		}
		thread = &port_time_second;
	}
	if (port_time_wanted == PORT_TIME_RARE && part != PORT_TIME_GAME && !port_time_is_rare(part))
		part = PORT_TIME_UNTIMED;
	else
	{
		now = port_time_look(thread);
		if (thread == &port_time_game)
			port_time_account_cpu_transition(port_time_part_now(thread), part);
	}
	if (thread->depth < PORT_TIME_DEPTH)
	{
		thread->stack[thread->depth] = part;
		thread->since[thread->depth] = now;
	}
	thread->depth++;
}

void port_time_leave(void)
{
	struct port_time_thread *const thread = port_time_is(&port_time_game) ? &port_time_game :
		port_time_is(&port_time_second) ? &port_time_second : NULL;
	uint64_t now;
	int part, asker;
	if (!thread || thread->depth <= 0)
		return;
	if (thread->depth > PORT_TIME_DEPTH || thread->stack[thread->depth - 1] == PORT_TIME_UNTIMED)
	{
		thread->depth--;
		return;
	}
	now = port_time_look(thread);
	part = thread->stack[--thread->depth];
	if (thread == &port_time_game)
		port_time_account_cpu_transition(part, port_time_part_now(thread));
	/* a wait for the host device, by the part that asked for it */
	if (part == PORT_TIME_WAIT)
	{
		asker = port_time_part_now(thread);
		port_time_all.wait_ns[asker] += now - thread->since[thread->depth];
		port_time_all.waits[asker]++;
		port_slow_waited(now - thread->since[thread->depth]);
	}
}

/* the game's waits for another thread since the last frame (port/runtime;
   this folder's tests have none) */
extern __typeof__(port_host_game_waits) port_host_game_waits __attribute__((weak));

static void port_time_waits(struct port_game_waits *out, struct port_game_waits *at_frame)
{
	struct port_game_waits all;
	int i;
	if (!port_host_game_waits)
		return;
	port_host_game_waits(&all);
	for (i = 0; i < PORT_WORKS; i++)
		out->ns[i] = all.ns[i] - at_frame->ns[i];
	out->own_ns = all.own_ns - at_frame->own_ns;
	*at_frame = all;
}

void port_time_queue_swap(void)
{
	if (port_time_asked() && port_time_on_game_thread())
	{
		port_time_look(&port_time_game);
		port_time_swap.queued = 1;
	}
}

/* Sample the game at its own boundary, even if the last draw has yet to
   start. Sampling after the drain would include the next tick's processor
   time, file waits and possibly another call to port_blank_wait. */
static void port_time_sample_game(void)
{
	static struct port_game_waits waits_at_frame;
	port_cores_picture(0);
	port_time_sample.cpu = port_time_worked();
	if (port_slow_wanted())
	{
		port_time_sample.worked = port_time_worked_outside + port_time_sample.cpu - port_time_last_worked;
		port_time_last_worked = port_time_sample.cpu;
		port_time_worked_outside = 0;
		port_time_waits(&port_time_sample.waits, &waits_at_frame);
		port_time_sample.held = port_time_blank_waits > 1 ? port_time_blank_waits - 1 : 0;
	}
	port_time_blank_waits = 0;
}

void port_time_paced(void)
{
	if (!port_time_swap.queued)
		return;
	port_time_look(&port_time_game);
	port_time_swap.game_at_pace = port_time_swap.ns[PORT_TIME_GAME];
	port_time_swap.pace_at_pace = port_time_swap.ns[PORT_TIME_PACE];
	port_time_sample_game();
}

/* One frame's times and counts, plus the running totals to carry into the next frame. */
struct port_frame_time
{
	uint64_t frame_ns, ns[PORT_TIME_PARTS];
	unsigned long waits, draws, triangles;
	unsigned long total_draws, total_triangles;
};

/* Count the finished frame and measure each part since the previous swap. */
static void port_time_measure_frame(uint64_t now, struct port_frame_time *frame)
{
	int i;
	frame->waits = 0;
	frame->frame_ns = now - port_time_frame_start;
	port_time_frame_start = now;
	port_time_all.frames++;
	port_time_all.frame_ns += frame->frame_ns;
	if (frame->frame_ns > port_time_all.slowest_ns)
		port_time_all.slowest_ns = frame->frame_ns;
	for (i = 0; i < PORT_TIME_PARTS; i++)
	{
		frame->ns[i] = port_time_all.ns[i] - port_time_at_frame.ns[i];
		frame->waits += port_time_all.waits[i] - port_time_at_frame.waits[i];
	}
	frame->total_draws = port_target_counts.backend_draws + port_target_counts.software_draws;
	frame->total_triangles = port_target_counts.triangles;
	frame->draws = frame->total_draws - port_time_at_frame.draws;
	frame->triangles = frame->total_triangles - port_time_at_frame.triangles;
}

/* Hand the finished frame to the Android report and the slow frame log (graphics_slow.c).
   Add what they need besides the parts: the thread's processor time and its waits for another thread. */
static void port_time_report_frame(uint64_t now, struct port_frame_time const *frame)
{
	struct port_slow_frame slow;
	int i;
	memset(&slow, 0, sizeof(slow));
	slow.frame_ns = frame->frame_ns;
	memcpy(slow.ns, frame->ns, sizeof(slow.ns));
	for (i = 0; i < PORT_TIME_PARTS; i++)
		slow.beside_ns[i] = port_time_all.beside_ns[i] - port_time_at_frame.beside_ns[i];
	slow.worked_ns = port_time_sample.cpu ? port_time_sample.worked : frame->frame_ns;
	slow.waits = port_time_sample.waits;
	slow.held = port_time_sample.held;
	slow.second = (unsigned long)((now - port_time_first) / 1000000000u);
	slow.draws = frame->draws;
	slow.triangles = frame->triangles;
	slow.on_card = port_vulkan_on();
#ifdef PORT_ANDROID_APP
	measure_picture(&slow);
#endif
	if (port_slow_over())
		port_slow_frame(&slow);
}

static FILE *port_time_file;
static int port_time_file_asked;

/* Open the requested times file once and write its column names. */
static void port_time_open_file(void)
{
	char const *path = getenv("HALO2_PORT_GRAPHICS_TIMES");
	int i;
	port_time_file_asked = 1;
	if (path && *path)
	{
		port_time_file = fopen(path, "w");
		if (!port_time_file)
			port_graphics_note("graphics: the frame times' file could not be opened");
		else
		{
			fprintf(port_time_file, "frame\tus");
			for (i = 0; i < PORT_TIME_PARTS; i++)
				fprintf(port_time_file, "\t%s", port_time_names[i]);
			fprintf(port_time_file, "\twaits\tdraws\ttriangles\tpasses\tswitches\tbarriers\tcopies\tcpu\n");
		}
	}
}

/* Write the game thread's processor time since the last row in microseconds.
   The first row counts from the thread's start. The value is 0 where the host has no such clock. */
static void port_time_write_cpu(void)
{
	static unsigned long long last;
	unsigned long long const now = port_time_sample.cpu / 1000;
	fprintf(port_time_file, "\t%llu", now - last);
	last = now;
}

/* Write one frame's times and counts and flush the complete row before a run can time out. */
static void port_time_write_row(struct port_frame_time const *frame)
{
	int i;
	fprintf(port_time_file, "%lu\t%llu", port_time_all.frames, (unsigned long long)(frame->frame_ns / 1000));
	for (i = 0; i < PORT_TIME_PARTS; i++)
		fprintf(port_time_file, "\t%llu", (unsigned long long)(frame->ns[i] / 1000));
	fprintf(port_time_file, "\t%lu\t%lu\t%lu", frame->waits, frame->draws, frame->triangles);
	for (i = 0; i < PORT_COUNT_KINDS; i++)
		fprintf(port_time_file, "\t%lu", port_time_all.counts[i] - port_time_at_frame.counts[i]);
	port_time_write_cpu();
	fprintf(port_time_file, "\n");
	fflush(port_time_file);
}

/* Finish the frame after the pace wait and keep the totals for the next frame. */
void port_time_frame(void)
{
	uint64_t now, game = 0, pace = 0;
	struct port_frame_time frame;
	if (!port_time_asked())
	{
		port_cores_picture(0);
		return;
	}
	if (!port_time_on_game_thread())
		return;
	now = port_time_look(&port_time_game);
	if (port_time_swap.queued)
	{
		int i;
		game = port_time_swap.ns[PORT_TIME_GAME] - port_time_swap.game_at_pace;
		pace = port_time_swap.ns[PORT_TIME_PACE] - port_time_swap.pace_at_pace;
		for (i = 0; i < PORT_TIME_PARTS; i++)
			port_time_all.ns[i] += port_time_swap.ns[i];
		port_time_all.ns[PORT_TIME_GAME] -= game;
		port_time_all.ns[PORT_TIME_PACE] -= pace;
		memset(&port_time_swap, 0, sizeof(port_time_swap));
	}
	else
		port_time_sample_game();
	port_time_measure_frame(now - game - pace, &frame);
	if (port_slow_wanted())
		port_time_report_frame(now, &frame);
	if (!port_time_file_asked)
		port_time_open_file();
	if (port_time_file)
		port_time_write_row(&frame);
	port_time_at_frame = port_time_all;
	port_time_at_frame.draws = frame.total_draws;
	port_time_at_frame.triangles = frame.total_triangles;
	port_time_all.ns[PORT_TIME_GAME] += game;
	port_time_all.ns[PORT_TIME_PACE] += pace;
}

/* the backend's recording, counted on any thread (it records under its
   lock) */
static uint64_t port_time_last_framebuffer;

void port_time_pass(uint64_t framebuffer)
{
	port_time_all.counts[PORT_COUNT_PASSES]++;
	if (framebuffer != port_time_last_framebuffer)
		port_time_all.counts[PORT_COUNT_SWITCHES]++;
	port_time_last_framebuffer = framebuffer;
}

unsigned long port_time_passes(void)
{
	return port_time_all.counts[PORT_COUNT_PASSES];
}

void port_time_count(int what)
{
	if (what >= 0 && what < PORT_COUNT_KINDS)
		port_time_all.counts[what]++;
}

void port_time_all_parts(int all)
{
	static int raised;
	if (all && port_time_wanted == PORT_TIME_RARE)
	{
		raised = 1;
		port_time_wanted = PORT_TIME_ALL;
	}
	else if (!all && raised)
	{
		raised = 0;
		port_time_last_worked = port_time_worked();
		port_time_wanted = PORT_TIME_RARE;
	}
}

void port_time_totals_get(struct port_time_totals *out)
{
	*out = port_time_all;
	out->other_threads = port_time_entries_on_other_threads;
}

char const *port_time_part_name(int part)
{
	return part >= 0 && part < PORT_TIME_PARTS ? port_time_names[part] : "?";
}
