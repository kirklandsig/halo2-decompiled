/* port/graphics/graphics_time.c measures where a frame's time goes.
   Start with port_time_enter and port_time_leave to see how a thread
   charges time to a part. Follow port_time_frame to see how the sums
   become a report and a row in the times file.

   The drawing thread's time is split into the device's parts (the vertex stage, a draw's
   triangles, the backend's recording, its texture uploads and pipelines, the
   game's memory to and from the backend's images, the waits for the host
   device, the software rasteriser, the clears, the present, the check, the
   frame file and the wait for the presentation interval); the time in no part
   is the game's own (its code, and the device's calls too small to have a
   part). Each part's time is its own: a part entered inside another is taken
   out of the outer one's. A frame runs from just after the pace wait in one
   D3DDevice_Swap to the same point in the next; the first from the first part entered.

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
   (the first framebuffer counts), pipeline barriers and copies, which a host
   device may have to finish one by one). Measuring costs two clock reads per
   part entered, a few per draw.

   Two clock reads for each part of each draw are 4% of the Vulkan path's main
   thread, so all parts are timed only when something reads their times: the
   Android report, the log for a rate that stays low, the frame times file or
   the frame notes (HALO2_PORT_FRAME_FILE, whose "time:" lines give the totals). Else only the
   rare and long steps are (port_time_rare: a shader made, a texture made ready,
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

#include "graphics_target.h"
#include "graphics_thread_id.h"
#include "graphics_time.h"
#ifdef PORT_ANDROID_APP
#include "graphics_shapes.h"
#include "../android/host/pictures.h"
#endif

/* the parts' names in the file's header and the notes, in their order */
static char const *const port_time_names[PORT_TIME_PARTS] = {
	"game", "push", "vertex", "draw", "record", "compared", "texture", "pipeline", "memory", "wait", "raster", "clear",
	"present", "check", "file", "pace", "second"
};

/* a measured thread: the parts it is in, the innermost last, and when it last looked at the clock.
   `claimed` is 0 until a thread has taken the place, 1 while the winner writes its id, 2 once the id
   can be read */
#define PORT_TIME_DEPTH 16
struct port_time_line
{
	port_thread_id thread;
	int volatile claimed;
	int stack[PORT_TIME_DEPTH];
	uint64_t since[PORT_TIME_DEPTH];
	int depth;
	uint64_t last;
};
static struct port_time_line port_time_game, port_time_second;
static unsigned long volatile port_time_other_threads;

static uint64_t port_time_frame_start;
/* the measured thread's processor time: at its last look, and what it had since
   the last frame outside the rare parts */
static uint64_t port_time_last_worked, port_time_worked_outside;
static unsigned long port_time_blank_waits; /* since the last frame */
static uint64_t port_time_first;

static struct port_time_totals port_time_all;
static struct port_time_totals port_time_at_frame;

static uint64_t port_time_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
}

/* which parts are timed: 0 none, 1 the rare ones, 2 all; -1 until asked.
   Two threads asking at once both find the same answer */
#ifdef PORT_ANDROID_APP
/* The shared report needs the vertex and drawing clocks even without a file. */
static int volatile port_time_wanted = 2;
#else
static int volatile port_time_wanted = -1;
#endif

static int port_time_asked(void)
{
	if (port_time_wanted < 0)
	{
		char const *times = getenv("HALO2_PORT_GRAPHICS_TIMES");
		char const *frames = getenv("HALO2_PORT_FRAME_FILE");
		port_time_wanted = (times && *times) || (frames && *frames) ? 2 : port_slow_over() != 0;
	}
	return port_time_wanted;
}

/* whether somebody reads what the thread worked and waited: the lines about
   slow frames, or the app's report */
static int port_slow_wanted(void)
{
#ifdef PORT_ANDROID_APP
	return 1;
#else
	return port_slow_over() != 0;
#endif
}

/* the parts that come some tens of times in a frame at most, and may be
   long */
static unsigned const port_time_rare = 1u << PORT_TIME_TEXTURE | 1u << PORT_TIME_PIPELINE | 1u << PORT_TIME_MEMORY |
	1u << PORT_TIME_WAIT | 1u << PORT_TIME_PRESENT | 1u << PORT_TIME_CHECK | 1u << PORT_TIME_FILE | 1u << PORT_TIME_PACE |
	1u << PORT_TIME_SECOND;
#define PORT_TIME_UNTIMED (-1)           /* on the stack: a part entered and not timed */

