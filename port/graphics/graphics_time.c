/* port/graphics/graphics_time.c: where a frame's time goes. The drawing
   thread's time is split into the device's parts (the vertex stage, a draw's
   triangles, the backend's recording, its texture uploads and pipelines, the
   game's memory to and from the backend's images, the waits for the host
   device, the software rasteriser, the clears, the present, the check, the
   frame file and the wait for the presentation interval); the time in no part
   is the game's own (its code, and the device's calls too small to have a
   part). Each part's time is its own: a part entered inside another is taken
   out of the outer one's. A frame runs from the end of one D3DDevice_Swap to
   the end of the next; the first from the first part entered.

   Only one thread is measured: the first to enter a part (the game's main
   thread, which creates the device and draws every frame); another thread's
   parts are counted, not timed. The notes (graphics_frame_notes.c) give the totals;
   with HALO2_PORT_GRAPHICS_TIMES naming a file, a row per presented frame is
   written to it (a header line first, then each frame's number, its time and
   each part's, in microseconds, its waits for the host device, its draws and
   triangles, and what the backend recorded: render passes, passes on another
   framebuffer than the pass before, layout changes and copies, which a host
   device may have to finish one by one). Measuring costs two clock reads per
   part entered, a few per draw.

   Two clock reads for each part of each draw are 4% of the Vulkan path's main
   thread, so all parts are timed only when something reads their times: the
   Android report, the frame times file or the frame notes
   (HALO2_PORT_FRAME_FILE, whose "time:" lines give the totals). Else only the
   rare and long steps are (port_time_rare: a shader made, a texture made ready,
   a wait for the card), some tens of clock reads in a frame, for the log's
   lines about slow frames (graphics_slow.c); the other parts' time is then the
   game's. With HALO2_PORT_SLOW_FRAMES=0 too no clock is read. The notes' other
   counts (passes, layout changes, copies) are kept in any case. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_target.h"
#include "graphics_time.h"
#ifdef PORT_ANDROID_APP
#include "graphics_shapes.h"
#include "../android/host/pictures.h"
#endif

/* the parts' names in the file's header and the notes, in their order */
static char const *const port_time_names[PORT_TIME_PARTS] = {
	"game", "push", "vertex", "draw", "record", "hash", "texture", "pipeline", "memory", "wait", "raster", "clear",
	"present", "check", "file", "pace"
};

/* the measured thread, kept as its host thread id in a plain static
   (no thread-local variable, which the port's Windows build
   cannot provide). port_time_claimed is 0 until a thread has taken the
   place, 1 while the winner writes its id, 2 once the id can be read. */
#ifdef _WIN32
typedef unsigned long port_time_thread;
static port_time_thread port_time_this_thread(void)
{
	return port_host_thread_id();
}
static int port_time_same_thread(port_time_thread a, port_time_thread b)
{
	return a == b;
}
#else
typedef pthread_t port_time_thread;
static port_time_thread port_time_this_thread(void)
{
	return pthread_self();
}
static int port_time_same_thread(port_time_thread a, port_time_thread b)
{
	return pthread_equal(a, b);
}
#endif
static port_time_thread port_time_owner;
static int volatile port_time_claimed;
static unsigned long volatile port_time_other_threads;

#define PORT_TIME_DEPTH 16
static int port_time_stack[PORT_TIME_DEPTH];
static uint64_t port_time_since[PORT_TIME_DEPTH];
static int port_time_depth;
static uint64_t port_time_last, port_time_frame_start;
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
	1u << PORT_TIME_WAIT | 1u << PORT_TIME_PRESENT | 1u << PORT_TIME_CHECK | 1u << PORT_TIME_FILE | 1u << PORT_TIME_PACE;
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
static int port_time_part_now(void)
{
	int i = port_time_depth < PORT_TIME_DEPTH ? port_time_depth : PORT_TIME_DEPTH;
	while (i > 0 && port_time_stack[i - 1] == PORT_TIME_UNTIMED)
		i--;
	return i ? port_time_stack[i - 1] : PORT_TIME_GAME;
}

