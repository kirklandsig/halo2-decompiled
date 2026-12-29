/* port/graphics/graphics_visibility.c: the visibility tests. The game asks how many
   pixels of a small draw pass its tests, for the brightness of its lens flares and for
   whether its water is drawn at all, and reads the answer two frames later. Here are the
   pixel count that the game's own push words clear and turn on, the pixels both paths
   add to it, and the two calls that end a test and read its result.

   Start at port_visibility_clear and port_visibility_enable.
   Follow the count through port_D3DDevice_EndVisibilityTest to
   port_D3DDevice_GetVisibilityTestResult. For counts that arrive
   after the draw, see port_visibility_late.

   For each view the game requests one or two *slots* per flare and one for the water.
   Each slot has three tests that take turns by frame. In visibility_slots_draw the test index is slot * 3
   + frame % 3. If the test bit is set, the game reads the last result and skips the test
   if the read fails. To run a test it writes the two push words, draws and ends the test.
   It keeps what the draw could cover, up to
   65535 pixels: the area of a flare's rectangle (lens_flare_draw_test_quad), or the full
   screen pixel count for water (water_draw_visibility_quad). visibility_slots_read_results
   divides the pixels by the newest stored area, which can come from a later draw.

   When a count comes. With the software path alone a test's draw stays in the queue like
   any other and its count comes once it is drawn; the backend's comes with the result of
   a query round the draw. By default a read waits for its own test's count,
   which costs little two frames later. An older count can give the wrong answer:
   a slot given to another flare would show that one through a wall for some frames, and
   with "not there yet" a flare would keep its brightness for good where the card is a few
   frames behind, as the game tests a slot again just as its count comes.

   A skipped frame (HALO2_PORT_DRAW_FRAMES, graphics_frames.c) draws nothing
   for its tests. A read uses the slot's last known count, with the water
   exception below.

   For a drawn test whose count is still pending, reads normally wait
   unless the device is set to skip frames. HALO2_PORT_VISIBILITY_WAIT=1
   makes reads wait even in that mode. HALO2_PORT_VISIBILITY_WAIT=0
   turns waiting off. If a read does not wait and the count is still
   missing, it uses the same rule as a skipped test. The count goes to
   the slot when it arrives.

   The water's answer weighs more than a flare's. With the test bit set, a stored visible
   fraction of 0 hides the water (water_test_visibility). A last known count of 0, from before the player turned to
   the sea, would leave the sea out of the next drawn frame. So where the water's count is
   not known and the last one was 0, the answer is one pixel. That is enough for the water
   to be drawn, and the depth test hides what is hidden. The water's test is told by its
   draw, the only one that marks the stencil (port_visibility_mark_water).

   HALO2_PORT_VISIBILITY_LOG names a file with a line for each test ended in a drawn frame
   and each result read from the test itself, written at once, so that a run which stops
   at a fault keeps them all. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_vulkan.h"
#include "graphics_frames.h"
#include "graphics_visibility.h"

/* the tests whose counts may still be out, found by their serials. An index may be tested again three frames later,
   while its earlier count is still out. A serial keeps its place until another takes it */
#define PORT_VISIBILITY_RING 2048

struct port_visibility_test
{
	unsigned long serial;     /* the clear that began the count (0 for an unused entry) */
	unsigned long pixels;     /* the answer */
	unsigned long software;   /* the software path's own count (with the check, of every draw) */
	unsigned long pending;    /* draws whose counts are still out: the backend's queries, the software path's queue */
	unsigned long frame;      /* frames presented when it ended, 0 while counting */
	unsigned long draws, triangles, drawn;   /* for the log: port_visibility_log_draw's three sums */
	int is_water;             /* it is the water's: its answer says whether the water is drawn at all */
};
static struct port_visibility_test port_visibility_tests[PORT_VISIBILITY_TESTS];

/* Draws add to the current test. Ending it saves a copy at the game's index.
   A clear starts a fresh test without changing the push buffer's counting switch. */
