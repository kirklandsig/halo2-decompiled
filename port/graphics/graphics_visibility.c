/* port/graphics/graphics_visibility.c: the visibility tests: the pixel
   count the game's own push words clear and turn on, the draws' pixels
   added to it (the software path's here, the drawing backend's through
   its host occlusion queries), and the two calls that end a test and read
   its result.

   What the game does (render_filters_and_visibility.cpp, visibility_slots_draw, for
   lens_flares_test_visibility's lens flares and water_test_visibility's one test): for each
   slot it writes method 0x17c8 with two words, 1 and 1, into the push
   buffer itself (the first clears the count, the second, 0x17cc, turns
   counting on), calls the slot's draw (lens_flare_draw_test_quad: a screen square of
   the flare's size, depth on w, less or equal, no depth or colour write;
   water_draw_visibility_quad: a quad over the view with the stencil on), keeps what
   the draw returns (the pixels it covers: the square's area, or 0x4b000,
   640 x 480) and ends the test with D3DDevice_EndVisibilityTest(slot * 3
   + frame % 3). Before it tests the slot again with the same index it reads
   the last result; visibility_slots_read_results reads each slot's result two frames
   later and divides the pixels by what the draw covered: the flare's
   visible fraction (kept within 0 and 1, then times 256).

   Round 369 (lane 2's request of its round 254): with the software path
   alone, a test's draw stays in lane 2's queue like any other draw and
   its count comes when the draw is drawn; the test's result is whole by
   the time the game reads it (the read waits for the test's last draw if
   it must). Before, each such draw stopped the device's thread until
   every queued draw was drawn.

   Round 371 (lane 3's request of its round 405): a frame left out
   (HALO2_PORT_DRAW_FRAMES, graphics_frames.c) draws nothing for its
   tests, and the count such a test gives is the last one known for the
   same slot. While frames are left out, or with
   HALO2_PORT_VISIBILITY_WAIT=0, a read does not wait for the host's
   driver or for the queued draws either: a count not there yet is
   answered with the last one known, and goes to the slot when it comes.

   Round 379 (lane 5's finding of its round 354): the two tests' answers do
   not weigh the same. The flares' go to a brightness. water_test_visibility's, of
   the quad at the water's depth, says whether water_render draws the
   water at all: it leaves it out when the test of two frames before counted
   no pixel, and draws it when there was no such test. So a last known count
   of 0, from before the player turned to the sea, left the sea out of the
   next drawn frame. Where a count is not known, that test's answer is the
   last known one or, where that is 0, one pixel, which is enough for the
   water (visibility_slots_read_results makes no fraction of a count above 0 less than
   one step); the depth test then hides what is hidden. The test is told by
   its draw, water_draw_visibility_quad's: the only one that marks the stencil.

   With every frame drawn a read waits for its own test, and is not
   answered with the last known count: a slot freed and given to another
   flare would then show that one through a wall for some frames. Nor with
   "not there yet": the game renews a test just as its count comes, so with
   the host device a few frames behind a flare would keep its brightness for
   good. The wait costs little, as the game reads two frames after its test.

   With HALO2_PORT_VISIBILITY_LOG naming a file, each test ended and each
   result read is a line there, written at once (a run that stops at a
   fault keeps every line before it; the frame notes are written at most
   once a second).

   Each call says above it what its callers rely on. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* visibility_slots_draw's indices are slot * 3 + set, with 511 slots
   (visibility_slot.h's s_visibility_storage) and three sets: below 1533 */
#define PORT_VISIBILITY_TESTS 2048
/* the tests whose counts may still be out, by serial: the backend's
   queries, and since round 369 the software path's queued draws. A test's
   index is tested again three frames later and every slot is tested at
   most once a frame (visibility_slots_draw), so the serials of the tests that
   can still wait for a count lie within 3 * 512 of each other: 2048
   keeps them apart (64 before round 369, when only the backend's few
   queries were out) */
#define PORT_VISIBILITY_RING 2048

