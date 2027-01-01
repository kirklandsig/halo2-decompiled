/* port/graphics/graphics_frames.c: selects which frames the device draws
   during long unattended runs. The game still runs and presents at its usual pace.

   HALO2_PORT_DRAW_FRAMES defaults to 1, every frame. A whole number N
   requests one frame in N. A value such as 10s or 0.5s sets an interval
   in seconds. Always draw the first frame and the frame selected by
   HALO2_PORT_FRAME_NUMBER. Only drawn frames go to the window and frame file.

   Drawn frames must be an odd number of presents apart. Each present swaps
   the front and back buffers' memory (port_flip), and the game's
   texture_stage_bind_render_target tells the two apart by the frame count.
   Its front buffer (_render_target_front_buffer) stands for the previous
   picture. After an odd gap it holds the last drawn one. Round an even N up
   and apply the same rule to timed and numbered frames.

   A skipped frame still runs vertex programs that write constants for
   later draws (graphics_draw.c, graphics_streams.c). It also draws and
   clears selected targets that later frames may read. port_target_passed
   in graphics_target.c decides which to keep from the target's layout
   and recent use. Vulkan submits that work at the skipped frame's present.

   For a skipped visibility test, graphics_visibility.c returns the last
   count for that slot. The count affects only rendering.
   visibility_slots_read_results uses it for lens flare brightness.
   water_render calls water_test_visibility to decide whether to draw
   water at all, so its substitute count is at least 1. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_frames.h"

int port_frame_left_out;
int port_frames_fewer;

enum { PORT_FRAMES_ALL, PORT_FRAMES_EVERY_N, PORT_FRAMES_TIMED };
static int port_frames_mode = -1;                 /* -1 until the first settings read */
static unsigned long port_frames_every;           /* odd interval in presents for every-N mode */
static long long port_frames_interval;            /* nanoseconds between timed draws */
static unsigned long port_frames_wanted;          /* HALO2_PORT_FRAME_NUMBER, drawn in any case (0: none) */
static unsigned long port_frames_last = 1;        /* the last frame drawn (the first one always is), by its present */
static struct timespec port_frames_last_time;     /* start of the interval for timed draws */
static int port_frames_visibility_wait = -1;      /* HALO2_PORT_VISIBILITY_WAIT: -1 not set, 0, 1 */
static struct port_frames_counts port_frames_count = {1, 0, 0, 0, 0};

/* Sets the drawing interval from HALO2_PORT_DRAW_FRAMES. An absent
   or empty setting draws every frame. An invalid setting also draws
   every frame and produces a warning when the setting is read. */
static void port_frames_read(char const *value)
{
	char *end;
	double number;
	port_frames_mode = PORT_FRAMES_ALL;
	port_frames_fewer = 0;
	if (!value || !*value)
		return;
	number = strtod(value, &end);
	if (end != value && !strcmp(end, "s") && number > 0.0 && number <= 86400.0)
	{
		port_frames_mode = PORT_FRAMES_TIMED;
		port_frames_interval = (long long)(number * 1e9);
	}
	else if (end != value && !*end && number >= 1.0 && number <= 1000000.0 && number == (double)(unsigned long)number)
	{
		port_frames_every = (unsigned long)number;
		if (port_frames_every > 1)
		{
			port_frames_mode = PORT_FRAMES_EVERY_N;
			port_frames_every |= 1;
		}
	}
	else
		port_graphics_note("graphics: HALO2_PORT_DRAW_FRAMES is neither a whole number of frames nor a number of seconds "
			"with an s after it: every frame is drawn");
	port_frames_fewer = port_frames_mode != PORT_FRAMES_ALL;
}

/* Read the present number requested for capture, or zero for no specific frame. */
unsigned long port_frame_requested_number(void)
{
	char const *number = getenv("HALO2_PORT_FRAME_NUMBER");
	return number ? strtoul(number, NULL, 10) : 0;
}

static void port_frames_ask(void)
{
	char const *wait;
	port_frames_wanted = port_frame_requested_number();
	wait = getenv("HALO2_PORT_VISIBILITY_WAIT");
	if (wait && (!strcmp(wait, "0") || !strcmp(wait, "1")))
		port_frames_visibility_wait = wait[0] == '1';
	port_frames_read(getenv("HALO2_PORT_DRAW_FRAMES"));
	clock_gettime(CLOCK_MONOTONIC, &port_frames_last_time);
}

/* Decides whether to draw the next frame, updates the counts and sets
   port_frame_left_out. port_swap_finish calls this after the current
   frame has been presented and counted. */
void port_frames_next(void)
{
	unsigned long const next = port_graphics.swaps + 1;
	unsigned long const apart = next - port_frames_last;
	int drawn = 1;
	if (port_frames_mode < 0)
		port_frames_ask();
	if (port_frames_mode != PORT_FRAMES_ALL)
	{
		if (port_frames_mode == PORT_FRAMES_EVERY_N)
			drawn = apart >= port_frames_every;
		else if (!(apart & 1))
			drawn = 0;
		else
		{
			struct timespec now;
			clock_gettime(CLOCK_MONOTONIC, &now);
			drawn = (now.tv_sec - port_frames_last_time.tv_sec) * 1000000000LL +
				(now.tv_nsec - port_frames_last_time.tv_nsec) >= port_frames_interval;
		}
		/* If the numbered frame would be an even distance from the last
		   drawn frame, draw its predecessor too. Both gaps are then odd. */
		if (next == port_frames_wanted || (next + 1 == port_frames_wanted && (apart & 1)))
			drawn = 1;
	}
	if (drawn)
	{
		port_frames_last = next;
		if (port_frames_mode != PORT_FRAMES_ALL)
			clock_gettime(CLOCK_MONOTONIC, &port_frames_last_time);
		port_frames_count.drawn++;
	}
	else
		port_frames_count.left_out++;
	port_frame_left_out = !drawn;
}

/* whether a visibility test's read waits for its count (graphics_frames.h) */
int port_frames_visibility_waits(void)
{
	if (port_frames_mode < 0)
		port_frames_ask();
	return port_frames_visibility_wait >= 0 ? port_frames_visibility_wait : port_frames_mode == PORT_FRAMES_ALL;
}

void port_frames_count_operation(enum port_frame_operation operation)
{
	if (operation == PORT_FRAME_SKIPPED_DRAW)
		port_frames_count.draws++;
	else if (operation == PORT_FRAME_SKIPPED_CLEAR)
		port_frames_count.clears++;
	else
		port_frames_count.kept++;
}

void port_frames_counts_of(struct port_frames_counts *out)
{
	*out = port_frames_count;
}

/* Sets the frame interval and visibility wait for frames_test.cpp as if
   supplied through HALO2_PORT_DRAW_FRAMES and HALO2_PORT_VISIBILITY_WAIT
   (-1 for unset). Marks the current frame for drawing and starts the interval here. */
void port_frames_choose(char const *value, int visibility_wait)
{
	if (port_frames_mode < 0)
		port_frames_ask();
	port_frames_read(value);
	port_frames_visibility_wait = visibility_wait;
	port_frames_last = port_graphics.swaps + 1;
	port_frame_left_out = 0;
	clock_gettime(CLOCK_MONOTONIC, &port_frames_last_time);
}