/* the clock in nanoseconds where any times are read, else 0 */
uint64_t port_time_clock(void)
{
	return port_time_asked() ? port_time_now() : 0;
}

/* the measured thread's processor time, 0 where the host does not count it.
   (Windows counts it in steps of about 16 ms, so it is a rough number of one
   frame there) */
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
static int port_time_part_now(struct port_time_line const *line)
{
	int i = line->depth < PORT_TIME_DEPTH ? line->depth : PORT_TIME_DEPTH;
	while (i > 0 && line->stack[i - 1] == PORT_TIME_UNTIMED)
		i--;
	return i ? line->stack[i - 1] : PORT_TIME_GAME;
}

/* the time since the last look at the clock to the part it belongs to. (The second thread in no part
   runs small calls or has nothing to do: that is no part of a frame.) The two threads never add to
   the same sum at once: the parts are the device's, which has one owner at a time */
static uint64_t port_time_look(struct port_time_line *line)
{
	uint64_t const now = port_time_now(), took = now - line->last;
	int const part = port_time_part_now(line);
	line->last = now;
	if (line == &port_time_second && part == PORT_TIME_GAME)
		return now;
	port_time_all.ns[part] += took;
	if (line == &port_time_second)
		port_time_all.beside_ns[part] += took;
	return now;
}

static int port_time_is_rare(int part)
{
	return part >= 0 && (port_time_rare >> part & 1);
}

/* the thread goes from one part to another. In the rare ones it may sleep, or
   a driver works for it. What it works in the others is asked for only where
   it comes to a rare one or leaves it, some tens of times in a frame: the
   system's call for it takes longer than a look at the clock, and a frame has
   thousands of draws' parts */
static void port_time_goes(int from, int to)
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

/* whether this thread is the one a place was taken by */
static int port_time_is(struct port_time_line const *line)
{
	return line->claimed == 2 && port_same_thread(line->thread, port_this_thread());
}

/* whether this thread is the game's (the first to ask is; none when the
   times are not asked for) */
static int port_time_measured(void)
{
	if (!port_time_asked())
		return 0;
	/* the first thread wins, whichever asks first; one that asks while
	   the winner is still writing its id is another thread */
	if (!port_time_game.claimed && __sync_bool_compare_and_swap(&port_time_game.claimed, 0, 1))
	{
		port_time_game.thread = port_this_thread();
		port_time_first = port_time_game.last = port_time_frame_start = port_time_now();
		port_time_last_worked = port_time_worked();
		__sync_synchronize();
		port_time_game.claimed = 2;
		return 1;
	}
	return port_time_is(&port_time_game);
}

void port_time_second_thread(void)
{
	port_time_second.claimed = 1;
	port_time_second.thread = port_this_thread();
	port_time_second.depth = 0;
	__sync_synchronize();
	port_time_second.claimed = 2;
}

void port_time_enter(int part)
{
	struct port_time_line *line = &port_time_game;
	uint64_t now = 0;
	if (!port_time_wanted)
		return;
	if (!port_time_measured())
	{
		if (!port_time_wanted)
			return;
		if (!port_time_is(&port_time_second))
		{
			port_time_other_threads++;
			return;
		}
		line = &port_time_second;
	}
	if (port_time_wanted == 1 && !(port_time_rare >> part & 1))
		part = PORT_TIME_UNTIMED;
	else
	{
		now = port_time_look(line);
		if (line == &port_time_game)
			port_time_goes(port_time_part_now(line), part);
	}
	if (line->depth < PORT_TIME_DEPTH)
	{
		line->stack[line->depth] = part;
		line->since[line->depth] = now;
	}
	line->depth++;
}