struct port_visibility_test
{
	unsigned long serial;     /* the count this result is (0: never ended) */
	unsigned long pixels;     /* the answer */
	unsigned long software;   /* the software path's own count (with the check, of every draw) */
	unsigned long pending;    /* counts still out: backend queries not read yet, queued software draws not taken */
	unsigned long frame;      /* frames presented when it ended */
	unsigned long seen, triangles, drawn;   /* its draws: given to the target layer, their triangles past the
	                                           cull, drawn by either path (for the log) */
	int decides;              /* round 379: its answer says whether the game draws something at all */
};
static struct port_visibility_test port_visibility_tests[PORT_VISIBILITY_TESTS];

/* the count the draws add to now */
static struct
{
	int counting;             /* 0x17cc's word */
	unsigned long serial;     /* one more at each clear */
	unsigned long pixels, software, pending;
	unsigned long seen, triangles, drawn;
	int decides;              /* round 379: the test's draw marked the stencil (port_visibility_drawing) */
	int ended;                /* a test took this count already */
} port_visibility_now;

/* serial -> the test that took it, while its queries may be out */
static struct
{
	unsigned long serial;
	DWORD index;
	/* round 371: a test whose index went to a later one while it still
	   waited for counts: the counts so far and those still out, so that
	   the slot's last known count follows a host's driver that is more
	   than three frames behind */
	unsigned long pixels, pending;
} port_visibility_ring[PORT_VISIBILITY_RING];

/* round 371: the last whole count of each slot (visibility_slots_draw's index is
   slot * 3 + set), and the tests ended in a frame left out, by index */
static unsigned long port_visibility_known[PORT_VISIBILITY_TESTS / 3 + 1];
static unsigned char port_visibility_passed[PORT_VISIBILITY_TESTS];   /* round 379: 2 when its answer decides */

/* round 379: what a read answers where the test's own count is not known */
static unsigned long port_visibility_guess(DWORD index, int decides)
{
	unsigned long const known = port_visibility_known[index / 3];
	return known || !decides ? known : 1;
}

static unsigned long port_visibility_count[PORT_VISIBILITY_COUNTS];
enum
{
	PORT_VIS_ENDED, PORT_VIS_READ, PORT_VIS_DIFFERENT, PORT_VIS_FARTHEST, PORT_VIS_QUERIES, PORT_VIS_QUERIES_READ,
	PORT_VIS_LOST, PORT_VIS_UNCLEARED, PORT_VIS_PASSED, PORT_VIS_KNOWN
};

/* a count that comes after its draw (a backend query's result, or since
   round 369 the count of a draw the software path kept in its queue): to
   the count still running when it is that one's, else to the test that
   took that count, found through the ring. SOFTWARE is what goes to the
   software path's own count beside the answer (the pixels again for a
   queued draw, 0 for a query). A count whose test is gone (its index
   went to a later test, or the count was cleared with no test ended) is
   counted lost. */
static void port_visibility_late(unsigned long serial, unsigned long pixels, unsigned long software)
{
	struct port_visibility_test *test;
	unsigned slot = (unsigned)(serial % PORT_VISIBILITY_RING);
	if (serial == port_visibility_now.serial && !port_visibility_now.ended)
	{
		port_visibility_now.pixels += pixels;
		port_visibility_now.software += software;
		if (port_visibility_now.pending)
			port_visibility_now.pending--;
		return;
	}
	if (port_visibility_ring[slot].serial == serial)
	{
		test = &port_visibility_tests[port_visibility_ring[slot].index];
		if (test->serial == serial)
		{
			test->pixels += pixels;
			test->software += software;
			if (test->pending && !--test->pending)
				port_visibility_known[port_visibility_ring[slot].index / 3] = test->pixels;
			return;
		}
		/* round 371: its index went to a later test: the slot's last
		   known count alone */
		if (port_visibility_ring[slot].pending)
		{
			port_visibility_ring[slot].pixels += pixels;
			if (!--port_visibility_ring[slot].pending)
				port_visibility_known[port_visibility_ring[slot].index / 3] = port_visibility_ring[slot].pixels;
			return;
		}
	}
	port_visibility_count[PORT_VIS_LOST]++;
}

/* round 369: the counts of the queued draws that are drawn by now, each
   to its test (lane 2's queue gives them in the draws' order and stops at
   the first not drawn yet). With the software path alone a queued draw's
   count is the test's answer and the software path's count both, as the
   same draw's was when it was drawn at once. */
