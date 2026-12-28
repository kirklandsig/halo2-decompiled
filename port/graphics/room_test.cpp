/* port/graphics/room_test.cpp tests how the Vulkan backend handles time,
   memory limits, device failures and shutdown during a draw.
   Start with the list below. main selects a test by name and reads its arguments.
   test.py runs the tests under host/vulkan_watch.c. The program can advance
   the clock in host/test_clock.c. levels_test.h supplies the test level,
   its materials and the code that draws it.

     ahead   twelve of a level's materials drawn, eleven minutes of play, then
             eight more: the shapes made ahead of the level are still there
     twice   a shape given back and wanted again while its open one stands in:
             a thread makes it, not the drawing
     small   a few more textures in each frame than the device's own memory
             holds: the frame does not make every one of them again
     off     the backend turned off for good: its threads stop, and what it
             had of the device goes
     exit    the same and the program ends at once: no thread is inside the
             driver then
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
     slow    a driver that draws on the processor was given up, but was only
             slow: the program's end comes after it is done
     leave   the program ends on a thread of its own while a draw's pipeline
             takes such a driver four seconds: it is waited for
     asks    the window's question whether a piece of memory still fits:
             what no draw reads goes before the answer is no
     bound   past a number of megabytes the textures go that no draw reads,
             and those that a view does read all stay
     between a level left for another one and come back to, as the menus are
             after every game: what was made ahead of it is still there, also
             where every pipeline is kept (a room of 0), and with a small room
             no more is kept than the room has place for
     blocks  textures of different sizes come and go. Sharing memory blocks
             reduces allocations and gives the same picture.
     emptied a new target that the card has no room for while a block of its
             memory lies empty: the block goes, and no texture that is read
     addresses  the backend prepares a level's pipelines when it has enough
             address space. With little space left, it waits for draws to ask.
     corners the buffer the corners are written to lies in the card's own
             memory where the processor sees it and there is room, else in
             the host's: the same picture
     parts   a frame with far more triangles than a part of their buffer
             holds: a card is given them bit by bit without waiting for
             all of it at each turn; with one part for both command buffers the game
             does, again and again: the same picture
     many    a frame of more draws than there are uniform slots: the same
             picture, and a card is given it in two pieces
     pieces  a frame whose corners are a little more than a part holds: the
             two pieces are of nearly one size, not a full one and a small rest,
             also where every second frame is left out
     told    a shader the driver takes long for, in the middle of quick
             frames: the log says that this frame was slow, and why
     nothing the image a stage without a texture has finds no room until
             another texture is let go for it, in the middle of a draw: the
             draw is there
     goes    the device hangs in the wait for a texture or a framebuffer
             that is let go in the middle of a frame: nothing more is made
             on it, and no commands are begun
     refused the card has no memory for the commands that wait until an
             image is free: what was given before is waited for all the same
     coverage draws into a depth buffer's stencil bytes while the card refuses
             the image that takes them or another call they need, and no memory
             for more of the buffer that brings them back: the depth buffer's
             words are right
     showing the program ends on a thread of its own while the window reads
             a frame: its pixels stay until the window has them. With one
             more word it ends on the thread that shows the frame: the end
             does not wait for itself
     beside  the program ends on a thread of its own while the window's
             question is with the driver: the device stays until it is
             answered */
#include "levels_test.h"
#include "test_scenes.h"
#include "vulkan_api.h"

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
   for the bitmap whose smaller levels are still loading. */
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

/* Draws frames until each draw has its own pipeline.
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
	enum { FIRST_PART = 12, WHOLE = 20 };    /* (the materials from parts have two ways: left out) */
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
	some_frames(0, FIRST_PART, WHOLE, 0, 1);
	own = own_made() - own;
	printf("note %lu of %d materials first seen then were compiled by the drawing thread\n", own, WHOLE - FIRST_PART);
	TEST_CHECK("ahead", "a material first seen after eleven minutes of a level finds the shape made ahead of it", own == 0);
}

