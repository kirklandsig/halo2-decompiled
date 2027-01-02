/* port/graphics/room_test.cpp tests how the Vulkan backend handles time,
   memory limits, device failures and shutdown during a draw.
   Start with the list below. main selects a test by name and reads its arguments.
   ROOM_RUNS in watch_tests.py gives the arguments and settings for each run.
   For runs in ROOM_SMALL, run_room_jobs also sets the memory limit from an earlier run.
   A shape is the set of draw states that determines the shader and pipeline.
   An open shape takes its texture level settings from the uniform buffer. Its
   pipeline can draw in place of a shape's own until a thread has made that one.
   test.py runs the tests under host/vulkan_watch.c. The program can advance
   the clock in host/test_clock.c. levels_test.h supplies the test level,
   its materials and the code that draws it.

     ahead   twelve of a level's materials drawn, eleven minutes of play, then
             eight more: the shapes made ahead of the level are still there
     twice   draw with the small bitmap again after ten minutes without it.
             On the processor, both bitmaps use the same open pipeline.
             Check that the drawing thread builds no pipeline. Report how
             many shapes start using an open pipeline in the first four
             frames after the small bitmap returns.
     small   draw 32 textures each frame. When they just exceed card memory,
             check that the backend recreates at most four per frame on average.
     off     the backend turned off for good: its threads stop, and what it
             had of the device goes
     exit    end the program shortly after the failure. The watch checks
             that no thread is still making a pipeline at exit.
     second  the first card cannot be opened: the next one is
     submit  the backend recovers after a submission fails for lack of memory.
             That frame may be incomplete. Every later picture must be right.
     image   the same check when allocation fails for a new target's image
     again   a pipeline refused once for want of memory is asked for later
     hang    the game resumes after HALO2_PORT_VULKAN_WAIT seconds when
             the device stops answering without reporting an error.
             The backend keeps the device's resources because it may still
             be working. It reopens a card after the first hang and gives up
             after the second. It gives up on a software driver after one hang.
     stuck   the driver also holds a port thread. The backend gives up
             without reopening the device.
     slow    the watch simulates a temporary hang on the processor.
             Shutdown must wait out the simulated hang.
     leave   another thread shuts down Vulkan while such a driver takes
             four seconds to make a draw's pipeline. Shutdown waits for it.
     asks    the window's question whether a piece of memory still fits:
             what no draw reads goes before the answer is no
     bound   past a number of megabytes the textures go that no draw reads,
             and those that a view does read all stay
     between alternate between two levels, as when returning to the menus.
             Check that prepared pipelines survive the return, or that the
             backend respects a small limit on the number it keeps.
     blocks  textures of different sizes come and go. Sharing memory blocks
             reduces allocations and gives the same picture.
     emptied make room for a new target by freeing an empty memory block.
             Check that the next draw reuses all eight textures.
     addresses  the backend prepares a level's pipelines when it has enough
             address space. With little space left, it waits for draws to ask.
     corners the buffer the corners are written to lies in the card's own
             memory where the processor sees it and there is room, else in
             the host's: the same picture
     parts   a frame with far more triangles than a part of their buffer
             holds. With a part for each command buffer, the card gets them
             in pieces and the game never waits for all submitted work
             to make room for more corners.
             With one part for both, the game waits again and again.
             The picture is the same either way.
     split   no descriptor set for the second piece of a draw. Check
             that each square blends and counts once.
     many    a frame of more draws than there are uniform slots: the same
             picture, and a card is given it in two pieces
     pieces  a frame whose corners are a little more than a part holds: the
             two pieces are of nearly one size, not a full one and a small rest,
             also where every second frame is left out
     told    a slow pipeline build in the middle of quick
             frames: the log says that this frame was slow, and why
     nothing a stage without a texture needs a substitute image. Check the
             draw that frees a texture to make room for that image.
     goes    the device hangs while freeing a texture or framebuffer during
             a frame. The backend must stop creating resources and starting
             commands on that device.
     refused the card has no memory for the commands that wait until an
             image is free: what was given before is waited for all the same
     coverage check every depth and stencil word after drawing fog coverage.
             The card refuses calls needed for some draws and has no memory
             to enlarge the buffer used to read the results back.
     showing shut down Vulkan from another thread while the window reads
             a frame. Keep the pixels until the window returns. If the
             window thread calls shutdown itself, it must not wait for itself.
     beside  shut down Vulkan while the driver checks whether the window's
             memory request fits. Shutdown must wait for the answer. */
#include "levels_test.h"
#include "test_scenes.h"
#include "vulkan_api.h"

/* host/test_clock.c has the clock, the wait for a processor and the backend's end on another thread.
   host/watch_bridge.c has test_ask, test_fail and test_slow. The comment above watch_ask in
   host/vulkan_watch.c lists the words test_ask takes and what each one gives. */
extern "C" void __cdecl test_later(long seconds);
extern "C" long __cdecl test_ask(char const *what);
extern "C" long __cdecl test_kept_waiting(void);
extern "C" void __cdecl test_fail(char const *name, long count, int result);
extern "C" int __cdecl port_test_clock(int which, long long out[2]);
extern "C" void __cdecl test_slow(char const *call_and_milliseconds);
extern "C" int __cdecl test_end_beside(void (__cdecl *end)(void), int inside);
extern "C" void __cdecl test_end_answers(long answers[2]);

/* Keep failing even if the backend retries the request after freeing memory. */
enum { REPEATED_FAILURES = 100000 };

/* Counter order for port_vulkan_loss_counts and port_vulkan_block_counts (graphics_test_calls.h). */
enum { DEVICES_LOST, DEVICES_REOPENED, REOPENINGS_FAILED, LOSS_COUNTS };
enum { BLOCKS_ALLOCATED, BLOCKS_GIVEN_BACK, IMAGES_PLACED, BLOCKS_HELD, BLOCK_COUNTS };

/* Present the loading frames with the old level detached, then install the new level's tables. */
static void load_level(int level)
{
	enum { LOADING_FRAMES = 40 };
	level_there(0);
	for (int i = 0; i < LOADING_FRAMES; i++)
	{
		clear_all(0xff000000 | i * 0x020202);
		D3DDevice_Swap(0);
	}
	level_there(build(level));
}

/* Draw and present COUNT frames. Draw each material from FROM up to but
   excluding TO in its own cell. With SMALL set, use the small substitute
   in place of the full six-level bitmap. */
static void some_frames(int level, int from, int to, int small, int count)
{
	for (int n = 0; n < count; n++)
	{
		clear_all(0xff203040);
		for (int m = from; m < to; m++)
			material_draw(level, m, 0, m, small);
		D3DDevice_Swap(0);
	}
}

/* Draws frames while any pipeline table entry still uses a substitute.
   An open pipeline can serve in its place while the device builds it.
   After 4,000 frames, report how many shapes still use a substitute. */
static void settle(int level, int from, int to, int small)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	for (int i = 0; i < 4000 && counts.standing; i++)
	{
		some_frames(level, from, to, small, 1);
		usleep(5000);
		port_vulkan_level_counts(&counts);
	}
	if (counts.standing)
		printf("note %lu shapes still stand on an open one\n", counts.standing);
}

/* Return how many pipelines the drawing thread has tried to build in this level. */
static unsigned long own_made(void)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	return counts.own;
}