static void port_visibility_collect(void)
{
	unsigned long serial, pixels;
	while (port_raster_visibility_read(&serial, &pixels))
		port_visibility_late(serial, pixels, pixels);
}

/* everything a test still waits for brought in: the backend's queries for
   it read (round 372: what is finished first, then a wait for the test's
   own commands alone), and (round 369) the test's last queued draw drawn,
   which leaves every count queued before it finished too */
static void port_visibility_settle(struct port_visibility_test const *test)
{
	port_vulkan_queries_settle(test->serial);
	port_raster_visibility_wait(test->serial);
	port_visibility_collect();
}

/* round 371: what has come in by now, with no wait: the queries of the
   commands the host device has finished, the queued draws that are drawn */
static void port_visibility_look(void)
{
	port_vulkan_queries_look();
	port_visibility_collect();
}

/* ---- the push words (graphics_draw.c's reader) ---- */

/* method 0x17c8: the game writes 1 (visibility_slots_draw), which clears the
   pixel count; other values (no writer in the game) are another report's
   and leave it */
void port_visibility_clear(DWORD value)
{
	if (value != 1)
	{
		port_graphics_note("graphics: a report clear other than the pixel count's (method 0x17c8): passed over");
		return;
	}
	/* round 369: the counts finished since the last clear go to their
	   tests before the serial moves on; and lane 2's queue is told, for
	   this test, whether its draws' counts may come later: only while the
	   software path alone draws (with the backend on, or its check, a
	   test's draw is drawn at once and counted here, as before) */
	port_visibility_collect();
	port_raster_visibility_later(!port_vulkan_on());
	/* (0 is no test: a count that comes round, after some 276 days, passes it by) */
	if (!++port_visibility_now.serial)
		port_visibility_now.serial = 1;
	port_visibility_now.pixels = port_visibility_now.software = port_visibility_now.pending = 0;
	port_visibility_now.seen = port_visibility_now.triangles = port_visibility_now.drawn = 0;
	port_visibility_now.decides = 0;
	port_visibility_now.ended = 0;
}

/* method 0x17cc: 1 from visibility_slots_draw turns counting on; 0 off */
void port_visibility_enable(DWORD value)
{
	port_visibility_now.counting = value != 0;
}

unsigned long port_visibility_serial(void)
{
	return port_visibility_now.counting && port_visibility_now.serial ? port_visibility_now.serial : 0;
}

/* ---- the draws' pixels ---- */

/* round 379: a draw begins, in a drawn frame or one left out. Of the two
   draws the game tests with, water_draw_visibility_quad's alone has the stencil on,
   always passed and replaced; the flares' (lens_flares_test_visibility, lens_flare_draw_test_quad)
   have it off (shader_state_reset) */
void port_visibility_drawing(void)
{
	if (port_visibility_serial() && D3D__RenderState[D3DRS_STENCILENABLE] &&
		D3D__RenderState[D3DRS_STENCILFUNC] == D3DCMP_ALWAYS &&
		D3D__RenderState[D3DRS_STENCILPASS] == D3DSTENCILOP_REPLACE)
		port_visibility_now.decides = 1;
}

void port_visibility_draw(int what, unsigned long triangles)
{
	if (!port_visibility_serial())
		return;
	if (what == 0)
		port_visibility_now.seen++;
	else if (what == 1)
		port_visibility_now.triangles += triangles;
	else
		port_visibility_now.drawn++;
}

void port_visibility_software(unsigned long pixels, int answer)
{
	if (!port_visibility_serial())
		return;
	/* round 369: the draw stayed in lane 2's queue and its count comes
	   later (port_visibility_collect): one more count out for this test,
	   nothing to add yet and nothing to wait for. The answer PIXELS is 0
	   then, and ANSWER is 1: only the software path alone queues so. */
	if (port_raster_visibility_queued())
	{
		port_visibility_now.pending++;
		return;
	}
	/* round 354: while a test counts, a draw's count is its whole count
	   (lane 2's queue hands it over at its finish: graphics_target.c's
	   port_target_drawn) */
	port_raster_wait(PORT_STEP_VISIBILITY);
	if (answer)
		port_visibility_now.pixels += pixels;
	port_visibility_now.software += pixels;
}