/* Draw with a smaller bitmap again after the device has released its pipeline. */
static void twice_part(void)
{
	enum { M = 2 };                          /* a bitmap of several levels: small at first, and whole */
	unsigned long own, before[PIPELINE_COUNTS], after[PIPELINE_COUNTS];
	level_counts counts;
	load_level(0);
	some_frames(0, M, M + 1, 1, 40);
	settle(0, M, M + 1, 1);
	/* five minutes on its bitmap is whole: another shape, on the same open one at first */
	test_later(300);
	some_frames(0, M, M + 1, 0, 40);
	settle(0, M, M + 1, 0);
	port_vulkan_pipeline_counts(before);
	/* the first shape is now unused for ten minutes, the open one for five */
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

/* a target of SIDE by SIDE pixels in this memory, cleared: its image is asked for.
   The back buffer is set again, the viewport stays the target's */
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
	target_at(port_video_physical(port_video_alloc(side * side * 4, 4096)), side);
}

static void off_part(int exit_at_once)
{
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
	TEST_CHECK("off", "its threads make no more pipelines (but the one each has in hand)", later - at_once <= 8);
	TEST_CHECK("off", "and what it had of the device's memory is given back", test_ask("live") == 0);
}

/* Checks that the backend is on at the end and every later picture is right after CALL fails for lack of memory
   during one frame. The frame in which it fails may be incomplete. */
static void once_part(char const *part, char const *call, int target)
{
	enum { FRAMES = 40, FAILURE_FRAME = 10 };
	DWORD want = 0;
	int wrong = 0, by_backend = 0;
	unsigned long losses[3];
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
		if (n == FAILURE_FRAME || n == FAILURE_FRAME + 2)
			test_later(5);
	}
	port_vulkan_loss_counts(losses);
	printf("note %s refused once in frame %d of %d: %d frames after it drawn by the backend, %d pictures wrong; opened again %lu "
		"times\n", call, FAILURE_FRAME, FRAMES, by_backend, wrong, losses[1]);
	TEST_CHECK(part, "every later picture is right", wrong == 0);
	TEST_CHECK(part, "the backend draws again after one refusal for want of memory", port_vulkan_on() != 0);
}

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

/* the seconds since the start of the first call's second */
static double seconds(void)
{
	/* (the host's structure: 64-bit seconds, then the nanoseconds in 32 bits) */
	static long long first;
	long long now[2];
	port_test_clock(1, now);
	if (!first)
		first = now[0];
	return (double)(now[0] - first) + (double)(long)now[1] / 1e9;
}

/* Checks how long a hung device holds up the game and whether the backend recovers.
   Compare pictures only in frames without a hang. The first frame can hang too.
   TIMES is the expected number of hangs. AGAIN says whether the backend
   should be drawing at the end. */