void port_time_leave(void)
{
	struct port_time_line *const line = port_time_is(&port_time_game) ? &port_time_game :
		port_time_is(&port_time_second) ? &port_time_second : NULL;
	uint64_t now;
	int part, asker;
	if (!line || line->depth <= 0)
		return;
	if (line->depth <= PORT_TIME_DEPTH && line->stack[line->depth - 1] == PORT_TIME_UNTIMED)
	{
		line->depth--;
		return;
	}
	if (line->depth > PORT_TIME_DEPTH)
	{
		line->depth--;
		return;
	}
	now = port_time_look(line);
	part = line->stack[--line->depth];
	if (line == &port_time_game)
		port_time_goes(part, port_time_part_now(line));
	/* a wait for the host device, by the part that asked for it */
	if (part == PORT_TIME_WAIT)
	{
		asker = port_time_part_now(line);
		port_time_all.wait_ns[asker] += now - line->since[line->depth];
		port_time_all.waits[asker]++;
		port_slow_waited(now - line->since[line->depth]);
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

/* Times and waits cover one frame. Draws and triangles are running totals at its end. */
struct port_frame_time
{
	uint64_t frame_ns, ns[PORT_TIME_PARTS];
	unsigned long waits, draws, triangles;
};

/* Count the finished frame and measure each part since the previous swap. */
static void port_time_measure_frame(uint64_t now, struct port_frame_time *frame)
{
	int i;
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
	frame->draws = port_target_counts.backend_draws + port_target_counts.software_draws;
	frame->triangles = port_target_counts.triangles;
}

/* Add the threads' work and waits for the Android report and the slow frame log. */
static void port_time_report_frame(uint64_t now, struct port_frame_time const *frame)
{
	static struct port_game_waits waits_at_frame;
	struct port_slow_frame slow;
	int i;
	uint64_t const worked = port_time_worked();
	memset(&slow, 0, sizeof(slow));
	slow.frame_ns = frame->frame_ns;
	memcpy(slow.ns, frame->ns, sizeof(slow.ns));
	for (i = 0; i < PORT_TIME_PARTS; i++)
		slow.beside_ns[i] = port_time_all.beside_ns[i] - port_time_at_frame.beside_ns[i];
	port_time_worked_outside += worked - port_time_last_worked;
	port_time_last_worked = worked;
	slow.worked_ns = worked ? port_time_worked_outside : frame->frame_ns;
	port_time_worked_outside = 0;
	port_time_waits(&slow.waits, &waits_at_frame);
	slow.held = port_time_blank_waits > 1 ? port_time_blank_waits - 1 : 0;
	slow.second = (unsigned long)((now - port_time_first) / 1000000000u);
	slow.draws = frame->draws - port_time_at_frame.draws;
	slow.triangles = frame->triangles - port_time_at_frame.triangles;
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

/* Write the presenting thread's processor time since the last row in microseconds.
   The first row counts from the thread's start. The value is 0 where the host has no such clock. */
static void port_time_write_cpu(void)
{
	static unsigned long long last;
	unsigned long long now = 0;
#ifdef CLOCK_THREAD_CPUTIME_ID
	struct timespec own;
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &own) == 0)
		now = own.tv_sec * 1000000ull + own.tv_nsec / 1000;
#endif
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
	fprintf(port_time_file, "\t%lu\t%lu\t%lu", frame->waits, frame->draws - port_time_at_frame.draws,
		frame->triangles - port_time_at_frame.triangles);
	for (i = 0; i < 4; i++)
		fprintf(port_time_file, "\t%lu", port_time_all.counts[i] - port_time_all.counts_at_frame[i]);
	port_time_write_cpu();
	fprintf(port_time_file, "\n");
	fflush(port_time_file);
}

/* Finish the frame after the pace wait and keep the totals for the next frame. */
void port_time_frame(void)
{
	uint64_t now;
	struct port_frame_time frame;
	int i;
	frame.waits = 0;
	if (!port_time_measured())
		return;
	now = port_time_look(&port_time_game);
	port_time_measure_frame(now, &frame);
	if (port_slow_wanted())
		port_time_report_frame(now, &frame);
	port_time_blank_waits = 0;
	if (!port_time_file_asked)
		port_time_open_file();
	if (port_time_file)
		port_time_write_row(&frame);
	for (i = 0; i < 4; i++)
		port_time_all.counts_at_frame[i] = port_time_all.counts[i];
	port_time_at_frame = port_time_all;
	port_time_at_frame.draws = frame.draws;
	port_time_at_frame.triangles = frame.triangles;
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
	if (what >= 0 && what < 4)
		port_time_all.counts[what]++;
}

void port_time_all_parts(int all)
{
	static int raised;
	if (all && port_time_wanted == 1)
	{
		raised = 1;
		port_time_wanted = 2;
	}
	else if (!all && raised)
	{
		raised = 0;
		port_time_last_worked = port_time_worked();
		port_time_wanted = 1;
	}
}

void port_time_totals_get(struct port_time_totals *out)
{
	*out = port_time_all;
	out->other_threads = port_time_other_threads;
}

char const *port_time_part_name(int part)
{
	return part >= 0 && part < PORT_TIME_PARTS ? port_time_names[part] : "?";
}