/* the time since the last look at the clock to the part it belongs to */
static uint64_t port_time_look(void)
{
	uint64_t const now = port_time_now();
	port_time_all.ns[port_time_part_now()] += now - port_time_last;
	port_time_last = now;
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

/* whether this thread is the measured one (the first to ask is; none
   when the times are not asked for) */
static int port_time_measured(void)
{
	if (!port_time_asked())
		return 0;
	if (port_time_claimed == 2)
		return port_time_same_thread(port_time_owner, port_time_this_thread());
	/* the first thread wins, whichever asks first; one that asks while
	   the winner is still writing its id is another thread */
	if (__sync_bool_compare_and_swap(&port_time_claimed, 0, 1))
	{
		port_time_owner = port_time_this_thread();
		port_time_first = port_time_last = port_time_frame_start = port_time_now();
		port_time_last_worked = port_time_worked();
		__sync_synchronize();
		port_time_claimed = 2;
		return 1;
	}
	return 0;
}

void port_time_enter(int part)
{
	uint64_t now = 0;
	if (!port_time_wanted)
		return;
	if (!port_time_measured())
	{
		port_time_other_threads++;
		return;
	}
	if (port_time_wanted == 1 && !(port_time_rare >> part & 1))
		part = PORT_TIME_UNTIMED;
	else
	{
		now = port_time_look();
		port_time_goes(port_time_part_now(), part);
	}
	if (port_time_depth < PORT_TIME_DEPTH)
	{
		port_time_stack[port_time_depth] = part;
		port_time_since[port_time_depth] = now;
	}
	port_time_depth++;
}

void port_time_leave(void)
{
	uint64_t now;
	int part, asker;
	if (port_time_claimed != 2 || !port_time_same_thread(port_time_owner, port_time_this_thread())
		|| port_time_depth <= 0)
		return;
	if (port_time_depth <= PORT_TIME_DEPTH && port_time_stack[port_time_depth - 1] == PORT_TIME_UNTIMED)
	{
		port_time_depth--;
		return;
	}
	if (port_time_depth > PORT_TIME_DEPTH)
	{
		port_time_depth--;
		return;
	}
	now = port_time_look();
	part = port_time_stack[--port_time_depth];
	port_time_goes(part, port_time_part_now());
	/* a wait for the host device, by the part that asked for it */
	if (part == PORT_TIME_WAIT)
	{
		asker = port_time_part_now();
		port_time_all.wait_ns[asker] += now - port_time_since[port_time_depth];
		port_time_all.waits[asker]++;
		port_slow_waited(now - port_time_since[port_time_depth]);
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

static FILE *port_time_file;
static int port_time_file_asked;

void port_time_frame(void)
{
	uint64_t now, ns[PORT_TIME_PARTS], frame;
	unsigned long waits = 0, draws, triangles;
	int i;
	if (!port_time_measured())
		return;
	now = port_time_look();
	frame = now - port_time_frame_start;
	port_time_frame_start = now;
	port_time_all.frames++;
	port_time_all.frame_ns += frame;
	if (frame > port_time_all.slowest_ns)
		port_time_all.slowest_ns = frame;
	for (i = 0; i < PORT_TIME_PARTS; i++)
	{
		ns[i] = port_time_all.ns[i] - port_time_at_frame.ns[i];
		waits += port_time_all.waits[i] - port_time_at_frame.waits[i];
	}
	draws = port_target_counts.backend_draws + port_target_counts.software_draws;
	triangles = port_target_counts.triangles;
	if (port_slow_wanted())
	{
		static struct port_game_waits waits_at_frame;
		struct port_slow_frame slow;
		uint64_t const worked = port_time_worked();
		memset(&slow, 0, sizeof(slow));
		slow.frame_ns = frame;
		memcpy(slow.ns, ns, sizeof(slow.ns));
		port_time_worked_outside += worked - port_time_last_worked;
		port_time_last_worked = worked;
		slow.worked_ns = worked ? port_time_worked_outside : frame;
		port_time_worked_outside = 0;
		port_time_waits(&slow.waits, &waits_at_frame);
		slow.held = port_time_blank_waits > 1 ? port_time_blank_waits - 1 : 0;
		slow.second = (unsigned long)((now - port_time_first) / 1000000000u);
		slow.draws = draws - port_time_at_frame.draws;
		slow.triangles = triangles - port_time_at_frame.triangles;
		slow.on_card = port_vulkan_on();
#ifdef PORT_ANDROID_APP
		measure_picture(&slow);
#endif
		if (port_slow_over())
			port_slow_frame(&slow);
	}
	port_time_blank_waits = 0;
	if (!port_time_file_asked)
	{
		char const *path = getenv("HALO2_PORT_GRAPHICS_TIMES");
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
	if (port_time_file)
	{
		fprintf(port_time_file, "%lu\t%llu", port_time_all.frames, (unsigned long long)(frame / 1000));
		for (i = 0; i < PORT_TIME_PARTS; i++)
			fprintf(port_time_file, "\t%llu", (unsigned long long)(ns[i] / 1000));
		fprintf(port_time_file, "\t%lu\t%lu\t%lu", waits, draws - port_time_at_frame.draws,
			triangles - port_time_at_frame.triangles);
		for (i = 0; i < 4; i++)
			fprintf(port_time_file, "\t%lu", port_time_all.counts[i] - port_time_all.counts_at_frame[i]);
		{
			/* the frame's processor time of the thread that presents it,
			   in microseconds: what of the frame was its own work and not
			   a wait for a processor other programs had (0 where the host
			   has no such clock) */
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
		fprintf(port_time_file, "\n");
		/* each row whole on the disk: a run is often ended by its time
		   limit */
		fflush(port_time_file);
	}
	for (i = 0; i < 4; i++)
		port_time_all.counts_at_frame[i] = port_time_all.counts[i];
	port_time_at_frame = port_time_all;
	port_time_at_frame.draws = draws;
	port_time_at_frame.triangles = triangles;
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