static void hang_part(int times, int again)
{
	/* ROOM_HANGS in watch_tests.py sets a one-second timeout. Count waits of a tenth of a second
	   and allow for time when the host had no processor available for the test. */
	enum { FRAMES = 60, MIN_WAITS = 5, MAX_WAITS = 11 };
	double const min_elapsed_seconds = 0.9, max_seconds_without_scheduling_delays = 3.5;
	DWORD want = 0;
	unsigned long losses[3], before = 0;
	double longest = 0, longest_held = 0;    /* by the clock, and without what a busy PC took of it */
	long most = 0, least = 1000;             /* the waits of a tenth of a second for a device that hangs */
	int wrong = 0, after = 0, last = -1, frames_without_hang = 0;
	level_there(0);
	for (int n = 0; n < FRAMES; n++)
	{
		long const asked = test_ask("unanswered"), kept = test_kept_waiting();
		double const from = seconds();
		DWORD const hash = frame(0, 0);
		double const took = seconds() - from;
		port_vulkan_loss_counts(losses);
		if (losses[0] != before)
		{
			long const waits = test_ask("unanswered") - asked;
			double const held = took - (test_kept_waiting() - kept) / 1000.0;
			longest = took > longest ? took : longest;
			longest_held = held > longest_held ? held : longest_held;
			most = waits > most ? waits : most;
			least = waits < least ? waits : least;
			last = n;                            /* (the frame it hangs in may be whole or not: the first may be it) */
		}
		else if (frames_without_hang++ == 0)
			want = hash;
		else
			wrong += hash != want;
		before = losses[0];
		/* Count all frames drawn by the backend after the first hang, excluding each hang itself. */
		after += last >= 0 && last < n && port_vulkan_on() != 0;
		usleep(last >= 0 ? 30000 : 0);
	}
	printf("note of %d frames it hung in %lu, for %ld to %ld waits and at most %.1f s, %.1f of them not for want of a processor; "
		"%d others wrong; the backend drew %d after the last; opened again %lu times\n", FRAMES, losses[0], least, most, longest,
		longest_held, wrong, after, losses[1]);
	TEST_CHECK("hang", "a device that never answers holds the game for the seconds asked for, no less and little more",
		longest >= min_elapsed_seconds && least >= MIN_WAITS && most <= MAX_WAITS &&
		longest_held < max_seconds_without_scheduling_delays);
	TEST_CHECK("hang", "every other picture is right", wrong == 0);
	TEST_CHECK("hang", "the backend draws again after the first, and not after the last", again ? port_vulkan_on() && after > 10 :
		!port_vulkan_on());
	TEST_CHECK("hang", "one frame each time, and each device that hung is opened again but the last", losses[0] == (unsigned long)times &&
		losses[1] == (unsigned long)(again ? times : times - 1));
}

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

/* Clear and present one frame, returning the longest time so far.
   Read the clock again when recording a new maximum. */
static double time_clear_and_swap(double longest)
{
	double const from = seconds();
	clear_all(0xff203040);
	D3DDevice_Swap(0);
	if (seconds() - from > longest)
		return seconds() - from;
	return longest;
}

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

/* Present the textures and return the RGB hash of the frame read before the swap. */
static DWORD plain_frame(int from, int to)
{
	draw_plain_textures(from, to);
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	D3DDevice_Swap(0);
	return hash_level_pixels();
}

/* Checks how the device answers the window's requests for memory.
   A card always answers yes because its memory uses none of the program's
   addresses. On the processor, check that unused textures make room,
   recently read textures stay, and a reservation can be released.
   ROOM is the device's capacity in megabytes. */
static void asks_part(int room, int processor)
{
	unsigned long asks[3];
	plain_textures(32, 256);
	DWORD const want = plain_frame(0, 32), few = plain_frame(0, 1);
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
	int const no = port_vulkan_room(PORT_WINDOW_ROOM_FITS, over);
	long const kept = test_ask("mb");
	for (int n = 0; n < 4; n++)
		plain_frame(0, 1);
	int const yes = port_vulkan_room(PORT_WINDOW_ROOM_FITS, over);
	long const after = test_ask("mb");
	port_vulkan_room_asks(asks);
	printf("note %ld of %d MB in use with 32 textures; %u more: %d, %ld in use then; with one texture read since: %d, %ld in use then\n",
		full, room, over, no, kept, yes, after);
	TEST_CHECK("asks", "a piece with no room for it: no, and nothing a view reads has gone", no == 0 && kept == full);
	TEST_CHECK("asks", "what no draw has read lately goes before the answer is no", yes == 1 && after < full);
	TEST_CHECK("asks", "each question counted", asks[0] == 2 && asks[1] == 1 && asks[2] == 1);
	int const held = port_vulkan_room(PORT_WINDOW_ROOM_HOLD, 8);
	long const with = test_ask("mb");
	port_vulkan_room(PORT_WINDOW_ROOM_LET_GO, 8);
	TEST_CHECK("asks", "a piece is held back, and let go", held == 1 && with >= after + 7 && test_ask("mb") <= after + 1);
	TEST_CHECK("asks", "more than there is: no", port_vulkan_room(PORT_WINDOW_ROOM_FITS, room + 1) == 0);
	TEST_CHECK("asks", "the pictures after it are right", plain_frame(0, 1) == few && plain_frame(0, 32) == want && port_vulkan_on());
}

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
	long const all = test_ask("mb");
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
	long const few = test_ask("mb");
	printf("note %ld MB with 32 textures read in every frame, %lu made again in 24 frames, %lu for four new ones after a look away; "
		"%ld MB once few of them are read\n", all, (unsigned long)(last[0] - first[0]), (unsigned long)(round[0] - last[0]), few);
	TEST_CHECK("bound", "a view that reads more than the bound keeps all of it", last[0] == first[0] && wrong == 0);
	TEST_CHECK("bound", "and finds it again after some seconds' look away", round[0] - last[0] == 4);
	TEST_CHECK("bound", "what no draw reads for ten seconds goes past it", few <= all - 16);
}