static struct port_visibility_test port_visibility_now;
static int port_visibility_counting;   /* PORT_PUSH_PIXEL_COUNT's word */
static int port_visibility_ended;      /* the current count has already been taken */

/* the test that took a count, by the count's serial, for the draws whose counts come later */
static struct port_visibility_entry
{
	unsigned long serial;
	DWORD index;
	/* for a test that still waited for counts when its index went to a later one: its pixels so far and the
	   counts still out. They go to the slot's last known count, which so follows a card that is more than three
	   frames behind */
	unsigned long pixels, pending;
} port_visibility_ring[PORT_VISIBILITY_RING];

/* Each slot rotates through three test indices, one per frame. */
#define PORT_VISIBILITY_PER_SLOT 3
/* the last whole count of each slot */
static unsigned long port_visibility_known[PORT_VISIBILITY_TESTS / PORT_VISIBILITY_PER_SLOT + 1];
/* How the last test at each index ended. A skipped test leaves the previous draw's count intact. */
enum
{
	PORT_VIS_TEST_DRAWN,
	PORT_VIS_SKIPPED_FLARE,
	PORT_VIS_SKIPPED_WATER
};
static unsigned char port_visibility_outcome[PORT_VISIBILITY_TESTS];

/* what a read answers where the test's own count is not known */
static unsigned long port_visibility_guess(DWORD index, int is_water)
{
	unsigned long const known = port_visibility_known[index / PORT_VISIBILITY_PER_SLOT];
	return known || !is_water ? known : 1;
}

/* the counts for the notes (port_visibility_counts, graphics_test_calls.h), and their places */
static unsigned long port_visibility_count[PORT_VISIBILITY_COUNTS];
enum
{
	PORT_VIS_ENDED, PORT_VIS_READ, PORT_VIS_DIFFERENT, PORT_VIS_FARTHEST, PORT_VIS_QUERIES, PORT_VIS_QUERIES_READ,
	PORT_VIS_LOST, PORT_VIS_UNCLEARED, PORT_VIS_SKIPPED, PORT_VIS_KNOWN
};

/* Adds a late pixel count to the test identified by serial. The test may
   still be running or may already have an index. If another test now
   uses that index, the ring keeps the old total until it is complete.
   That total updates only the slot's last known count.
   A count whose test is gone counts as lost. The software argument adds
   to the software path's own count. It is the same pixel count for a
   queued draw and 0 for a backend query. */
static void port_visibility_late(unsigned long serial, unsigned long pixels, unsigned long software)
{
	struct port_visibility_test *test;
	unsigned const ring_index = (unsigned)(serial % PORT_VISIBILITY_RING);
	struct port_visibility_entry *entry = &port_visibility_ring[ring_index];
	if (serial == port_visibility_now.serial && !port_visibility_ended)
	{
		port_visibility_now.pixels += pixels;
		port_visibility_now.software += software;
		if (port_visibility_now.pending)
			port_visibility_now.pending--;
		return;
	}
	if (entry->serial == serial)
	{
		test = &port_visibility_tests[entry->index];
		if (test->serial == serial)
		{
			test->pixels += pixels;
			test->software += software;
			if (test->pending == 1)
				port_visibility_known[entry->index / PORT_VISIBILITY_PER_SLOT] = test->pixels;
			/* Publish the updated pixel count before reducing pending.
   When port_visibility_counted reads zero with an acquire load,
   it can safely copy the completed result. */
			if (test->pending)
				__atomic_store_n(&test->pending, test->pending - 1, __ATOMIC_RELEASE);
			return;
		}
		/* its index went to a later test: the slot's last known count alone */
		if (entry->pending)
		{
			entry->pixels += pixels;
			if (!--entry->pending)
				port_visibility_known[entry->index / PORT_VISIBILITY_PER_SLOT] = entry->pixels;
			return;
		}
	}
	port_visibility_count[PORT_VIS_LOST]++;
}