/* Check that materials first drawn after eleven minutes still have their prepared pipelines. */
static void ahead_part(void)
{
	unsigned long before[PIPELINE_COUNTS], after[PIPELINE_COUNTS], own;
	/* Skip the last four materials, whose second part has two possible blocks (of_parts in levels_test.h). */
	enum { FIRST_PART = 12, FIRST_TWO_PART_MATERIAL = MATERIALS - 4 };
	load_level(0);
	some_frames(0, 0, FIRST_PART, 0, 40);
	settle(0, 0, FIRST_PART, 0);
	port_vulkan_pipeline_counts(before);
	own = own_made();
	/* eleven minutes in the same rooms */
	for (int i = 0; i < 11; i++)
	{
		test_later(60);
		some_frames(0, 0, FIRST_PART, 0, 40);
	}
	port_vulkan_pipeline_counts(after);
	printf("note made ahead and not drawn yet: %lu before the eleven minutes, %lu after, %lu given back undrawn\n",
		before[HELD_UNUSED], after[HELD_UNUSED], after[RELEASED_UNUSED] - before[RELEASED_UNUSED]);
	/* and into the next */
	some_frames(0, FIRST_PART, FIRST_TWO_PART_MATERIAL, 0, 1);
	own = own_made() - own;
	printf("note %lu of %d materials first seen then were compiled by the drawing thread\n",
		own, FIRST_TWO_PART_MATERIAL - FIRST_PART);
	TEST_CHECK("ahead", "a material first seen after eleven minutes of a level finds the shape made ahead of it", own == 0);
}

/* Check that the drawing thread builds no pipeline when the small bitmap returns.
   The small bitmap goes unused for ten minutes. On the processor, the full bitmap uses the same pipeline. */
static void twice_part(void)
{
	enum { M = 2 };                          /* a bitmap of several levels: small at first, and whole */
	unsigned long own, before[PIPELINE_COUNTS], after[PIPELINE_COUNTS];
	level_counts counts;
	load_level(0);
	some_frames(0, M, M + 1, 1, 40);
	settle(0, M, M + 1, 1);
	/* Five minutes later the bitmap is whole. On a card the new shape uses the same open pipeline at first.
	   On the processor the shape stays the same. */
	test_later(300);
	some_frames(0, M, M + 1, 0, 40);
	settle(0, M, M + 1, 0);
	port_vulkan_pipeline_counts(before);
	/* On a card this brings the first shape to ten minutes of disuse and the open one to five.
	   On the processor the full bitmap still uses the open shape. */
	test_later(310);
	some_frames(0, M, M + 1, 0, 40);
	port_vulkan_pipeline_counts(after);
	own = own_made();
	/* and the small bitmap is drawn with again */
	port_vulkan_level_counts(&counts);
	unsigned long const stood = counts.stood;
	some_frames(0, M, M + 1, 1, 4);
	port_vulkan_level_counts(&counts);
	settle(0, M, M + 1, 1);
	usleep(300000);
	some_frames(0, M, M + 1, 1, 4);
	printf("note given back %lu; wanted again: stood on the open one %lu times\n",
		after[RELEASED_USED] - before[RELEASED_USED], counts.stood - stood);
	own = own_made() - own;
	unsigned long const ahead = after[HELD_UNUSED];
	port_vulkan_pipeline_counts(after);
	printf("note compiled by the drawing thread %lu; made by a thread for nobody %ld\n", own, (long)(after[HELD_UNUSED] - ahead));
	TEST_CHECK("twice", "a shape wanted again is made by a thread while its open one stands in", own == 0);
}

/* Material 12 uses pictures[0], the bitmap that draw_plain_textures replaces for each cell. */
enum { PLAIN_TEXTURE_MATERIAL = 12 };
static D3DTexture *plain[32];

/* Fill each square texture with a distinct solid color. */
static void plain_textures(int count, int side)
{
	for (int i = 0; i < count; i++)
	{
		D3DLOCKED_RECT r;
		plain[i] = D3DDevice_CreateTexture2(side, side, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(plain[i], 0, &r, NULL, 0);
		for (int k = 0; k < side * side; k++)
			((DWORD *)r.pBits)[k] = 0xff000000 | (DWORD)(i * 0x070503 + 0x202020);
		D3DTexture_UnlockRect(plain[i], 0);
	}
}

/* Draw the requested range of textures, one per cell, without reading back or presenting the frame. */
static void draw_plain_textures(int from, int to)
{
	clear_all(0xff203040);
	for (int i = from; i < to; i++)
	{
		pictures[0] = plain[i];
		material_draw(0, PLAIN_TEXTURE_MATERIAL, 0, i, 0);
	}
}

/* Checks how many textures the backend recreates per frame when they do not all fit.
   Read back only the last frame so earlier frames can fill the texture cache
   without waiting for a copy. */
static void small_part(int processor)
{
	enum { TEXTURES = 32, SIDE = 256, FRAMES = 12, SETTLED = 4 };
	unsigned long long first[2], last[2];
	plain_textures(TEXTURES, SIDE);
	for (int n = 0; n < FRAMES; n++)
	{
		if (n == SETTLED)
			port_vulkan_texture_four_counts(first);
		draw_plain_textures(0, TEXTURES);
		if (n == FRAMES - 1)
			port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
		D3DDevice_Swap(0);
	}
	port_vulkan_texture_four_counts(last);
	DWORD const hash = hash_level_pixels();
	double const made = (double)(long)(last[0] - first[0]) / (FRAMES - SETTLED);
	printf("note the backend is %s; %.1f of %d textures made again in every frame\n", port_vulkan_on() ? "on" : "off", made, TEXTURES);
	printf("hash small %08lx\n", hash);
	/* (where the processor draws there is no other memory to go to) */
	TEST_CHECK("small", "a few textures too many are not all of them made again in every frame", port_vulkan_on() &&
		(made <= 4 || processor));
}

/* Allocate storage for a 32-bit render target and return its physical address. */
static DWORD target_address(DWORD width, DWORD height)
{
	return port_video_physical(port_video_alloc(width * height * sizeof(DWORD), PORT_VIDEO_PAGE));
}

/* Clear a square target at DATA to request its image. Restore the back buffer but leave the target's viewport set. */
static void target_at(DWORD data, DWORD side)
{
	static D3DSurface surface;
	surface_at(&surface, data, COLOR_SURFACE, side, side);
	D3DDevice_SetRenderTarget(&surface, NULL);
	set_viewport(0, 0, side, side);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff102030, 1.0f, 0);
	D3DDevice_SetRenderTarget(back, depth);
}

/* Allocates memory for a square render target and clears it to make the device request its image. */
static void new_target(DWORD side)
{
	target_at(target_address(side, side), side);
}

/* Check that pipeline workers stop and release memory when the backend shuts down.
   With EXIT_AT_ONCE the watch checks for threads still building pipelines at exit. */