static void between_part(int room)
{
	unsigned long counts[PIPELINE_COUNTS], handed[2];
	long made[4];
	for (int n = 0; n < 4; n++)
	{
		load_level(n & 1);
		/* (the level's own list is whole and waited for by the first frame) */
		some_frames(n & 1, 0, 1, 0, 40);
		settle(n & 1, 0, 1, 0);
		made[n] = test_ask("asked");
	}
	port_vulkan_pipeline_counts(counts);
	port_vulkan_level_handed(handed);
	DWORD const hash = frame(1, 0);
	printf("note pipelines made after each of four levels, two in turn: %ld %ld %ld %ld; %lu taken by the next level, %lu kept behind it; "
		"%lu there drawn, %lu undrawn\nhash between %08lx\n", made[0], made[1], made[2], made[3], handed[0], handed[1],
		counts[HELD_USED], counts[HELD_UNUSED], hash);
	if (room)
	{
		TEST_CHECK("between", "no more are kept than the room has place for", (int)(counts[HELD_USED] + counts[HELD_UNUSED]) <= room);
		TEST_CHECK("between", "and what there is place for is kept", handed[1] > 0);
	}
	else
		TEST_CHECK("between", "a level come back to finds everything made ahead of it before", made[3] == made[1] && made[2] == made[1]);
}

static void corners_part(int seen)
{
	level_there(0);
	DWORD const first = frame(0, 0);
	int wrong = 0;
	for (int n = 0; n < 6; n++)
		wrong += frame(0, 0) != first;
	printf("note buffers in the card's memory that the processor writes: %ld\nhash corners %08lx\n", test_ask("seen"), first);
	TEST_CHECK("corners", "they lie in the card's memory where it has the room, and nowhere else", test_ask("seen") == seen);
	TEST_CHECK("corners", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Checks whether filling the vertex buffer makes the device wait for all
   submitted work. With PARTS set, each command buffer has its own part
   of the rings and needs no such wait. The pictures must match either way. */
static void parts_part(int parts)
{
	enum { RING = 1 };                       /* its place among the reasons for a wait */
	port_vulkan_waits before, after;
	level_there(0);
	DWORD const first = frame(0, 0);
	int wrong = 0;
	port_vulkan_waits_of(&before);
	for (int n = 0; n < 8; n++)
		wrong += frame(0, 0) != first;
	port_vulkan_waits_of(&after);
	unsigned long const waits = after.drains[RING] - before.drains[RING];
	printf("note waits for everything given, for \"%s\", in eight frames: %lu\nhash parts %08lx\n", after.names[RING], waits, first);
	TEST_CHECK("parts", parts ? "a part that is used up needs no wait for all the card was given" :
		"with one part for both buffers it does", parts ? waits == 0 : waits > 8);
	TEST_CHECK("parts", "every picture is the same", wrong == 0 && port_vulkan_on());
}

/* Draws and presents a frame of small rectangles and returns its RGB hash.
   Each draw has its own constants so the backend cannot join consecutive draws. */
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
			D3DDevice_SetVertexDataColor(9, 0xff000000 | (DWORD)i * 0x010305);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, x + (k == 1 || k == 2 ? 4 / 320.0f : 0.0f),
				y - (k >= 2 ? 4 / 240.0f : 0.0f), 0.5f, 1.0f);
		}
		D3DDevice_End();
	}
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	D3DDevice_Swap(0);
	return hash_level_pixels();
}

