/* port/graphics/graphics_visibility.c: the visibility tests: the pixel
   count the game's own push words clear and turn on, the draws' pixels
   added to it (the software path's here, the drawing backend's through
   its host occlusion queries), and the two calls that end a test and read
   its result.

   What the game does (unknown_020560.cpp, function_20bb0, for
   function_2dd30's lens flares and function_3c270's one test): for each
   slot it writes method 0x17c8 with two words, 1 and 1, into the push
   buffer itself (the first clears the count, the second, 0x17cc, turns
   counting on), calls the slot's draw (function_2e540: a screen square of
   the flare's size, depth on w, less or equal, no depth or colour write;
   function_3bf20: a quad over the view with the stencil on), keeps what
   the draw returns (the pixels it covers: the square's area, or 0x4b000,
   640 x 480) and ends the test with D3DDevice_EndVisibilityTest(slot * 3
   + frame % 3). Before it tests the slot again with the same index it reads
   the last result; function_020770 reads each slot's result two frames
   later and divides the pixels by what the draw covered: the flare's
   visible fraction (kept within 0 and 1, then times 256).

   With HALO2_PORT_VISIBILITY_LOG naming a file, each test ended and each
   result read is a line there, written at once (a run that stops at a
   fault keeps every line before it; the frame notes are written at most
   once a second).

   Each call says above it what its callers rely on. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* function_20bb0's indices are slot * 3 + set, with 511 slots
   (visibility_slot.h's s_visibility_storage) and three sets: below 1533 */
#define PORT_VISIBILITY_TESTS 2048
/* the tests whose backend queries may still be out, by serial */
#define PORT_VISIBILITY_RING 64

struct port_visibility_test
{
	unsigned long serial;     /* the count this result is (0: never ended) */
	unsigned long pixels;     /* the answer */
	unsigned long software;   /* the software path's own count (with the check, of every draw) */
	unsigned long pending;    /* backend queries not read yet */
	unsigned long frame;      /* frames presented when it ended */
	unsigned long seen, triangles, drawn;   /* its draws: given to the target layer, their triangles past the
	                                           cull, drawn by either path (for the log) */
};
static struct port_visibility_test port_visibility_tests[PORT_VISIBILITY_TESTS];

/* the count the draws add to now */
static struct
{
	int counting;             /* 0x17cc's word */
	unsigned long serial;     /* one more at each clear */
	unsigned long pixels, software, pending;
	unsigned long seen, triangles, drawn;
	int ended;                /* a test took this count already */
} port_visibility_now;

/* serial -> the test that took it, while its queries may be out */
static struct
{
	unsigned long serial;
	DWORD index;
} port_visibility_ring[PORT_VISIBILITY_RING];

static unsigned long port_visibility_count[PORT_VISIBILITY_COUNTS];
enum
{
	PORT_VIS_ENDED, PORT_VIS_READ, PORT_VIS_DIFFERENT, PORT_VIS_FARTHEST, PORT_VIS_QUERIES, PORT_VIS_QUERIES_READ,
	PORT_VIS_LOST, PORT_VIS_UNCLEARED
};

/* ---- the push words (graphics_draw.c's reader) ---- */

/* method 0x17c8: the game writes 1 (function_20bb0), which clears the
   pixel count; other values (no writer in the game) are another report's
   and leave it */
void port_visibility_clear(DWORD value)
{
	if (value != 1)
	{
		port_graphics_note("graphics: a report clear other than the pixel count's (method 0x17c8): passed over");
		return;
	}
	port_visibility_now.serial++;
	port_visibility_now.pixels = port_visibility_now.software = port_visibility_now.pending = 0;
	port_visibility_now.seen = port_visibility_now.triangles = port_visibility_now.drawn = 0;
	port_visibility_now.ended = 0;
}

/* method 0x17cc: 1 from function_20bb0 turns counting on; 0 off */
void port_visibility_enable(DWORD value)
{
	port_visibility_now.counting = value != 0;
}

unsigned long port_visibility_serial(void)
{
	return port_visibility_now.counting && port_visibility_now.serial ? port_visibility_now.serial : 0;
}

/* ---- the draws' pixels ---- */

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
	/* round 354: while a test counts, a draw's count is its whole count
	   (lane 2's queue hands it over at its finish: graphics_target.c's
	   port_target_drawn) */
	port_raster_wait();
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
   that count (found through the ring); a test whose index went to a later
   test before the query was read loses it (counted) */
void port_visibility_query_read(unsigned long serial, unsigned long pixels)
{
	struct port_visibility_test *test;
	port_visibility_count[PORT_VIS_QUERIES_READ]++;
	if (serial == port_visibility_now.serial && !port_visibility_now.ended)
	{
		port_visibility_now.pixels += pixels;
		if (port_visibility_now.pending)
			port_visibility_now.pending--;
		return;
	}
	if (port_visibility_ring[serial % PORT_VISIBILITY_RING].serial == serial)
	{
		test = &port_visibility_tests[port_visibility_ring[serial % PORT_VISIBILITY_RING].index];
		if (test->serial == serial)
		{
			test->pixels += pixels;
			if (test->pending)
				test->pending--;
			return;
		}
	}
	port_visibility_count[PORT_VIS_LOST]++;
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

/* D3DDevice_EndVisibilityTest(index): function_20bb0 ends the test it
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
	/* this index's earlier test: its queries still out go to no test now */
	if (test->pending)
		port_vulkan_queries_settle();
	test->serial = port_visibility_now.serial;
	test->pixels = port_visibility_now.pixels;
	test->software = port_visibility_now.software;
	test->pending = port_visibility_now.pending;
	test->frame = port_graphics.swaps;
	test->seen = port_visibility_now.seen;
	test->triangles = port_visibility_now.triangles;
	test->drawn = port_visibility_now.drawn;
	port_visibility_ring[test->serial % PORT_VISIBILITY_RING].serial = test->serial;
	port_visibility_ring[test->serial % PORT_VISIBILITY_RING].index = index;
	port_visibility_now.ended = 1;
	port_visibility_now.counting = 0;
	port_visibility_count[PORT_VIS_ENDED]++;
	port_visibility_log("end", index, test);
	return S_OK;
}

/* D3DDevice_GetVisibilityTestResult(index, pixels, timestamp):
   function_20bb0 reads it for a test whose bit it set and goes on to test
   the slot again only on S_OK; function_020770 reads it two frames after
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
	if (test->pending)
		port_vulkan_queries_settle();
	if (test->pending)
	{
		/* the backend went off with queries out: the software path's count
		   is all there is */
		test->pixels = test->software;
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