/* the counts of the queued draws that are drawn by now, each to its test (the queue gives them in the draws' order
   and stops at the first not drawn yet) */
static void port_visibility_collect(void)
{
	unsigned long serial, pixels;
	while (port_raster_visibility_read(&serial, &pixels))
		port_visibility_late(serial, pixels, pixels);
}

/* Brings in the counts a test still waits for. It waits for the submission that covers its last query
   and for its last queued draw. If the submission is still being recorded or the wait fails, the backend
   tries to submit and wait for all outstanding work.
   If the backend has gone off, a count can stay out and test->pending is not 0 */
static void port_visibility_settle(struct port_visibility_test const *test)
{
	port_vulkan_queries_settle(test->serial);
	port_raster_visibility_wait(test->serial);
	port_visibility_collect();
}

/* Collects the pixel counts from finished backend queries and queued draws without waiting. */
static void port_visibility_look(void)
{
	port_vulkan_queries_look();
	port_visibility_collect();
}

/* ---- the push words (graphics_push.c reads them) ---- */

/* PORT_PUSH_REPORT_CLEAR: 1, the game's only value, clears the pixel count; another one means another report */
void port_visibility_clear(DWORD value)
{
	unsigned long serial;
	if (value != 1)
	{
		port_graphics_note("graphics: a report clear other than the pixel count's (method 0x17c8): passed over");
		return;
	}
	/* the counts finished since the last clear go to their tests before the serial moves on */
	port_visibility_collect();
	/* this test's draws may stay in the queue only while the software path alone draws; with the backend on, one the
	   software path gets is drawn at once */
	port_raster_visibility_later(!port_vulkan_on());
	/* (0 is no test: a serial that comes round, after some 276 days, passes it by) */
	serial = port_visibility_now.serial + 1;
	port_visibility_now = (struct port_visibility_test){ .serial = serial ? serial : 1 };
	port_visibility_ended = 0;
}

/* PORT_PUSH_PIXEL_COUNT: 1, the game's only value, turns counting on; the test's end turns it off */
void port_visibility_enable(DWORD value)
{
	port_visibility_counting = value != 0;
}

unsigned long port_visibility_serial(void)
{
	return port_visibility_counting ? port_visibility_now.serial : 0;
}

/* ---- the draws' pixels ---- */

/* Marks the current visibility test as the water's when its draw begins.
   Only the water's draw has the stencil on. Its stencil test always passes and the draw replaces the stencil
   where the depth test passes. The flares have it off. */
void port_visibility_mark_water(void)
{
	if (port_visibility_serial() && D3D__RenderState[D3DRS_STENCILENABLE] &&
		D3D__RenderState[D3DRS_STENCILFUNC] == D3DCMP_ALWAYS &&
		D3D__RenderState[D3DRS_STENCILPASS] == D3DSTENCILOP_REPLACE)
		port_visibility_now.is_water = 1;
}

void port_visibility_log_draw(int what, unsigned long triangles)
{
	if (!port_visibility_serial())
		return;
	if (what == PORT_VISIBILITY_GIVEN)
		port_visibility_now.draws++;
	else if (what == PORT_VISIBILITY_TRIANGLES)
		port_visibility_now.triangles += triangles;
	else
		port_visibility_now.drawn++;
}

void port_visibility_software(unsigned long pixels, int answer)
{
	if (!port_visibility_serial())
		return;
	/* the draw stayed in the queue: its count comes later (port_visibility_collect), and pixels is 0 */
	if (port_raster_visibility_queued())
	{
		port_visibility_now.pending++;
		return;
	}
	port_raster_wait(PORT_STEP_VISIBILITY);
	if (answer)
		port_visibility_now.pixels += pixels;
	port_visibility_now.software += pixels;
}

void port_visibility_query_made(unsigned long serial)
{
	port_visibility_count[PORT_VIS_QUERIES]++;
	if (serial == port_visibility_now.serial && !port_visibility_ended)
		port_visibility_now.pending++;
}