/* Checks what happens when a frame needs more slots for draw constants
   than one part of the ring holds. With PARTS set, each command buffer
   has its own part and the frame goes to the card in two pieces.
   With one shared part, the device waits. The pictures must match. */
static void many_part(int parts)
{
	enum { DRAWS = 6000, FRAMES = 4, TURNS = 6 };   /* (TURNS: its place among the counts) */
	unsigned long before[7], after[7];
	DWORD const first = many_frame(DRAWS);
	int wrong = 0;
	port_vulkan_carry_counts(before);
	for (int n = 0; n < FRAMES; n++)
		wrong += many_frame(DRAWS) != first;
	port_vulkan_carry_counts(after);
	printf("note a part of a ring used up %lu times in %d frames\nhash many %08lx\n", after[TURNS] - before[TURNS], FRAMES, first);
	TEST_CHECK("many", parts ? "each frame goes to the card in two pieces" : "with one part for both buffers it is waited for",
		after[TURNS] - before[TURNS] == (parts ? FRAMES : 0u));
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

/* textures of many sizes that come and go, with room for some of them: each
   frame's picture, and how many pieces of memory the driver was asked for
   (IN_BLOCKS: few, else one a texture and more) */
static void blocks_part(int in_blocks)
{
	enum { TEXTURES = 32, FRAMES = 60 };
	unsigned long counts[4];
	DWORD hash = 2166136261u, seed = 20077;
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
		hash = (hash ^ plain_frame(0, TEXTURES)) * 16777619u;
	}
	port_vulkan_block_counts(counts);
	all = test_ask("live") - before;
	printf("note %ld pieces for %d textures at once, %ld at the end; %lu blocks asked for, %lu given back, %lu images put into them\n"
		"hash blocks %08lx\n", first, TEXTURES, all, counts[0], counts[1], counts[2], hash);
	TEST_CHECK("blocks", in_blocks ? "new textures ask the driver for a piece of memory now and then" : "without blocks each has its own",
		in_blocks ? first <= 8 && all <= 16 && counts[2] > 5 * FRAMES / 2 : first >= TEXTURES - 1 && counts[2] == 0);
	TEST_CHECK("blocks", "what is let go makes place for what comes", port_vulkan_on() && (!in_blocks || counts[3] <= counts[0]) &&
		counts[0] - counts[1] == counts[3]);
}

/* Fills plain[] with gray textures. Each texel takes one byte in the game's
   texture and four bytes in the card's image. */