static void off_part(int exit_at_once)
{
	enum { MAX_SHAPE_THREADS = 8 };   /* PORT_VK_SHAPES_THREADS in vulkan/shapes_ahead.h */
	load_level(0);
	some_frames(0, 0, 1, 0, 1);
	test_fail("vkCreateImage", REPEATED_FAILURES, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	new_target(64);
	long const at_once = test_ask("asked");
	printf("note the backend is %s, a level's shapes not all made: %ld asked for so far\n", port_vulkan_on() ? "on" : "off", at_once);
	if (exit_at_once)
	{
		usleep(30000);
		printf("done 0\n");
		fflush(NULL);
		return;
	}
	usleep(3000000);
	long const later = test_ask("asked");
	some_frames(0, 0, 1, 0, 4);
	printf("note %ld more asked for in the three seconds after it; %ld pieces of the device's memory still held\n", later - at_once,
		test_ask("live"));
	TEST_CHECK("off", "the backend is off", !port_vulkan_on());
	TEST_CHECK("off", "its threads make no more pipelines (but the one each has in hand)", later - at_once <= MAX_SHAPE_THREADS);
	TEST_CHECK("off", "and what it had of the device's memory is given back", test_ask("live") == 0);
}

/* Checks that the backend is on at the end and every later picture is right after CALL fails for lack of memory
   during one frame. The frame in which it fails may be incomplete.
   With TARGET set, CALL fails at every try while a new render target is cleared. Otherwise it fails once. */
static void once_part(char const *part, char const *call, int target)
{
	enum { FRAMES = 40, FAILURE_FRAME = 10 };
	DWORD want = 0;
	int wrong = 0, by_backend = 0;
	unsigned long losses[LOSS_COUNTS];
	level_there(0);
	for (int n = 0; n < FRAMES; n++)
	{
		if (n == FAILURE_FRAME)
		{
			test_fail(call, target ? REPEATED_FAILURES : 1, VK_ERROR_OUT_OF_DEVICE_MEMORY);
			if (target)
			{
				new_target(64);
				test_fail(call, 0, VK_ERROR_OUT_OF_DEVICE_MEMORY);
			}
		}
		DWORD const hash = frame(0, 0);
		if (n == 0)
			want = hash;
		if (n != FAILURE_FRAME)
			wrong += hash != want;
		if (n > FAILURE_FRAME)
			by_backend += port_vulkan_on() != 0;
		/* After a shortage of memory the backend can retry at a present at least two seconds later
		   (vulkan/lost_card.h). Move the clock past that. */
		if (n == FAILURE_FRAME || n == FAILURE_FRAME + 2)
			test_later(5);
	}
	port_vulkan_loss_counts(losses);
	printf("note %s refused once in frame %d of %d: %d frames after it drawn by the backend, %d pictures wrong; opened again %lu "
		"times\n", call, FAILURE_FRAME, FRAMES, by_backend, wrong, losses[DEVICES_REOPENED]);
	TEST_CHECK(part, "every later picture is right", wrong == 0);
	TEST_CHECK(part, "the backend draws again after one refusal for want of memory", port_vulkan_on() != 0);
}

/* Check that a later draw retries a pipeline the driver refused once. */
static void again_part(void)
{
	unsigned long before[PIPELINE_COUNTS], after[PIPELINE_COUNTS];
	level_there(0);
	some_frames(0, 0, 4, 0, 4);
	port_vulkan_pipeline_counts(before);
	test_fail("vkCreateGraphicsPipelines", 1, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	some_frames(0, 0, 5, 0, 4);
	test_later(60);
	some_frames(0, 0, 5, 0, 40);
	port_vulkan_pipeline_counts(after);
	printf("note pipelines there: %lu before, %lu a minute after one more was refused once\n",
		before[HELD_USED], after[HELD_USED]);
	TEST_CHECK("again", "a pipeline refused once for want of memory is there a minute later",
		after[HELD_USED] == before[HELD_USED] + 1);
}

/* Return seconds on the test clock relative to the first reading rounded down to a whole second. */
static double seconds(void)
{
	/* host/test_clock.c writes a timespec with 64-bit seconds. The low word of the next slot holds nanoseconds. */
	static long long first;
	long long now[2];
	port_test_clock(HOST_STEADY_CLOCK, now);
	if (!first)
		first = now[0];
	return (double)(now[0] - first) + (double)(long)now[1] / 1e9;
}

/* Checks how long a hung device holds up the game and whether the backend recovers.
   A hang can leave an incomplete picture, even in the first frame.
   Compare only frames without a hang.
   TIMES is the expected number of hangs. AGAIN says whether the backend
   should be drawing at the end. */
static void hang_part(int times, int again)
{
	/* ROOM_HANGS in watch_tests.py sets a one-second timeout. Count waits of a tenth of a second
	   and allow for time when the host had no processor available for the test. */
	enum { FRAMES = 60, MIN_WAITS = 5, MAX_WAITS = 11 };
	double const min_elapsed_seconds = 0.9, max_seconds_without_scheduling_delays = 3.5;
	DWORD want = 0;
	unsigned long losses[LOSS_COUNTS], before = 0;
	double longest = 0, longest_held = 0;    /* by the clock, and without what a busy PC took of it */
	long most = 0, least = 1000;             /* the waits of a tenth of a second for a device that hangs */
	int wrong = 0, drawn_after_first_hang = 0, last_hang = -1, frames_without_hang = 0;
	level_there(0);
	for (int n = 0; n < FRAMES; n++)
	{
		long const asked = test_ask("unanswered"), kept = test_kept_waiting();
		double const from = seconds();
		DWORD const hash = frame(0, 0);
		double const took = seconds() - from;
		port_vulkan_loss_counts(losses);
		if (losses[DEVICES_LOST] != before)
		{
			long const waits = test_ask("unanswered") - asked;
			double const held = took - (test_kept_waiting() - kept) / 1000.0;
			longest = took > longest ? took : longest;
			longest_held = held > longest_held ? held : longest_held;
			most = waits > most ? waits : most;
			least = waits < least ? waits : least;
			last_hang = n;
		}
		else if (frames_without_hang++ == 0)
			want = hash;
		else
			wrong += hash != want;
		before = losses[DEVICES_LOST];
		/* Count all frames drawn by the backend after the first hang, excluding each hang itself. */
		drawn_after_first_hang += last_hang >= 0 && last_hang < n && port_vulkan_on() != 0;
		usleep(last_hang >= 0 ? 30000 : 0);
	}
	printf("note of %d frames it hung in %lu, for %ld to %ld waits and at most %.1f s, %.1f of them not for want of a processor; "
		"%d others wrong; the backend drew %d after the first hang, excluding hangs; opened again %lu times\n",
		FRAMES, losses[DEVICES_LOST], least, most, longest, longest_held, wrong, drawn_after_first_hang, losses[DEVICES_REOPENED]);
	TEST_CHECK("hang", "a device that never answers holds the game for the seconds asked for, no less and little more",
		longest >= min_elapsed_seconds && least >= MIN_WAITS && most <= MAX_WAITS &&
		longest_held < max_seconds_without_scheduling_delays);
	TEST_CHECK("hang", "every other picture is right", wrong == 0);
	TEST_CHECK("hang", again ? "the backend resumes drawing and stays on" : "the backend is off at the end",
		again ? port_vulkan_on() && drawn_after_first_hang > 10 : !port_vulkan_on());
	TEST_CHECK("hang", "device losses and reopenings match the simulated hangs",
		losses[DEVICES_LOST] == (unsigned long)times && losses[DEVICES_REOPENED] == (unsigned long)(again ? times : times - 1));
}

/* Check that the simulated hang ends during shutdown, after the backend gives up on the driver. */
static void slow_part(void)
{
	int n;
	level_there(0);
	for (n = 0; n < 200 && port_vulkan_on(); n++)
		frame(0, 0);
	long const before = test_ask("silent");
	double const from = seconds();
	port_vulkan_end();
	printf("note given up after %d frames; the end took %.1f s\n", n, seconds() - from);
	TEST_CHECK("slow", "the driver is given up while it still works", before == 1 && !port_vulkan_on());
	TEST_CHECK("slow", "and is done when the program's end goes on", test_ask("silent") == 0);
}

/* Start shutdown while a thread is making a pipeline and check that it leaves the driver in time. */
static void leave_part(void)
{
	long answers[2];
	load_level(0);
	if (!test_end_beside(port_vulkan_end, 1))
		return;
	some_frames(0, 0, 1, 0, 1);
	test_end_answers(answers);
	printf("note the end took %ld ms with a thread in the driver, and %ld were left there\n", answers[0], answers[1]);
	TEST_CHECK("leave", "a driver that draws on the processor has nobody inside when the end goes on", answers[1] == 0);
}

/* Clear and present one frame, returning the longest time so far. */
static double time_clear_and_swap(double longest)
{
	double const from = seconds();
	clear_all(0xff203040);
	D3DDevice_Swap(0);
	double const took = seconds() - from;
	return took > longest ? took : longest;
}

/* Check that software drawing resumes promptly when the hung driver also holds a pipeline worker. */
static void stuck_part(void)
{
	double longest = 0;
	int n;
	load_level(0);
	/* (its threads make pipelines now, five seconds each: clears alone) */
	for (n = 0; n < 200 && port_vulkan_on(); n++)
		longest = time_clear_and_swap(longest);
	for (int i = 0; i < 20; i++)
	{
		longest = time_clear_and_swap(longest);
		usleep(5000);
	}
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	printf("note it hung after %d frames; the longest frame %.1f s; the backend is %s\n", n, longest, port_vulkan_on() ? "on" : "off");
	TEST_CHECK("stuck", "a driver that keeps a thread holds the game no longer than that wait and two seconds", longest < 4.5);
	TEST_CHECK("stuck", "and is not opened again", !port_vulkan_on());
	TEST_CHECK("stuck", "the port's own drawing goes on", (g_pixels[0] & 0xffffff) == 0x203040);
	usleep(6000000);                            /* (the threads finish the shapes in hand and end) */
}

/* Read the back buffer before swapping and return the RGB hash of the picture just presented. */
static inline __attribute__((always_inline)) DWORD present_and_hash(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	D3DDevice_Swap(0);
	return hash_level_pixels();
}

/* Present the textures and return the RGB hash of the frame read before the swap. */
static DWORD plain_frame(int from, int to)
{
	draw_plain_textures(from, to);
	return present_and_hash();
}

/* Checks how the device answers the window's requests for memory.
   The device skips the memory check on a card and answers yes.
   On the processor, check that unused textures make room,
   recently read textures stay, and a reservation can be released.
   ROOM is the device's capacity in megabytes. */
static void asks_part(int room, int processor)
{
	enum { FIT_REQUESTS, FIT_RETRIES, FIT_FAILURES, FIT_COUNTS };
	unsigned long asks[FIT_COUNTS];
	plain_textures(32, 256);
	DWORD const all_textures_hash = plain_frame(0, 32), one_texture_hash = plain_frame(0, 1);
	if (!processor)
	{
		TEST_CHECK("asks", "a card's memory is none of the program's addresses: there is always room",
			port_vulkan_room(PORT_WINDOW_ROOM_FITS, 4000) == 1 && port_vulkan_room(PORT_WINDOW_ROOM_HOLD, 4000) == 1);
		return;
	}
	plain_frame(0, 32);
	long const full = test_ask("mb");
	unsigned const over = (unsigned)(room - full + 4);
	/* (they were read a moment ago: they stay, and the answer is no; frames
	   left out in between have no draws and do not make it longer ago) */
	for (int left = 0; left < 3; left++)
		D3DDevice_Swap(0);
	int const fits_with_recent_textures = port_vulkan_room(PORT_WINDOW_ROOM_FITS, over);
	long const kept = test_ask("mb");
	for (int n = 0; n < 4; n++)
		plain_frame(0, 1);
	int const fits_after_disuse = port_vulkan_room(PORT_WINDOW_ROOM_FITS, over);
	long const after = test_ask("mb");
	port_vulkan_room_asks(asks);
	printf("note %ld of %d MB in use with 32 textures; %u more: %d, %ld in use then; with one texture read since: %d, %ld in use then\n",
		full, room, over, fits_with_recent_textures, kept, fits_after_disuse, after);
	TEST_CHECK("asks", "a piece with no room for it: no, and nothing a view reads has gone",
		fits_with_recent_textures == 0 && kept == full);
	TEST_CHECK("asks", "what no draw has read lately goes before the answer is no", fits_after_disuse == 1 && after < full);
	TEST_CHECK("asks", "each question counted", asks[FIT_REQUESTS] == 2 && asks[FIT_RETRIES] == 1 && asks[FIT_FAILURES] == 1);
	int const held = port_vulkan_room(PORT_WINDOW_ROOM_HOLD, 8);
	long const with = test_ask("mb");
	port_vulkan_room(PORT_WINDOW_ROOM_LET_GO, 8);
	TEST_CHECK("asks", "a piece is held back, and let go", held == 1 && with >= after + 7 && test_ask("mb") <= after + 1);
	TEST_CHECK("asks", "more than there is: no", port_vulkan_room(PORT_WINDOW_ROOM_FITS, room + 1) == 0);
	TEST_CHECK("asks", "the pictures after it are right",
		plain_frame(0, 1) == one_texture_hash && plain_frame(0, 32) == all_textures_hash && port_vulkan_on());
}

/* Check that the texture memory limit spares the current view and frees images after ten seconds of disuse. */
static void bound_part(void)
{
	unsigned long long first[2], last[2], round[2];
	plain_textures(32, 256);
	DWORD const want = plain_frame(0, 32);
	port_vulkan_texture_four_counts(first);
	int wrong = 0;
	for (int n = 0; n < 24; n++)
	{
		/* (as with frames left out: three presents without draws before every other frame) */
		for (int left = 0; left < (n & 1 ? 3 : 0); left++)
			D3DDevice_Swap(0);
		test_later(1);
		wrong += plain_frame(0, 32) != want;
	}
	port_vulkan_texture_four_counts(last);
	long const megabytes_with_all = test_ask("mb");
	/* the player looks away for some seconds, and back */
	for (int n = 0; n < 6; n++)
	{
		test_later(1);
		plain_frame(0, 1);
	}
	plain_textures(4, 128);
	plain_frame(0, 4);
	wrong += plain_frame(4, 32) == 0;
	port_vulkan_texture_four_counts(round);
	/* a room of its own: a few textures, and now and then a new one */
	for (int n = 0; n < 12; n++)
	{
		test_later(1);
		plain_frame(0, 1);
	}
	plain_textures(8, 128);
	for (int n = 0; n < 8; n++)
		plain_frame(0, n + 1);
	long const megabytes_with_few = test_ask("mb");
	printf("note %ld MB with 32 textures read in every frame, %lu made again in 24 frames, %lu for four new ones after a look away; "
		"%ld MB once few of them are read\n", megabytes_with_all, (unsigned long)(last[0] - first[0]),
		(unsigned long)(round[0] - last[0]), megabytes_with_few);
	TEST_CHECK("bound", "a view that reads more than the bound keeps all of it", last[0] == first[0] && wrong == 0);
	TEST_CHECK("bound", "and finds it again after some seconds' look away", round[0] - last[0] == 4);
	TEST_CHECK("bound", "what no draw reads for ten seconds goes past it", megabytes_with_few <= megabytes_with_all - 16);
}

/* Check which prepared pipelines survive as two levels alternate.
   With MOST_PIPELINES zero, both levels should reuse all their pipelines on return. */
static void between_part(int most_pipelines)
{
	unsigned long counts[PIPELINE_COUNTS], handed[2];
	long made[4];
	for (int n = 0; n < 4; n++)
	{
		load_level(n & 1);
		/* The first frame can wait up to the level's time limit for the priority pipelines. */
		some_frames(n & 1, 0, 1, 0, 40);
		settle(n & 1, 0, 1, 0);
		made[n] = test_ask("asked");
	}
	port_vulkan_pipeline_counts(counts);
	port_vulkan_level_handed(handed);
	DWORD const hash = frame(1, 0);
	printf("note pipelines made after each of four levels, two in turn: %ld %ld %ld %ld; %lu taken by the next level, %lu kept for later levels; "
		"%lu there drawn, %lu undrawn\nhash between %08lx\n", made[0], made[1], made[2], made[3], handed[0], handed[1],
		counts[HELD_USED], counts[HELD_UNUSED], hash);
	if (most_pipelines)
	{
		TEST_CHECK("between", "no more are kept than the room has place for",
			(int)(counts[HELD_USED] + counts[HELD_UNUSED]) <= most_pipelines);
		TEST_CHECK("between", "and what there is place for is kept", handed[1] > 0);
	}
	else
		TEST_CHECK("between", "a level come back to finds everything made ahead of it before", made[3] == made[1] && made[2] == made[1]);
}

/* Draw the level repeatedly and count pictures whose RGB hash differs from the reference frame. */
static int count_frame_mismatches(int frames, DWORD reference)
{
	int wrong = 0;
	for (int n = 0; n < frames; n++)
		wrong += frame(0, 0) != reference;
	return wrong;
}

/* Checks where the buffer for the corners lies and that every picture is the same.
   EXPECTED_BUFFERS is the number of buffers expected in card memory that the processor can also write. */
static void corners_part(int expected_buffers)
{
	level_there(0);
	DWORD const first = frame(0, 0);
	int const wrong = count_frame_mismatches(6, first);
	printf("note buffers in the card's memory that the processor writes: %ld\nhash corners %08lx\n", test_ask("seen"), first);
	TEST_CHECK("corners", "they lie in the card's memory where it has the room, and nowhere else", test_ask("seen") == expected_buffers);
	TEST_CHECK("corners", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Checks whether filling the vertex buffer makes the device wait for all
   submitted work. With PARTS set, each command buffer has its own part
   of the rings and needs no such wait. The pictures must match either way. */
static void parts_part(int parts)
{
	enum { FRAMES = 8, RING = 1 };   /* RING indexes the waits for vertex buffer space. */
	port_vulkan_waits before, after;
	level_there(0);
	DWORD const first = frame(0, 0);
	port_vulkan_waits_of(&before);
	int const wrong = count_frame_mismatches(FRAMES, first);
	port_vulkan_waits_of(&after);
	unsigned long const waits = after.drains[RING] - before.drains[RING];
	printf("note waits for everything given, for \"%s\", in eight frames: %lu\nhash parts %08lx\n", after.names[RING], waits, first);
	TEST_CHECK("parts", parts ? "a part that is used up needs no wait for all the card was given" :
		"with one part for both buffers it does", parts ? waits == 0 : waits > FRAMES);
	TEST_CHECK("parts", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Draws and presents a frame of small rectangles and returns its RGB hash.
   Alternate the alpha reference so the backend cannot join consecutive rectangle draws. */
static DWORD many_frame(int draws)
{
	clear_all(0xff203040);
	material_draw(0, 1, 0, 0, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
	for (int i = 0; i < draws; i++)
	{
		float const x = (float)(i % 80 * 8 - 320) / 320.0f, y = (float)(240 - i / 80 * 6) / 240.0f;
		D3DDevice_SetRenderState(D3DRS_ALPHAREF, i & 1);
		D3DDevice_Begin(D3DPT_QUADLIST);
		for (int k = 0; k < 4; k++)
		{
			D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xff000000 | (DWORD)i * 0x010305);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, x + (k == 1 || k == 2 ? 4 / 320.0f : 0.0f),
				y - (k >= 2 ? 4 / 240.0f : 0.0f), 0.5f, 1.0f);
		}
		D3DDevice_End();
	}
	return present_and_hash();
}

/* Checks what happens when a frame needs more slots for draw constants
   than one part of the ring holds. With PARTS set, each command buffer
   has its own part and the frame goes to the card in two pieces.
   With one shared part, the device waits. The pictures must match. */
static void many_part(int parts)
{
	enum { DRAWS = 6000, FRAMES = 4 };
	unsigned long before[CARRY_COUNTS], after[CARRY_COUNTS];
	DWORD const first = many_frame(DRAWS);
	int wrong = 0;
	port_vulkan_carry_counts(before);
	for (int n = 0; n < FRAMES; n++)
		wrong += many_frame(DRAWS) != first;
	port_vulkan_carry_counts(after);
	unsigned long const turns = after[CARRY_TURNS] - before[CARRY_TURNS];
	printf("note a part of a ring used up %lu times in %d frames\nhash many %08lx\n", turns, FRAMES, first);
	TEST_CHECK("many", parts ? "each frame goes to the card in two pieces" : "with one part for both buffers it is waited for",
		turns == (parts ? FRAMES : 0u));
	TEST_CHECK("many", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Check that the largest piece uses at most 9/16 of the frame's vertex bytes
   when the vertices take slightly more than one part of the buffer.
   The device draws one frame in every EVERY frames. Compare pictures at the
   same position in successive cycles, including skipped frames. */
static void pieces_part(int every)
{
	enum { DRAWS = 3000, ROUNDS = 6 };
	unsigned long corners[2];
	DWORD before[2] = {0, 0};
	int wrong = 0, uneven = 0;
	for (int n = 0; n < ROUNDS * every; n++)
	{
		DWORD const hash = many_frame(DRAWS);
		port_vulkan_corner_pieces(corners);
		if (n >= 2 * every)   /* (the first that is drawn has none before it to be judged by) */
		{
			wrong += hash != before[n % every];
			uneven += corners[1] == 0 || corners[1] > corners[0] / 16 * 9;
		}
		before[n % every] = hash;
	}
	printf("note the largest piece has %lu of a frame's %lu bytes\n", corners[1], corners[0]);
	TEST_CHECK("pieces", "it goes to the card in two pieces of one size", uneven == 0);
	TEST_CHECK("pieces", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Check how many allocations the driver needs as textures of different
   sizes replace one another in limited memory. With IN_BLOCKS set, many
   textures share a few allocations. Otherwise each needs its own.
   Print a combined hash of the frames so watch_tests.py can compare
   the pictures with and without shared blocks. */
static void blocks_part(int in_blocks)
{
	enum { TEXTURES = 32, FRAMES = 60 };
	unsigned long counts[BLOCK_COUNTS];
	DWORD hash = PORT_HASH32, seed = 20077;
	long before, first, all;
	plain_textures(TEXTURES, 64);
	plain_frame(0, 1);
	before = test_ask("live");
	plain_frame(0, TEXTURES);
	first = test_ask("live") - before;
	for (int n = 0; n < FRAMES; n++)
	{
		for (int k = 0; k < 5; k++)
		{
			D3DLOCKED_RECT r;
			seed = seed * 1103515245u + 12345u;
			int const i = (int)(seed >> 16) % TEXTURES, side = 8 << (seed >> 8) % 6;
			D3DResource_Release(plain[i]);
			plain[i] = D3DDevice_CreateTexture2(side, side, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
			D3DTexture_LockRect(plain[i], 0, &r, NULL, 0);
			for (int at = 0; at < side * side; at++)
				((DWORD *)r.pBits)[at] = 0xff000000u | ((seed >> 4) + (DWORD)at * 0x010203u);
			D3DTexture_UnlockRect(plain[i], 0);
		}
		hash = checksum_step(hash, plain_frame(0, TEXTURES));
	}
	port_vulkan_block_counts(counts);
	all = test_ask("live") - before;
	printf("note %ld pieces for %d textures at once, %ld at the end; %lu blocks asked for, %lu given back, %lu images put into them\n"
		"hash blocks %08lx\n", first, TEXTURES, all, counts[BLOCKS_ALLOCATED], counts[BLOCKS_GIVEN_BACK], counts[IMAGES_PLACED], hash);
	TEST_CHECK("blocks", in_blocks ? "new textures ask the driver for a piece of memory now and then" : "without blocks each has its own",
		in_blocks ? first <= 8 && all <= 16 && counts[IMAGES_PLACED] > 5 * FRAMES / 2 :
			first >= TEXTURES - 1 && counts[IMAGES_PLACED] == 0);
	TEST_CHECK("blocks", "what is let go makes place for what comes",
		port_vulkan_on() && (!in_blocks || counts[BLOCKS_HELD] <= counts[BLOCKS_ALLOCATED]) &&
		counts[BLOCKS_ALLOCATED] - counts[BLOCKS_GIVEN_BACK] == counts[BLOCKS_HELD]);
}

/* Fills plain[] with gray textures. Each texel takes one byte in the game's
   texture and four bytes in the card's image. */
static void gray_textures(int count, int width, int height)
{
	static D3DFORMAT const GRAY8 = (D3DFORMAT)0;
	for (int i = 0; i < count; i++)
	{
		D3DLOCKED_RECT r;
		plain[i] = D3DDevice_CreateTexture2(width, height, 1, 1, 0, GRAY8, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(plain[i], 0, &r, NULL, 0);
		memset(r.pBits, 0x30 + 0x18 * i, width * height);
		D3DTexture_UnlockRect(plain[i], 0);
	}
}

/* Check that the backend frees an empty block before it drops any texture
   the current view uses.
   The texture table holds eight entries. Eight 1 MB textures occupy three
   4 MB blocks. The first block also holds the single texel for a stage
   without a texture. Eight 2 MB textures replace them in the table.
   Each has its own allocation, leaving an empty block available.
   The new target needs 4 MB for its image and 4 MB for its buffer. */
static void emptied_part(void)
{
	enum { TEXTURES = 8, SIDE = 1024 };
	unsigned long counts[BLOCK_COUNTS];
	unsigned long long before[4], after[4];
	gray_textures(TEXTURES, SIDE / 2, SIDE / 2);
	plain_frame(0, TEXTURES);
	for (int i = 0; i < TEXTURES; i++)
		D3DResource_Release(plain[i]);
	gray_textures(TEXTURES, SIDE, SIDE / 2);
	DWORD const hash = plain_frame(0, TEXTURES);
	port_vulkan_block_counts(counts);
	TEST_CHECK("emptied", "one block is left besides the first", counts[BLOCKS_ALLOCATED] == 3 && counts[BLOCKS_HELD] == 2);
	port_vulkan_texture_byte_counts(before);
	new_target(SIDE);
	int const same = plain_frame(0, TEXTURES) == hash;
	port_vulkan_texture_byte_counts(after);
	port_vulkan_block_counts(counts);
	unsigned long const again = (unsigned long)(after[0] - before[0]);
	printf("note %lu blocks left after the new target, %lu of %d textures made again\nhash emptied %08lx\n",
		counts[BLOCKS_HELD], again, TEXTURES, hash);
	TEST_CHECK("emptied", "no texture that a view reads goes while a block lies empty", again == 0 && same && port_vulkan_on());
}

/* Checks whether the card prepares the level's pipelines before drawing.
   With FEW set, address space is scarce and no pipeline should be made ahead.
   Otherwise the card should prepare the whole list. */
static void addresses_part(int few)
{
	level_counts counts;
	load_level(0);
	DWORD const hash = frame(0, 0);
	port_vulkan_level_counts(&counts);
	printf("note %lu shapes on the level's list, %lu made ahead of it\nhash addresses %08lx\n", counts.told, counts.made, hash);
	if (few)
		TEST_CHECK("addresses", "with few addresses left nothing is made that no draw has asked for", counts.told > 0 && counts.made == 0);
	else
		TEST_CHECK("addresses", "with enough of them the whole list is", counts.told > 0 && counts.made == counts.told);
	TEST_CHECK("addresses", "and the backend draws the level", port_vulkan_on());
}

/* Introduce a slow pipeline after 90 frames so watch_tests.py can check the log. */
static void told_part(void)
{
	load_level(0);
	some_frames(0, 0, 1, 0, 90);
	fflush(0);
	printf("note a new material from here on\n");
	fflush(0);
	some_frames(0, 1, 2, 0, 30);
	TEST_CHECK("told", "the backend draws it", port_vulkan_on());
}

/* Checks that a draw is not lost when the image for stages without a texture finds no memory at first.
   The first draws' pipeline is refused, so they leave textures and no image for the empty stages.
   The first draw after them makes that image in the memory that one of those textures gives back. */
static void nothing_part(void)
{
	plain_textures(2, 64);
	test_fail("vkCreateGraphicsPipelines", 1, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	DWORD const want = plain_frame(0, 1);
	plain_frame(1, 2);
	unsigned long const refused = own_made();
	test_later(60);
	D3DDevice_Swap(0);
	test_fail("vkAllocateMemory", 2, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	DWORD const got = plain_frame(0, 1), next = plain_frame(0, 1);
	printf("note %lu pipelines asked for by the first two frames, %lu since; the picture %08lx, %08lx, wanted %08lx\n", refused,
		own_made() - refused, got, next, want);
	TEST_CHECK("nothing", "the backend draws again once the pipeline is there", own_made() > refused && port_vulkan_on());
	TEST_CHECK("nothing", "and the first such draw is not lost", got == want && next == want);
}

/* Check that the backend gives up on a device that hangs while freeing a texture or framebuffer.
   Exhaust the texture slots or switch depth buffers mid-frame to force the wait.
   The watch reports attempts by the drawing thread to create resources or allocate memory on the hung device. */
static void goes_part(int textures)
{
	enum { TEXTURES = 16, IMAGE = 6, TEXTURE = 7 };      /* (the last two: places among the reasons for a wait) */
	static D3DSurface second;
	port_vulkan_waits waits;
	unsigned long losses[LOSS_COUNTS];
	int const why = textures ? TEXTURE : IMAGE;
	int n;
	plain_textures(TEXTURES, 64);
	DWORD const data = target_address(WIDTH, HEIGHT);
	surface_at(&second, data, FORMAT_ONE_LEVEL | (D3DFMT_D24S8 << 8), WIDTH, HEIGHT);
	for (n = 0; n < 60 && port_vulkan_on(); n++)
	{
		if (textures)
			plain_frame(0, TEXTURES);
		else
		{
			for (int i = 0; i < 2; i++)
			{
				D3DDevice_SetRenderTarget(back, i ? &second : depth);
				clear_all(0xff203040);
				material_draw(0, PLAIN_TEXTURE_MATERIAL, 0, 0, 0);
			}
			D3DDevice_Swap(0);
		}
	}
	port_vulkan_loss_counts(losses);
	port_vulkan_waits_of(&waits);
	printf("note it hung in frame %d, after %lu waits for \"%s\"\n", n, waits.drains[why], waits.names[why]);
	TEST_CHECK("goes", "the device hangs in the wait for what is let go, and is given up",
		losses[DEVICES_LOST] == 1 && waits.drains[why] > 0);
}

/* Check that the backend waits for the frame to finish before freeing an
   image even when the card has no memory to submit the wait commands.
   Two targets take turns in the same memory. At the end of each frame
   the first image holds no current data, so it is the first to go when
   a new target needs a slot in the full table. The watch reports any
   image freed before the frame finishes. */
static void refused_part(void)
{
	enum { TARGETS = 40 };       /* more than the table has room for (PORT_VULKAN_IMAGES) */
	DWORD const shared = target_address(64, 64);
	unsigned long losses[LOSS_COUNTS];
	for (int i = 0; i < TARGETS && port_vulkan_on(); i++)
	{
		target_at(shared, 64);
		target_at(shared, 32);
		clear_all(0xff203040);
		D3DDevice_Swap(0);
		test_fail("vkQueueSubmit", REPEATED_FAILURES, VK_ERROR_OUT_OF_DEVICE_MEMORY);
		new_target(64);
		test_fail("vkQueueSubmit", 0, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	}
	port_vulkan_loss_counts(losses);
	TEST_CHECK("refused", "a card without memory for a wait is given up for now", losses[DEVICES_LOST] == 1 && !port_vulkan_on());
}

/* ---- coverage: a depth buffer drawn into as a color target ---- */

enum { COVER_WIDE = 320, COVER_HIGH = 240 };         /* smaller than the picture's own depth buffer */

/* The blue channel of the color target shares the low byte of each depth word with the stencil. */
enum
{
	STENCIL_INITIAL = 7, STENCIL_DRAWN = 0x80, STENCIL_CLEARED = 0x22,
	DRAW_LEFT = 40, DRAW_TOP = 40, DRAW_RIGHT = 200, DRAW_BOTTOM = 200,
	CLEAR_LEFT = 100, CLEAR_TOP = 100, CLEAR_WIDTH = 160, CLEAR_HEIGHT = 60
};

/* a rectangle of the window in one color, the first stage's coordinates in pixels */
static void window_quad(float x0, float y0, float x1, float y1, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		D3DDevice_SetVertexData4f(texture_program[0].from, xs[i], ys[i], 0.0f, 1.0f);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i]);
	}
	D3DDevice_End();
}

static void set_target(D3DSurface *target, D3DSurface *with, DWORD wide, DWORD high)
{
	D3DDevice_SetRenderTarget(target, with);
	set_viewport(0, 0, wide, high);
}

/* Write all channels, or just blue with an always-passing depth test when drawing into the stencil byte. */
static void plain_states(D3DPIXELSHADERDEF *program, bool blue)
{
	enum { WRITE_BLUE = 1 };
	D3DDevice_SetRenderState(D3DRS_ZENABLE, blue);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, blue ? WRITE_BLUE : WRITE_ALL);
	show_register(program, 0, VERTEX_COLOR_REGISTER);
}

/* Fill slot zero, then use it again for the first piece of a draw.
   Refuse the first set in the next part. Each square adds red once. */
static void split_part(void)
{
	enum { SIDE = 8, SQUARES = WIDTH / SIDE, DIFFERENT = 2, QUERIES = 4 };
	D3DPIXELSHADERDEF program;
	UINT pixels = 0;
	unsigned long counts[PORT_VISIBILITY_COUNTS], before[CARRY_COUNTS], after[CARRY_COUNTS];
	clear_all(0xff000000);
	plain_states(&program, false);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	window_quad(0, 0, 4, 4, 0xff000000);
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	clear_all(0xff000000);
	port_vulkan_carry_counts(before);
	test_fail("vkAllocateDescriptorSets", 1, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	begin_pixel_count(g_device);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < SQUARES; i++)
		for (int k = 0; k < 4; k++)
		{
			D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xff300000);
			send_position(D3DVSDE_VERTEX, (float)(SIDE * (i + (k == 1 || k == 2))), k >= 2 ? SIDE : 0);
		}
	D3DDevice_End();
	D3DDevice_EndVisibilityTest(0);
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	HRESULT const result = D3DDevice_GetVisibilityTestResult(0, &pixels, NULL);
	port_visibility_counts(counts);
	port_vulkan_carry_counts(after);
	printf("note %lu queries, %u pixels, first and last %08lx %08lx\n", counts[QUERIES], pixels,
		g_pixels[WIDTH + 1], g_pixels[WIDTH + SQUARES * SIDE - 2]);
	TEST_CHECK("split", "one piece used the card and the rest used software",
		after[CARRY_TURNS] == before[CARRY_TURNS] + 1 && counts[QUERIES] == 1 && port_vulkan_on());
	TEST_CHECK("split", "the visibility test counts each square once",
		result == S_OK && pixels == SQUARES * SIDE * SIDE && !counts[DIFFERENT]);
	int wrong = 0;
	for (int i = 0; i < SQUARES; i++)
		wrong += (g_pixels[WIDTH + SIDE * i + 1] & 0xffffff) != 0x300000;
	TEST_CHECK("split", "each square blends once", !wrong);
}

/* Read the picture's depth buffer as a color texture. It is larger than
   the fog coverage buffers, so the card needs more space in the buffer
   it uses to separate depth and stencil values. */
static void read_large_depth(D3DPIXELSHADERDEF *program)
{
	static D3DTexture words;
	memset(&words, 0, sizeof(words));
	words.Common = TEXTURE_ONE_REFERENCE;
	words.Data = depth->Data;
	words.Format = COLOR_SURFACE;
	words.Size = surface_size_word(WIDTH, HEIGHT);
	set_target(back, NULL, WIDTH, HEIGHT);
	plain_states(program, false);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(program, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, &words);
	window_quad(0, 0, 64, 64, 0xffffffff);
	D3DDevice_SetTexture(0, NULL);
}

/* how many words of a depth buffer are not what the draws and the clear of coverage_part leave there */
static long cover_wrong(D3DSurface *surface)
{
	D3DLOCKED_RECT r;
	long wrong = 0;
	D3DSurface_LockRect(surface, &r, NULL, 0);
	for (int y = 0; y < COVER_HIGH; y++)
		for (int x = 0; x < COVER_WIDE; x++)
		{
			bool const drawn = x >= DRAW_LEFT && x < DRAW_RIGHT && y >= DRAW_TOP && y < DRAW_BOTTOM;
			bool const cleared = x >= CLEAR_LEFT && x < CLEAR_LEFT + CLEAR_WIDTH &&
				y >= CLEAR_TOP && y < CLEAR_TOP + CLEAR_HEIGHT;
			DWORD const stencil = cleared ? STENCIL_CLEARED : drawn ? STENCIL_DRAWN : STENCIL_INITIAL;
			wrong += ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] != (0xffffff00u | stencil);
		}
	D3DSurface_UnlockRect(surface);
	return wrong;
}

/* Count draws the processor handled because the card could not run the pixel stage. */
static unsigned long left_to_processor(unsigned long const counts[PORT_VULKAN_PIXEL_COUNTS])
{
	return counts[PORT_VKP_SHADER] + counts[PORT_VKP_TEXTURE] + counts[PORT_VKP_DEPTH] + counts[PORT_VKP_OTHER];
}

/* Clears a separate depth buffer and draws a square into its stencil bytes
   as the game does for fog coverage. Returns true if exactly one draw runs
   on the expected device. With refused set to NULL, the card must draw.
   Otherwise the card refuses the named call and the processor must draw. */
static bool cover(D3DSurface *picture, D3DSurface *buffer, char const *refused)
{
	D3DPIXELSHADERDEF program;
	D3DSurface target;
	unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
	DWORD const memory = target_address(COVER_WIDE, COVER_HIGH);
	surface_at(buffer, memory, DEPTH_SURFACE, COVER_WIDE, COVER_HIGH);
	surface_at(&target, memory, COLOR_SURFACE, COVER_WIDE, COVER_HIGH);
	set_target(picture, buffer, COVER_WIDE, COVER_HIGH);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, STENCIL_INITIAL);
	set_target(&target, buffer, COVER_WIDE, COVER_HIGH);
	plain_states(&program, true);
	/* (an alpha test that every pixel passes: a pipeline of its own, which is not there yet) */
	bool const pipeline = refused && !strcmp(refused, "vkCreateGraphicsPipelines");
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, pipeline);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
	port_vulkan_pixel_counts(before);
	if (refused)
		test_fail(refused, REPEATED_FAILURES, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	window_quad(DRAW_LEFT, DRAW_TOP, DRAW_RIGHT, DRAW_BOTTOM, 0xff000000u | STENCIL_DRAWN);
	port_calls_finish();
	if (refused)
		test_fail(refused, 0, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	port_vulkan_pixel_counts(after);
	return after[PORT_VKP_DRAWN] - before[PORT_VKP_DRAWN] == (refused ? 0u : 1u) &&
		left_to_processor(after) - left_to_processor(before) == (refused ? 1u : 0u);
}

/* Check which device drew into each stencil and whether every depth and stencil word survives
   readback and a partial clear. Only one draw gets all the calls it needs from the card. */
static void coverage_part(void)
{
	/* Run the successful draw after the failures that need the shared transfer buffer to be absent. */
	static char const *const refused[] = { "vkCreateImage", "vkAllocateMemory", "vkCreateImageView",
		"vkCreateFramebuffer", "vkCreateBuffer", NULL, "vkCreateGraphicsPipelines" };
	enum { BUFFERS = sizeof(refused) / sizeof(refused[0]) };
	D3DPIXELSHADERDEF program;
	D3DSurface picture, buffers[BUFFERS];
	int wrong_device_count = 0, wrong_processor_buffers = 0, wrong_card_buffers = 0;
	DWORD const memory = target_address(COVER_WIDE, COVER_HIGH);
	surface_at(&picture, memory, COLOR_SURFACE, COVER_WIDE, COVER_HIGH);
	clear_all(0xff000000);
	for (int i = 0; i < BUFFERS; i++)
		if (!cover(&picture, &buffers[i], refused[i]))
		{
			wrong_device_count++;
			printf("note %s: not drawn once by the one who should\n", refused[i] ? refused[i] : "nothing refused");
		}
	test_fail("vkAllocateMemory", REPEATED_FAILURES, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	read_large_depth(&program);
	for (int i = 0; i < BUFFERS; i++)
	{
		D3DDevice_SetRenderTarget(&picture, &buffers[i]);
		set_viewport(CLEAR_LEFT, CLEAR_TOP, CLEAR_WIDTH, CLEAR_HEIGHT);
		D3DDevice_Clear(0, NULL, CLEAR_STENCIL, 0, 1.0f, STENCIL_CLEARED);
	}
	port_calls_finish();
	test_fail("vkAllocateMemory", 0, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	D3DDevice_SetRenderTarget(back, depth);
	for (int i = 0; i < BUFFERS; i++)
	{
		long const wrong = cover_wrong(&buffers[i]);
		if (wrong)
		{
			if (refused[i])
				wrong_processor_buffers++;
			else
				wrong_card_buffers++;
			printf("note %s: %ld words of the depth buffer wrong\n", refused[i] ? refused[i] : "nothing refused", wrong);
		}
	}
	TEST_CHECK("coverage", "the processor draws where the card refuses a call, and the card where it refuses none",
		!wrong_device_count);
	TEST_CHECK("coverage", "what the processor drew and the clear after it are whole", !wrong_processor_buffers);
	TEST_CHECK("coverage", "what the card drew comes back without more memory, and the clear after it is whole",
		!wrong_card_buffers && port_vulkan_on());
}

/* Check that shutdown waits for the driver to answer the window's request
   to see whether a memory allocation fits. Slow down the allocation so
   the request is still in progress when shutdown starts. */
static void beside_part(void)
{
	long answers[2];
	plain_textures(1, 64);
	plain_frame(0, 1);
	test_slow("vkAllocateMemory:700");
	if (!test_end_beside(port_vulkan_end, 1))
		return;
	int const fits = port_vulkan_room(PORT_WINDOW_ROOM_FITS, 8);
	test_end_answers(answers);
	printf("note the end took %ld ms\n", answers[0]);
	TEST_CHECK("beside", "the question is answered, and nobody is in the driver when the end goes on", fits == 1 && answers[1] == 0);
	TEST_CHECK("beside", "after the end there is no device to ask", port_vulkan_room(PORT_WINDOW_ROOM_FITS, 8) == 1 && !port_vulkan_on());
}

/* The window of the run "showing". The test is linked so that the device calls these in place of the window's own
   (watch_tests.py) */
static int window_there, end_called, end_while_showing;
static long memory_held;
/* Stay below the shutdown deadline shared by both locks, at least two seconds from the start of the wait. */
static double const END_WITHOUT_A_WAIT = 1.5;
extern "C" int __cdecl __real_port_window_wanted(void);
extern "C" int __cdecl __wrap_port_window_wanted(void)
{
	return window_there || __real_port_window_wanted();
}

/* With end_while_showing set, shut down Vulkan on this thread, as when
   the window's library loses its display. Otherwise start shutdown on
   another thread, wait half a second and count the allocations still held
   before the window returns. */
extern "C" int __cdecl __wrap_port_window_present(void const *, DWORD, DWORD, DWORD, DWORD)
{
	if (end_called)
		return 1;
	char const *mode = getenv("HALO2_PORT_SECOND_THREAD");
	bool const queued = mode && *mode && strcmp(mode, "0");
	TEST_CHECK("showing", "the window received the picture from the expected thread", !!port_calls_away == queued);
	if (end_while_showing)
	{
		double const from = seconds();
		/* The test macros wait for the queue. The window cannot do that
		   here, as the drawing thread waits for this call to return. */
		(port_vulkan_end)();
		double const took = seconds() - from;
		printf("note the end took %.3f s\n", took);
		TEST_CHECK("showing", "an end in the middle of showing a frame does not wait for itself, and the device goes",
			took < END_WITHOUT_A_WAIT && !(port_vulkan_on)() && test_ask("live") == 0);
		printf("done %d\n", test_failures);
		exit(test_failures != 0);
	}
	end_called = test_end_beside(port_vulkan_end, 0);
	usleep(500000);
	memory_held = test_ask("live");
	return 1;
}

/* Shut down the Vulkan backend while the window has a frame.
   With on_this_thread set, the thread showing the frame calls shutdown
   and must not wait for itself. Otherwise another thread calls shutdown
   and the frame's memory must stay allocated until the window returns. */
static void showing_part(bool on_this_thread)
{
	long answers[2];
	end_while_showing = on_this_thread;
	plain_textures(1, 64);
	window_there = 1;
	for (int n = 0; n < 4 && !end_called; n++)
	{
		draw_plain_textures(0, 1);
		D3DDevice_Swap(0);
		port_calls_finish();
	}
	window_there = 0;
	if (on_this_thread)
	{
		TEST_CHECK("showing", "the window should have ended the program", false);
		return;
	}
	if (end_called)
		test_end_answers(answers);
	TEST_CHECK("showing", "a frame's memory stays while the window reads it, though the program ends", memory_held > 0);
	TEST_CHECK("showing", "and goes once the window has it", end_called && test_ask("live") == 0);
}

/* Parse the argument at INDEX. Only a missing argument takes the default, even when the default is nonzero. */
static int number_at(int count, char **words, int index, int fallback = 0)
{
	return count > index ? atoi(words[index]) : fallback;
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	/* level_there writes a two-byte level kind 32 bytes past the tables. */
	base = (DWORD)port_video_alloc(ROOM + 32 + sizeof(WORD), PORT_VIDEO_PAGE);
	if (!strcmp(part, "ahead"))
		ahead_part();
	else if (!strcmp(part, "twice"))
		twice_part();
	else if (!strcmp(part, "small"))
		small_part(count > 2);
	else if (!strcmp(part, "off"))
		off_part(0);
	else if (!strcmp(part, "exit"))
	{
		off_part(1);
		return test_end();
	}
	else if (!strcmp(part, "second"))
		TEST_CHECK("second", "the next card is taken where the first cannot be opened", port_vulkan_on());
	else if (!strcmp(part, "submit"))
		once_part("submit", "vkQueueSubmit", 0);
	else if (!strcmp(part, "image"))
		once_part("image", "vkAllocateMemory", 1);
	else if (!strcmp(part, "again"))
		again_part();
	else if (!strcmp(part, "hang"))
		hang_part(number_at(count, words, 2, 1), number_at(count, words, 3, 1));
	else if (!strcmp(part, "stuck"))
		stuck_part();
	else if (!strcmp(part, "slow"))
		slow_part();
	else if (!strcmp(part, "leave"))
		leave_part();
	else if (!strcmp(part, "asks"))
		asks_part(number_at(count, words, 2), count > 2);
	else if (!strcmp(part, "bound"))
		bound_part();
	else if (!strcmp(part, "between"))
		between_part(number_at(count, words, 2));
	else if (!strcmp(part, "corners"))
		corners_part(number_at(count, words, 2));
	else if (!strcmp(part, "parts"))
		parts_part(number_at(count, words, 2));
	else if (!strcmp(part, "pieces"))
		pieces_part(number_at(count, words, 2, 1));
	else if (!strcmp(part, "many"))
		many_part(number_at(count, words, 2));
	else if (!strcmp(part, "split"))
		split_part();
	else if (!strcmp(part, "blocks"))
		blocks_part(number_at(count, words, 2));
	else if (!strcmp(part, "emptied"))
		emptied_part();
	else if (!strcmp(part, "addresses"))
		addresses_part(count > 2);
	else if (!strcmp(part, "told"))
		told_part();
	else if (!strcmp(part, "nothing"))
		nothing_part();
	else if (!strcmp(part, "goes"))
		goes_part(number_at(count, words, 2));
	else if (!strcmp(part, "showing"))
		showing_part(count > 2);
	else if (!strcmp(part, "refused"))
		refused_part();
	else if (!strcmp(part, "coverage"))
		coverage_part();
	else if (!strcmp(part, "beside"))
		beside_part();
	else
		TEST_CHECK("room", "the program's word names a part", 0);
	level_there(0);
	printf("done %d\n", test_failures);
	port_vulkan_end();
	test_ask("rest");
	return test_failures != 0;
}
