/* port/graphics/graphics_frames.c: which presented frames are drawn. Every frame is, unless
   HALO2_PORT_DRAW_FRAMES asks for fewer, for a long run that nobody looks at: most of its time would go to the
   host's driver, for pictures that are thrown away.

   HALO2_PORT_DRAW_FRAMES: unset or 1, every frame; a whole number N, one frame in N; a number with an s after
   it (10s, 0.5s), one frame every so many seconds. In a frame left out the game runs as it always does (its
   code, its vertex data, its push words, the states it sets, the pace of its presents), and the device passes
   over the draws and the clears (graphics_draw.c, graphics_target.c): no vertex goes through its program and
   nothing goes to the host's driver. The frames that are drawn are drawn whole, and the frame file and the
   window get those alone. The first frame is drawn, and the one HALO2_PORT_FRAME_NUMBER names.

   Two frames that are drawn lie an odd number of presents apart: an even N is taken as N + 1, and the frame
   before the numbered one is drawn too where the count asks for it. The back and front buffers' memory change
   places at every present (graphics_device.c's port_flip), and the game knows which is which by the parity of
   its own frame count (texture_stage_bind_render_target), from which it also reads "the last frame" as a
   texture. An odd number apart, that memory holds the last frame that was drawn; an even number apart it would
   hold an older one, or a buffer nothing was ever drawn into.

   A picture the game makes in one frame and reads in a later one is made in a frame left out too
   (graphics_target.c's port_target_passed: the swizzled targets, and any other but the frame's own that the
   last two drawn frames did not draw into; neither in frame after frame, as what the game asks for in every
   frame it draws anew before it reads it). What such frames draw goes to the host device at their own
   presents.

   The game's rules never see any of this. The one answer the game takes back from its drawing is a visibility
   test's pixel count, and it has two uses, both of them pictures: the brightness of a lens flare
   (visibility_slots_read_results), and whether the water is drawn at all (water_test_visibility, called by
   water_render). graphics_visibility.c answers a test of a frame left out with the last count known for the
   same slot, the water's never with 0, and does not wait for the host's driver while frames are left out. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_frames.h"

int port_frame_left_out;
int port_frames_fewer;

static int port_frames_mode = -1;                 /* -1 not read yet, 0 every frame, 1 one in N, 2 by the clock */
static unsigned long port_frames_every;           /* mode 1: N, odd */
static long long port_frames_interval;            /* mode 2: nanoseconds */
static unsigned long port_frames_wanted;          /* HALO2_PORT_FRAME_NUMBER, drawn in any case (0: none) */
static unsigned long port_frames_last = 1;        /* the last frame drawn (the first one always is), by its present */
static struct timespec port_frames_last_time;     /* and when it began */
static int port_frames_visibility_wait = -1;      /* HALO2_PORT_VISIBILITY_WAIT: -1 not set, 0, 1 */
static struct port_frames_counts port_frames_count = {1, 0, 0, 0, 0};

/* the setting's words; anything else is every frame, said once */
static void port_frames_read(char const *value)
{
	char *end;
	double number;
	port_frames_mode = 0;
	port_frames_fewer = 0;
	if (!value || !*value)
		return;
	number = strtod(value, &end);
	if (end != value && !strcmp(end, "s") && number > 0.0 && number <= 86400.0)
	{
		port_frames_mode = 2;
		port_frames_interval = (long long)(number * 1e9);
	}
	else if (end != value && !*end && number >= 1.0 && number <= 1000000.0 && number == (double)(unsigned long)number)
	{
		port_frames_every = (unsigned long)number;
		if (port_frames_every > 1)
		{
			port_frames_mode = 1;
			port_frames_every |= 1;
		}
	}
	else
		port_graphics_note("graphics: HALO2_PORT_DRAW_FRAMES is neither a whole number of frames nor a number of seconds "
			"with an s after it: every frame is drawn");
	port_frames_fewer = port_frames_mode != 0;
}

static void port_frames_ask(void)
{
	char const *number = getenv("HALO2_PORT_FRAME_NUMBER"), *wait = getenv("HALO2_PORT_VISIBILITY_WAIT");
	port_frames_wanted = number ? strtoul(number, NULL, 10) : 0;
	if (wait && (!strcmp(wait, "0") || !strcmp(wait, "1")))
		port_frames_visibility_wait = wait[0] == '1';
	port_frames_read(getenv("HALO2_PORT_DRAW_FRAMES"));
	clock_gettime(CLOCK_MONOTONIC, &port_frames_last_time);
}

/* D3DDevice_Swap, once the frame is presented and counted: whether the
   next one is drawn */
void port_frames_next(void)
{
	unsigned long const next = port_graphics.swaps + 1;
	unsigned long const apart = next - port_frames_last;
	int drawn = 1;
	if (port_frames_mode < 0)
		port_frames_ask();
	if (!port_frames_mode)
	{
		port_frames_last = next;
		port_frame_left_out = 0;
		port_frames_count.drawn++;
		return;
	}
	if (port_frames_mode == 1)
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
	/* the numbered frame, and the one before it where only that keeps the
	   drawn frames an odd number of presents apart */
	if (next == port_frames_wanted || (next + 1 == port_frames_wanted && (apart & 1)))
		drawn = 1;
	if (drawn)
	{
		port_frames_last = next;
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
	return port_frames_visibility_wait >= 0 ? port_frames_visibility_wait : !port_frames_mode;
}

void port_frames_passed(int what)
{
	if (what == 0)
		port_frames_count.draws++;
	else if (what == 1)
		port_frames_count.clears++;
	else
		port_frames_count.kept++;
}

void port_frames_counts_of(struct port_frames_counts *out)
{
	*out = port_frames_count;
}

/* for the test (frames_test.cpp): the setting as if VALUE had been in the
   environment, and the visibility tests' (-1 not set), from the next
   frame on; the frame being drawn counts as the last one drawn */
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