/* Passes a backend query's pixel count to port_visibility_late for the test with this serial. */
void port_visibility_query_read(unsigned long serial, unsigned long pixels)
{
	port_visibility_count[PORT_VIS_QUERIES_READ]++;
	port_visibility_late(serial, pixels, 0);
}

void port_visibility_counts(unsigned long counts[PORT_VISIBILITY_COUNTS])
{
	memcpy(counts, port_visibility_count, sizeof(port_visibility_count));
}

/* the log's file; NULL while no log is written */
static FILE *port_visibility_log_file;
/* Writes and flushes a line when logging is enabled and a test ends in a drawn frame or its own result is read.
   what is "end" or "read". Tabs stand between the columns, and the file's first line names them. A test's
   "pixels" are the answer so far, and "queries out" the counts not there yet.
   The last three columns count draws submitted to the target layer, triangles left after culling and draws
   rendered by either path. */
static void port_visibility_log(char const *what, DWORD index, struct port_visibility_test const *test)
{
	static int asked;
	if (!asked)
	{
		char const *path = getenv("HALO2_PORT_VISIBILITY_LOG");
		asked = 1;
		if (path && *path)
		{
			port_visibility_log_file = fopen(path, "w");
			if (!port_visibility_log_file)
				port_graphics_note("graphics: the visibility tests' log could not be written");
			else
				fprintf(port_visibility_log_file,
					"what\tframe\tindex\tserial\tpixels\tsoftware\tqueries out\tdraws\ttriangles\tdrawn\n");
		}
	}
	if (!port_visibility_log_file)
		return;
	fprintf(port_visibility_log_file, "%s\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\t%lu\n",
		what, port_graphics.swaps, (unsigned long)index, test->serial,
		test->pixels, test->software, test->pending, test->draws, test->triangles, test->drawn);
	fflush(port_visibility_log_file);
}

/* ---- the calls ---- */

/* Close the current count so late results go to the recorded test. */
static inline void port_visibility_stop_counting(void)
{
	port_visibility_ended = 1;
	port_visibility_counting = 0;
}

/* Return 1 for a valid test index. Both device calls report the same error for a bad index. */
static inline __attribute__((always_inline)) int port_visibility_index_fits(DWORD index)
{
	if (index < PORT_VISIBILITY_TESTS)
		return 1;
	port_graphics_note("graphics: a visibility test index past the device's table: E_FAIL");
	return 0;
}

/* D3DDevice_EndVisibilityTest(index): the count so far becomes the test's result, counts still out go to it when they
   come, and counting stops. The game marks the test as made only where the answer is S_OK. An index past the table,
   which no caller passes, gets E_FAIL */
PORT_GFX_CALL(D3DDevice_EndVisibilityTest);
HRESULT WINAPI port_D3DDevice_EndVisibilityTest(DWORD index)
{
	struct port_visibility_test *test;
	struct port_visibility_entry *entry;
	/* the test's own draw may still be in words the device has not run */
	port_push_run();
	if (!port_visibility_index_fits(index))
		return E_FAIL;
	if (!port_visibility_now.serial || port_visibility_ended)
		port_visibility_count[PORT_VIS_UNCLEARED]++;
	test = &port_visibility_tests[index];
	/* A skipped frame draws nothing for this test. A read uses the
	   slot's last known count, with a minimum of one pixel for water.
	   The index keeps its earlier test, which may still await counts. */
	if (port_frame_left_out)
	{
		port_visibility_outcome[index] = port_visibility_now.is_water ? PORT_VIS_SKIPPED_WATER : PORT_VIS_SKIPPED_FLARE;
		port_visibility_stop_counting();
		port_visibility_count[PORT_VIS_SKIPPED]++;
		return S_OK;
	}
	port_visibility_outcome[index] = PORT_VIS_TEST_DRAWN;
	/* what this index's earlier test still waits for is brought in first */
	if (test->pending)
	{
		if (port_frames_visibility_waits())
			port_visibility_settle(test);
		else
			port_visibility_look();
		/* not all there without a wait: the rest goes to the slot's last known count (port_visibility_late) */
		entry = &port_visibility_ring[test->serial % PORT_VISIBILITY_RING];
		if (test->pending && entry->serial == test->serial)
		{
			entry->pixels = test->pixels;
			entry->pending = test->pending;
		}
	}
	port_visibility_now.frame = port_graphics.swaps;
	*test = port_visibility_now;
	entry = &port_visibility_ring[test->serial % PORT_VISIBILITY_RING];
	entry->serial = test->serial;
	entry->index = index;
	entry->pending = 0;
	if (!test->pending)
		port_visibility_known[index / PORT_VISIBILITY_PER_SLOT] = test->pixels;
	port_visibility_stop_counting();
	port_visibility_count[PORT_VIS_ENDED]++;
	port_visibility_log("end", index, test);
	return S_OK;
}