static void grey_textures(int count, int width, int height)
{
	for (int i = 0; i < count; i++)
	{
		D3DLOCKED_RECT r;
		plain[i] = D3DDevice_CreateTexture2(width, height, 1, 1, 0, (D3DFORMAT)0, D3DRTYPE_TEXTURE);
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
	unsigned long counts[4];
	unsigned long long before[4], after[4];
	grey_textures(TEXTURES, SIDE / 2, SIDE / 2);
	plain_frame(0, TEXTURES);
	for (int i = 0; i < TEXTURES; i++)
		D3DResource_Release(plain[i]);
	grey_textures(TEXTURES, SIDE, SIDE / 2);
	DWORD const hash = plain_frame(0, TEXTURES);
	port_vulkan_block_counts(counts);
	TEST_CHECK("emptied", "one block is left besides the first", counts[0] == 3 && counts[3] == 2);
	port_vulkan_texture_byte_counts(before);
	new_target(SIDE);
	int const same = plain_frame(0, TEXTURES) == hash;
	port_vulkan_texture_byte_counts(after);
	port_vulkan_block_counts(counts);
	unsigned long const again = (unsigned long)(after[0] - before[0]);
	printf("note %lu blocks left after the new target, %lu of %d textures made again\nhash emptied %08lx\n", counts[3], again, TEXTURES,
		hash);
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

/* the first draws' pipeline is refused, so that they leave textures and no
   image for the empty stages. That is made at the first draw after them, in
   the memory that one of those textures gives back */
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

/* the device hangs in the wait for something that is let go in the middle of
   a frame: a texture, where there is no room for all that the frame reads, or
   a framebuffer, as a target is drawn with one depth buffer and then with
   another. The watch reports what is asked of the device after that */
static void goes_part(int textures)
{
	enum { TEXTURES = 16, IMAGE = 6, TEXTURE = 7 };      /* (the last two: places among the reasons for a wait) */
	static D3DSurface second;
	port_vulkan_waits waits;
	unsigned long losses[3];
	int const why = textures ? TEXTURE : IMAGE;
	int n;
	plain_textures(TEXTURES, 64);
	DWORD const data = port_video_physical(port_video_alloc(WIDTH * HEIGHT * sizeof(DWORD), 4096));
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
	TEST_CHECK("goes", "the device hangs in the wait for what is let go, and is given up", losses[0] == 1 && waits.drains[why] > 0);
}

/* Two targets take turns in the same memory in each frame, so the image of the first holds nothing at the frame's end.
   It is the first to go for a new target once the table of images is full, and the card has no memory for the commands
   that wait for the frame. The watch reports an image let go before the frame is done */
static void refused_part(void)
{
	enum { TARGETS = 40 };       /* more than the table has room for (PORT_VULKAN_IMAGES) */
	DWORD const shared = port_video_physical(port_video_alloc(64 * 64 * 4, 4096));
	unsigned long losses[3];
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
	TEST_CHECK("refused", "a card without memory for a wait is given up for now", losses[0] == 1 && !port_vulkan_on());
}

/* ---- coverage: a depth buffer drawn into as a color target ---- */

enum { COVER_WIDE = 320, COVER_HIGH = 240 };         /* smaller than the picture's own depth buffer */

/* a rectangle of the window in one color, the first stage's coordinates in pixels */
static void window_quad(float x0, float y0, float x1, float y1, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(2, xs[i], ys[i], 0.0f, 1.0f);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i]);
	}
	D3DDevice_End();
}

static void set_target(D3DSurface *target, D3DSurface *with, DWORD wide, DWORD high)
{
	D3DDevice_SetRenderTarget(target, with);
	set_viewport(0, 0, wide, high);
}

/* the states of a plain draw: every channel, or BLUE alone with this depth buffer's test, which every pixel passes */
static void plain_states(D3DPIXELSHADERDEF *program, bool blue)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, blue);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, blue ? 0x1 : WRITE_ALL);
	show_register(program, 0, VERTEX_COLOR_REGISTER);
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
			bool const drawn = x >= 40 && x < 200 && y >= 40 && y < 200;
			bool const cleared = x >= 100 && x < 260 && y >= 100 && y < 160;
			wrong += ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] != (0xffffff00u | (cleared ? 0x22 : drawn ? 0x80 : 7));
		}
	D3DSurface_UnlockRect(surface);
	return wrong;
}

/* the draws of the pixel stage that the processor made for the card */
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
	DWORD const memory = port_video_physical(port_video_alloc(COVER_WIDE * COVER_HIGH * 4, 4096));
	surface_at(buffer, memory, DEPTH_SURFACE, COVER_WIDE, COVER_HIGH);
	surface_at(&target, memory, COLOR_SURFACE, COVER_WIDE, COVER_HIGH);
	set_target(picture, buffer, COVER_WIDE, COVER_HIGH);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 7);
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
	window_quad(40, 40, 200, 200, 0xff000080);
	port_calls_finish();
	if (refused)
		test_fail(refused, 0, VK_ERROR_OUT_OF_DEVICE_MEMORY);
	port_vulkan_pixel_counts(after);
	return after[PORT_VKP_DRAWN] - before[PORT_VKP_DRAWN] == (refused ? 0u : 1u) &&
		left_to_processor(after) - left_to_processor(before) == (refused ? 1u : 0u);
}

/* The game's fog coverage goes into depth buffers of their own. For each but one the card refuses a call that the draw
   needs. Then, with no memory left on the card, the stencils go back and some of each are cleared */