void port_visibility_query_made(unsigned long serial)
{
	port_visibility_count[PORT_VIS_QUERIES]++;
	if (serial == port_visibility_now.serial && !port_visibility_now.ended)
		port_visibility_now.pending++;
}

/* a query's result: to the count still running, or to the test that took
   that count (port_visibility_late); a test whose index went to a later
   test before the query was read loses it (counted) */
void port_visibility_query_read(unsigned long serial, unsigned long pixels)
{
	port_visibility_count[PORT_VIS_QUERIES_READ]++;
	port_visibility_late(serial, pixels, 0);
}

void port_visibility_counts(unsigned long counts[PORT_VISIBILITY_COUNTS])
{
	memcpy(counts, port_visibility_count, sizeof(port_visibility_count));
}

/* the log: a line, tab-separated, of what happened ("end" or "read"), the
   frames presented, the index, the count's serial, the pixels so far (the
   answer), the software path's count, the backend's queries still out,
   and the test's draws: given to the target layer, their triangles past
   the cull, drawn by either path */
static void port_visibility_log(char const *what, DWORD index, struct port_visibility_test const *test)
{
	static int asked;
	static FILE *file;
	if (!asked)
	{
		char const *path = getenv("HALO2_PORT_VISIBILITY_LOG");
		asked = 1;
		if (path && *path)
		{
			file = fopen(path, "w");
			if (!file)
				port_graphics_note("graphics: the visibility tests' log could not be written");
			else
				fprintf(file, "what\tframe\tindex\tserial\tpixels\tsoftware\tqueries out\tdraws\ttriangles\tdrawn\n");
		}
	}
	if (!file)
		return;
	fprintf(file, "%s\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\n", what, port_graphics.swaps, (unsigned long)index,
		test->serial, test->pixels, test->software, test->pending, test->seen, test->triangles, test->drawn);
	fflush(file);
}

/* ---- the calls ---- */

/* D3DDevice_EndVisibilityTest(index): visibility_slots_draw ends the test it
   began with its own push words, after the slot's draw, with index slot *
   3 + set (below 1533), and keeps the test's bit only when the result is
   S_OK; it reads the result before it begins a test with the same index
   again. The count so far is the test's result (the draws' own pixels; the
   backend's arrive when its queries are read), and counting stops: no
   caller draws for a test after its end, and the next test clears the
   count first. An index past the table (no caller passes one) gets E_FAIL,
   so the game keeps no bit for it. */
PORT_GFX_EXPORT(D3DDevice_EndVisibilityTest, "_D3DDevice_EndVisibilityTest@4");
HRESULT WINAPI port_D3DDevice_EndVisibilityTest(DWORD index)
{
	struct port_visibility_test *test;
	/* the test's own draw may still be in words the device has not run */
	port_push_run();
	if (index >= PORT_VISIBILITY_TESTS)
	{
		port_graphics_note("graphics: a visibility test index past the device's table: E_FAIL");
		return E_FAIL;
	}
	if (!port_visibility_now.serial || port_visibility_now.ended)
		port_visibility_count[PORT_VIS_UNCLEARED]++;
	test = &port_visibility_tests[index];
	/* round 371: in a frame left out nothing was drawn for the test: its
	   read gives the slot's last known count, and the index keeps its
	   earlier test, which may still wait for counts */
	port_visibility_passed[index] = port_frame_left_out ? 1 + port_visibility_now.decides : 0;
	if (port_frame_left_out)
	{
		port_visibility_now.ended = 1;
		port_visibility_now.counting = 0;
		port_visibility_count[PORT_VIS_PASSED]++;
		return S_OK;
	}
	/* this index's earlier test: its counts still out are brought in
	   first, so none of them is added to the test that takes its place */
	if (test->pending)
	{
		if (port_frames_visibility_waits())
			port_visibility_settle(test);
		else
			port_visibility_look();
		/* round 371: not all there without a wait: the rest goes to the
		   slot's last known count alone (port_visibility_late) */
		if (test->pending && port_visibility_ring[test->serial % PORT_VISIBILITY_RING].serial == test->serial)
		{
			port_visibility_ring[test->serial % PORT_VISIBILITY_RING].pixels = test->pixels;
			port_visibility_ring[test->serial % PORT_VISIBILITY_RING].pending = test->pending;
		}
	}
	test->serial = port_visibility_now.serial;
	test->pixels = port_visibility_now.pixels;
	test->software = port_visibility_now.software;
	test->pending = port_visibility_now.pending;
	test->frame = port_graphics.swaps;
	test->seen = port_visibility_now.seen;
	test->triangles = port_visibility_now.triangles;
	test->drawn = port_visibility_now.drawn;
	test->decides = port_visibility_now.decides;
	port_visibility_ring[test->serial % PORT_VISIBILITY_RING].serial = test->serial;
	port_visibility_ring[test->serial % PORT_VISIBILITY_RING].index = index;
	port_visibility_ring[test->serial % PORT_VISIBILITY_RING].pending = 0;
	if (!test->pending)
		port_visibility_known[index / 3] = test->pixels;
	port_visibility_now.ended = 1;
	port_visibility_now.counting = 0;
	port_visibility_count[PORT_VIS_ENDED]++;
	port_visibility_log("end", index, test);
	return S_OK;
}

