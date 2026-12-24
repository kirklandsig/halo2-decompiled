/* port/graphics/graphics_time.c: where a frame's time goes (round 349).
   The drawing thread's time is split into the device's parts (the
   vertex stage, a draw's triangles, the backend's recording, its texture
   uploads and pipelines, the game's memory to and from the backend's
   images, the waits for the host device, the software rasteriser, the
   clears, the present, the check, the frame file and the wait for the
   presentation interval); the time in no part is the game's own (its
   code, and the device's calls too small to have a part). Each part's
   time is its own: a part entered inside another is taken out of the
   outer one's. A frame runs from the end of one D3DDevice_Swap to the
   end of the next; the first from the first part entered.

   Only one thread is measured: the first to enter a part (the game's
   main thread, which creates the device and draws every frame); another
   thread's parts are counted, not timed. The notes (graphics_target.c)
   give the totals; with HALO2_PORT_GRAPHICS_TIMES naming a file, a row
   per presented frame is written to it (a header line first, then each
   frame's number, its time and each part's, in microseconds, its waits
   for the host device, its draws and triangles, and what the backend
   recorded: render passes, passes on another framebuffer than the pass
   before, layout changes and copies, which a host device may have to
   finish one by one). Measuring costs two clock reads per part entered,
   a few per draw.

   Round 357 (lane 2's request 6 of its round 242): the parts are timed
   only when something reads their times, the frame times' file
   (HALO2_PORT_GRAPHICS_TIMES) or the frame file's notes
   (HALO2_PORT_FRAME_FILE, whose "time:" lines give the totals). With
   neither, entering and leaving a part read no clock (they were 4% of
   the Vulkan path's main thread in the first level), and the notes'
   other counts (passes, layout changes, copies) are kept as before. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics.h"

/* the parts' names in the file's header and the notes, in their order */
static char const *const port_time_names[PORT_TIME_PARTS] = {
	"game", "push", "vertex", "draw", "record", "hash", "texture", "pipeline", "memory", "wait", "raster", "clear",
	"present", "check", "file", "pace"
};

/* the measured thread, kept as its host thread id in a plain static
   (round 351: no thread-local variable, which the port's Windows build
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

static struct port_time_totals port_time_all;
static struct port_time_totals port_time_at_frame;

static uint64_t port_time_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
}

/* round 357: whether the times are read at all (the times' file or the
   frame file's notes), asked once; -1 until then. Two threads asking at
   once both find the same answer */
static int volatile port_time_wanted = -1;

static int port_time_asked(void)
{
	if (port_time_wanted < 0)
	{
		char const *times = getenv("HALO2_PORT_GRAPHICS_TIMES");
		char const *frames = getenv("HALO2_PORT_FRAME_FILE");
		port_time_wanted = (times && *times) || (frames && *frames);
	}
	return port_time_wanted;
}

/* round 370: the clock in nanoseconds where the times are read, else 0 */
uint64_t port_time_clock(void)
{
	return port_time_asked() ? port_time_now() : 0;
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
		port_time_last = port_time_frame_start = port_time_now();
		__sync_synchronize();
		port_time_claimed = 2;
		return 1;
	}
	return 0;
}

void port_time_enter(int part)
{
	uint64_t now;
	if (!port_time_wanted)
		return;
	if (!port_time_measured())
	{
		port_time_other_threads++;
		return;
	}
	now = port_time_now();
	port_time_all.ns[port_time_depth ? port_time_stack[port_time_depth - 1] : PORT_TIME_GAME] += now - port_time_last;
	port_time_last = now;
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
	now = port_time_now();
	port_time_depth--;
	if (port_time_depth >= PORT_TIME_DEPTH)
		return;
	part = port_time_stack[port_time_depth];
	port_time_all.ns[part] += now - port_time_last;
	port_time_last = now;
	/* a wait for the host device, by the part that asked for it */
	if (part == PORT_TIME_WAIT)
	{
		asker = port_time_depth ? port_time_stack[port_time_depth - 1] : PORT_TIME_GAME;
		port_time_all.wait_ns[asker] += now - port_time_since[port_time_depth];
		port_time_all.waits[asker]++;
	}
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
	now = port_time_now();
	port_time_all.ns[port_time_depth ? port_time_stack[port_time_depth - 1] : PORT_TIME_GAME] += now - port_time_last;
	port_time_last = now;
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

void port_time_count(int what)
{
	if (what >= 0 && what < 4)
		port_time_all.counts[what]++;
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