static void coverage_part(void)
{
	/* (the one that nothing is refused for comes after those that want the buffer both images' bytes go through) */
	static char const *const refused[] = { "vkCreateImage", "vkAllocateMemory", "vkCreateImageView",
		"vkCreateFramebuffer", "vkCreateBuffer", NULL, "vkCreateGraphicsPipelines" };
	enum { BUFFERS = sizeof(refused) / sizeof(refused[0]) };
	D3DPIXELSHADERDEF program;
	D3DSurface picture, buffers[BUFFERS];
	int wrong_device_count = 0, wrong_processor_buffers = 0, wrong_card_buffers = 0;
	DWORD const memory = port_video_physical(port_video_alloc(COVER_WIDE * COVER_HIGH * 4, 4096));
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
		set_viewport(100, 100, 160, 60);
		D3DDevice_Clear(0, NULL, CLEAR_STENCIL, 0, 1.0f, 0x22);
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

/* the window's question while the program ends: the driver takes long for it */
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
static double end_took;
/* An end that waits for a lock of its own thread takes longer than so many seconds: port_vulkan_stop gives a lock two at least. */
static double const END_WITHOUT_A_WAIT = 1.5;
extern "C" int __cdecl __real_port_window_wanted(void);
extern "C" int __cdecl __wrap_port_window_wanted(void)
{
	return window_there || __real_port_window_wanted();
}

/* Simulates a window that takes half a second to read the first frame.
   Start shutdown on another thread and count the allocations still held
   before the window returns. With end_while_showing set, end the program on this
   thread instead, as the window's library does when its display is gone. */
extern "C" int __cdecl __wrap_port_window_present(void const *, DWORD, DWORD, DWORD, DWORD)
{
	if (end_called)
		return 1;
	if (end_while_showing)
	{
		double const from = seconds();
		end_called = 1;
		port_vulkan_end();
		end_took = seconds() - from;
	}
	else
	{
		end_called = test_end_beside(port_vulkan_end, 0);
		usleep(500000);
		memory_held = test_ask("live");
	}
	return 1;
}

/* Ends the program while the window has a frame: on a thread of its own or, with on_this_thread, on the one that shows it. */
static void showing_part(int on_this_thread)
{
	long answers[2];
	end_while_showing = on_this_thread;
	plain_textures(1, 64);
	window_there = 1;
	for (int n = 0; n < 4 && !end_called; n++)
		plain_frame(0, 1);
	window_there = 0;
	if (on_this_thread)
	{
		printf("note the end took %.1f s\n", end_took);
		TEST_CHECK("showing", "an end in the middle of showing a frame does not wait for itself, and the device goes",
			end_called && end_took < END_WITHOUT_A_WAIT && !port_vulkan_on() && test_ask("live") == 0);
		return;
	}
	if (end_called)
		test_end_answers(answers);
	TEST_CHECK("showing", "a frame's memory stays while the window reads it, though the program ends", memory_held > 0);
	TEST_CHECK("showing", "and goes once the window has it", end_called && test_ask("live") == 0);
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	base = (DWORD)port_video_alloc(ROOM + 32, 4096);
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
		hang_part(count > 2 ? atoi(words[2]) : 1, count > 3 ? atoi(words[3]) : 1);
	else if (!strcmp(part, "stuck"))
		stuck_part();
	else if (!strcmp(part, "slow"))
		slow_part();
	else if (!strcmp(part, "leave"))
		leave_part();
	else if (!strcmp(part, "asks"))
		asks_part(count > 2 ? atoi(words[2]) : 0, count > 2);
	else if (!strcmp(part, "bound"))
		bound_part();
	else if (!strcmp(part, "between"))
		between_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "corners"))
		corners_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "parts"))
		parts_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "pieces"))
		pieces_part(count > 2 ? atoi(words[2]) : 1);
	else if (!strcmp(part, "many"))
		many_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "blocks"))
		blocks_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "emptied"))
		emptied_part();
	else if (!strcmp(part, "addresses"))
		addresses_part(count > 2);
	else if (!strcmp(part, "told"))
		told_part();
	else if (!strcmp(part, "nothing"))
		nothing_part();
	else if (!strcmp(part, "goes"))
		goes_part(count > 2 ? atoi(words[2]) : 0);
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