/* D3DDevice_GetVisibilityTestResult(index, pixels, timestamp):
   visibility_slots_draw reads it for a test whose bit it set and goes on to test
   the slot again only on S_OK; visibility_slots_read_results reads it two frames after
   the test, on S_OK divides the pixels by the count the test's draw
   covered (the slot's k, at most 65535) and keeps the fraction. Both read
   the timestamp into a local and use it no further: it is the frames
   presented when the test ended. The device finishes the backend's
   queries first when the test still waits for one, so every result is
   ready: S_OK with the pixels that passed (0 for an index never ended). */
PORT_GFX_EXPORT(D3DDevice_GetVisibilityTestResult, "_D3DDevice_GetVisibilityTestResult@12");
HRESULT WINAPI port_D3DDevice_GetVisibilityTestResult(DWORD index, UINT *pixels, ULONGLONG *timestamp)
{
	struct port_visibility_test *test;
	if (index >= PORT_VISIBILITY_TESTS)
	{
		port_graphics_note("graphics: a visibility test index past the device's table: E_FAIL");
		return E_FAIL;
	}
	test = &port_visibility_tests[index];
	/* round 371: a test of a frame left out, or one whose count is not
	   there yet where the read does not wait: the slot's last known count
	   (0 before the slot's first; round 379: never 0 for the test that says
	   whether the water is drawn) */
	if (port_visibility_passed[index] || (test->pending && !port_frames_visibility_waits()))
	{
		port_visibility_look();
		if (port_visibility_passed[index] || test->pending)
		{
			port_visibility_count[PORT_VIS_KNOWN]++;
			if (pixels)
				*pixels = (UINT)port_visibility_guess(index, port_visibility_passed[index] ?
					port_visibility_passed[index] == 2 : test->decides);
			if (timestamp)
				*timestamp = port_graphics.swaps;
			return S_OK;
		}
	}
	/* round 369: and the test's queued draws drawn and counted (the game
	   reads a result two frames after the test, when they are long drawn:
	   the wait is for the test's own last draw alone) */
	if (test->pending)
		port_visibility_settle(test);
	if (test->pending)
	{
		/* the backend went off with queries out: the software path's count
		   is all there is; round 376: without one (the test's draw was the
		   backend's alone) the slot's last known count, as for a frame left
		   out, and not 0, which would put a light out for a moment */
		test->pixels = test->software ? test->software : port_visibility_guess(index, test->decides);
		test->pending = 0;
	}
	if (test->serial)
	{
		port_visibility_count[PORT_VIS_READ]++;
		/* with the check every draw was the software path's too */
		if (port_vulkan_checking() && test->pixels != test->software)
		{
			unsigned long apart = test->pixels > test->software ? test->pixels - test->software :
				test->software - test->pixels;
			port_visibility_count[PORT_VIS_DIFFERENT]++;
			if (apart > port_visibility_count[PORT_VIS_FARTHEST])
				port_visibility_count[PORT_VIS_FARTHEST] = apart;
		}
		port_visibility_log("read", index, test);
	}
	if (pixels)
		*pixels = (UINT)test->pixels;
	if (timestamp)
		*timestamp = test->frame;
	return S_OK;
}