/* Copy whichever parts of the stored result the caller requested. */
static inline void port_visibility_copy_result(struct port_visibility_test const *test, UINT *pixels, ULONGLONG *timestamp)
{
	if (pixels)
		*pixels = (UINT)test->pixels;
	if (timestamp)
		*timestamp = test->frame;
}

/* Returns S_OK with the number of pixels that pass the visibility test.
   An unused index gives zero pixels. An index outside the table gets E_FAIL.

   A skipped test gets the slot's guess and the number of frames presented
   at the read. The same applies when a read does not wait and the count
   is still missing after checking for finished draws and queries.

   Other reads get the frame count at the end of the test. If a wait
   leaves queries outstanding, the answer is the software count when
   it is nonzero and the slot's guess otherwise.
   The game requests the timestamp but ignores its value. */
PORT_GFX_CALL(D3DDevice_GetVisibilityTestResult);
HRESULT WINAPI port_D3DDevice_GetVisibilityTestResult(DWORD index, UINT *pixels, ULONGLONG *timestamp)
{
	struct port_visibility_test *test;
	if (!port_visibility_index_fits(index))
		return E_FAIL;
	test = &port_visibility_tests[index];
	/* a test of a frame left out, or one whose count is not there yet where the read does not wait: the slot's last
	   known count (0 before its first; never 0 for the water's) */
	if (port_visibility_outcome[index] != PORT_VIS_TEST_DRAWN || (test->pending && !port_frames_visibility_waits()))
	{
		unsigned char outcome;
		port_visibility_look();
		outcome = port_visibility_outcome[index];
		if (outcome != PORT_VIS_TEST_DRAWN || test->pending)
		{
			port_visibility_count[PORT_VIS_KNOWN]++;
			if (pixels)
				*pixels = (UINT)port_visibility_guess(index, outcome == PORT_VIS_TEST_DRAWN ?
					test->is_water : outcome == PORT_VIS_SKIPPED_WATER);
			if (timestamp)
				*timestamp = port_graphics.swaps;
			return S_OK;
		}
	}
	if (test->pending)
		port_visibility_settle(test);
	if (test->pending)
	{
		/* The backend went off or a query read failed. Take the software path's count where it is nonzero,
		   else the slot's last known count, at least one pixel for the water */
		test->pixels = test->software ? test->software : port_visibility_guess(index, test->is_water);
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
	port_visibility_copy_result(test, pixels, timestamp);
	return S_OK;
}

int port_visibility_counted(DWORD index, UINT *pixels, ULONGLONG *timestamp)
{
	struct port_visibility_test const *test = &port_visibility_tests[index];
	/* (the check and the log have more to say to a read than the answer) */
	if (!test->serial || port_visibility_outcome[index] != PORT_VIS_TEST_DRAWN ||
		__atomic_load_n(&test->pending, __ATOMIC_ACQUIRE) || port_vulkan_checking() || port_visibility_log_file)
		return 0;
	port_visibility_count[PORT_VIS_READ]++;
	port_visibility_copy_result(test, pixels, timestamp);
	return 1;
}
