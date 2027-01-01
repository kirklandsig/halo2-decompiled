/* port/graphics/frames_test.cpp checks what a skipped frame still draws and how visibility tests
   answer with and without a wait (graphics_frames.c and graphics_visibility.c).
   Start at main. It selects the frame file and window tests when HALO2_PORT_DRAW_FRAMES
   is set. Otherwise it runs the eleven groups of checks below.

   watch_tests.py sets HALO2_PORT_DRAW_FRAMES for the frame file and window tests.
   With 5, each frame has one color. Before drawing a numbered frame, check
   that the front buffer holds the last drawn frame. With 7 (HEAVY_EVERY),
   blended quads keep the host busy while six skipped frames pass. The file
   must still get drawn frames. Both runs print checksums for the runner.

   With HALO2_PORT_DRAW_FRAMES unset, the tests cover the list below. main runs
   them in this order: one_in_four (1), kept_from_frames_left_out (2 and 3),
   target_in_rows (8), given_at_its_own_present (9), swizzled_in_a_row (10),
   by_the_clock (4), neither_setting (5), visibility_reads (6), water_test (11)
   and waits_of_the_reads (7).

   1  one frame in N (N even: N + 1 apart): the drawn frames hold their
      own pixels, the others fail to match their own color, the front buffer
      holds the last drawn frame whenever one is drawn, and a visibility
      test of a frame left out answers the last drawn frame's count
   2  a texture drawn into in a frame left out has its pixels
   3  a vertex program that writes a constant runs in a frame left out,
      for vertices given one by one and for a draw from a stream
   4  one frame every so many seconds, an odd number of presents apart
   5  an empty or invalid setting, or 1, draws every frame
   6  a visibility test's result read at once: with the wait its own
      count; without it the last one known, and its own a little later,
      also where its index has gone to a later test
   7  a read one or two frames later gets its own count without waiting
      for all host commands. A finished count is available while the host
      draws the next frame. Each test also gets its own count when there
      are more tests than places in the query pool
   8  a target in rows, not one of the frame's own: made in a
      frame left out while neither of the last two drawn frames drew into
      it, passed over when one did; and made by the first of
      several frames in a row that ask for it alone
   9  with the drawing backend, what a frame left out draws goes
      to the host device at its own present
   10 a swizzled target requested in consecutive skipped frames is updated
      in the first 32 and again after two frames without a request
   11 for a frame left out or a pending test read without a wait,
      flares use the last known count. Water uses it too, but takes
      1 in place of 0 */

#include "test_scenes.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

enum { WIDTH = 640, HEIGHT = 480, SLOT = 5, HEAVY_EVERY = 7 };

/* Select the built-in program and set the window and quad constants that it reads. */
static void begin_game_program(void)
{
	load_and_select_program(game_program);
	set_window_registers(WIDTH, HEIGHT);
}

/* Loads a vertex program that writes or reads constant 20 so the test can
   check whether a value survives a skipped frame.
   With writes set, the program copies v9 to constant 20 and uses v9 as the color.
   Otherwise it copies v9 to temporary 2 and uses constant 20 as the color.
   The program has five instructions. The last four set the color and position
   as in outside_test.cpp. */
static void use_own_program(bool writes)
{
	enum { SAVED_COLOR_INDEX = 20 };
	static DWORD own[1 + 4 * 5];
	DWORD *words = own + 1;
	own[0] = 5u << 16;
	words[0] = 0;
	words[1] = (1u << 21) | (TEST_COLOR_INPUT << 9) | SELECT_XYZW;
	words[2] = 2u << 26;
	words[3] = writes ? (WRITE_XYZW << 12) | (SAVED_COLOR_INDEX << 3) : (WRITE_XYZW << 24) | (2u << 20);
	words += 4;
	if (writes)
		own_program_tail(words);
	else
	{
		/* Read the saved color from the constant instead of the vertex input. */
		words[0] = 0;
		words[1] = (1u << 21) | (SAVED_COLOR_INDEX << 13) | SELECT_XYZW;
		words[2] = 3u << 26;
		words[3] = (WRITE_XYZW << 12) | (1u << 11) | (3u << 3);
		own_program_end(words + 4);
	}
	load_and_select_program(own);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
}

static void quad(float x0, float y0, float x1, float y1, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i]);
	}
	D3DDevice_End();
}

/* the same quad read from a stream, as draw_test.cpp's seventh frame
   gives one: four floats of place and a color word a vertex */
static void stream_quad(float x0, float y0, float x1, float y1, DWORD color)
{
	struct stream_vertex { float place[4]; DWORD color; };
	static stream_vertex *vertices;
	static D3DResource header;
	static port_attribute_entry table[PORT_VERTEX_REGISTERS];
	static DWORD streams[1][PORT_STREAM_WORDS];
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	if (!vertices)
		vertices = (stream_vertex *)port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	for (int i = 0; i < 4; i++)
	{
		window_position(xs[i], ys[i], vertices[i].place);
		vertices[i].color = color;
	}
	header.Common = 1;
	header.Data = (DWORD)port_video_physical(vertices);
	header.Lock = 0;
	for (int i = 0; i < PORT_VERTEX_REGISTERS; i++)
		table[i].format = ATTRIBUTE_EMPTY;
	table[0].format = ATTRIBUTE_FLOAT4;
	table[TEST_COLOR_INPUT].format = ATTRIBUTE_PACKED_COLOR;
	table[TEST_COLOR_INPUT].offset = offsetof(stream_vertex, color);
	streams[0][PORT_STREAM_BUFFER] = (DWORD)&header;
	streams[0][PORT_STREAM_STRIDE] = sizeof(stream_vertex);
	streams[0][PORT_STREAM_OFFSET] = 0;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)table, 1, (D3DSTREAM_INPUT *)streams);
	D3DDevice_SetIndices(NULL, 0);
	D3DDevice_DrawVertices(D3DPT_QUADLIST, 0, 4);
}

/* frames presented (and the frame the test is in: one more) */
static DWORD presented;

static DWORD color_of(DWORD frame)
{
	return 0xff000000u | (frame * 0x050b17u & 0xffffffu);
}

static UINT pixels_of(DWORD frame)
{
	return (frame % 40 + 1) * 10;
}

static void begin_frame(void)
{
	static D3DSurface *back, *depth;
	if (!back)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_GetDepthStencilSurface(&depth);
	}
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff800000u, 1.0f, 0);
	quad(0, 0, WIDTH, HEIGHT, color_of(presented + 1));
}

static void present(void)
{
	D3DDevice_Swap(0);
	presented++;
}

/* Runs a visibility test over a rectangle with color writes off and returns whether it ends with S_OK.
   pixels is the rectangle's area. It must be a multiple of 10, as the rectangle is 10 pixels high.
   With marks set, it replaces the stencil as the water test does. */
static bool visibility(DWORD index, UINT pixels, bool marks = false)
{
	bool ended;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	if (marks)
	{
		/* water_draw_visibility_quad's, the water's */
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
	}
	begin_pixel_count(D3D__pDevice);
	quad(0, 0, (float)(pixels / 10), 10, 0xffffffff);
	ended = D3DDevice_EndVisibilityTest(index) == S_OK;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	if (marks)
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	return ended;
}

/* Returns the pixel count that a read of the visibility test gives. Two values stand for a fault:
   0xfffffffe where the call fails, 0xffffffff where it succeeds but writes no count. */
static UINT answer(DWORD index)
{
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
	return D3DDevice_GetVisibilityTestResult(index, &pixels, &timestamp) == S_OK ? pixels : 0xfffffffeu;
}

/* Each visibility slot cycles through three indices so a read can lag by two frames. */
static DWORD visibility_index(DWORD slot, DWORD frame)
{
	return slot * 3 + frame % 3;
}

/* Returns the common color of two pixels, or 0x00bad000 if they differ.
   Use 0 for the back buffer and -1 for the front buffer.
   The lock first finishes every draw into that buffer. Some callers need only that.
   A quad that fills the frame gives both pixels the same color. */
static DWORD shown(int which)
{
	D3DSurface *surface = NULL;
	D3DLOCKED_RECT locked;
	DWORD a, b;
	D3DDevice_GetBackBuffer(which, D3DBACKBUFFER_TYPE_MONO, &surface);
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	a = ((DWORD const *)((BYTE const *)locked.pBits + 470 * locked.Pitch))[631];
	b = ((DWORD const *)((BYTE const *)locked.pBits + 240 * locked.Pitch))[320];
	D3DSurface_UnlockRect(surface);
	D3DResource_Release(surface);
	return a == b ? a : 0x00bad000u;
}

static port_frames_counts counts(void)
{
	port_frames_counts c;
	port_frames_counts_of(&c);
	return c;
}

static void blended(bool on)
{
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, on);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
}

/* Checksum a solid frame in frame file order, least significant byte of each pixel first. */
static DWORD solid_frame_checksum(DWORD color)
{
	DWORD sum = PORT_HASH32;
	for (int p = 0; p < WIDTH * HEIGHT; p++)
		for (int k = 0; k < 4; k++)
			sum = checksum_step(sum, (color >> (8 * k)) & 0xff);
	return sum;
}

/* Keep the host busy with count full-screen quads. They are translucent where blending is on. */
static void draw_busy_quads(int count)
{
	for (int q = 0; q < count; q++)
		quad(0, 0, WIDTH, HEIGHT, 0x60123456u + q);
}

/* Checks that the frame file count reaches at least three when the host falls behind.
   Blended quads keep the host busy while frames are skipped. An opaque quad on top
   gives each drawn frame a known checksum. */
static int heavy_frames(void)
{
	unsigned long written[PORT_BACKEND_COUNTS];
	int const frames = 6 * HEAVY_EVERY + 1;
	for (int i = 0; i < frames; i++)
	{
		blended(true);
		/* Only drawn frames get this load. */
		if (!port_frame_left_out)
			draw_busy_quads(200);
		blended(false);
		quad(0, 0, WIDTH, HEIGHT, color_of(presented + 1));
		present();
	}
	port_backend_counts(written);
	for (int i = 1; i <= frames; i += HEAVY_EVERY)
		printf("frame %d %d %d %08lx\n", i, WIDTH, HEIGHT, (unsigned long)solid_frame_checksum(color_of((DWORD)i)));
	printf("frame files %lu\n", written[5]);
	/* The first frame is written at once. Allow the writer to miss frames while busy,
	   but require at least two more frames to reach the file count. */
	TEST_CHECK("frames", "with the host far behind the frame file still gets the drawn frames", written[5] >= 3);
	printf("done %d failures\n", test_failures);
	return test_end();
}

/* Present 23 frames and print the expected checksum of each one.
   watch_tests.py asks for one frame in five. Before drawing a numbered frame,
   check that the front buffer holds the last drawn frame. Report the counts
   of drawn and skipped frames, including frame 24, and check that more frames are skipped than drawn. */
static int plain_frames(void)
{
	char const *number = getenv("HALO2_PORT_FRAME_NUMBER");
	DWORD const numbered = number ? (DWORD)atoi(number) : 0;
	DWORD newest = 0;
	for (int i = 0; i < 23; i++)
	{
		DWORD const sum = solid_frame_checksum(color_of(presented + 1));
		if (presented + 1 == numbered)
			TEST_CHECK("frames", "in the numbered frame the front buffer holds the last drawn one", !port_frame_left_out &&
				shown(-1) == color_of(newest));
		if (!port_frame_left_out)
			newest = presented + 1;
		begin_frame();
		present();
		printf("frame %lu %d %d %08lx\n", (unsigned long)presented, WIDTH, HEIGHT, (unsigned long)sum);
		usleep(10000);
	}
	port_frames_counts c = counts();
	printf("frames drawn %lu left out %lu\n", c.drawn, c.left_out);
	TEST_CHECK("frames", "in the plain run some frames are drawn and more are left out", c.drawn >= 3 && c.left_out > c.drawn);
	printf("done %d failures\n", test_failures);
	return test_end();
}

/* Visibility slots of their own: WAIT_SLOT for waits_of_the_reads and finished_count_read_at_once, WATER for the
   water's test and FLARE for a flare's. */
enum { WAIT_SLOT = SLOT + 20, WATER = SLOT + 40, FLARE = SLOT + 41 };

enum { NO_ALTERNATIVE = -1 };

/* Retry a visibility read until the expected count or the alternative one arrives. Return the last result on timeout.
   The caller supplies the initial read because it can come from another index in the slot. */
static UINT wait_for_count(DWORD index, UINT got, UINT expected, int alternative = NO_ALTERNATIVE, int retries = 1000)
{
	for (int k = 0; k < retries && got != expected && (alternative == NO_ALTERNATIVE || got != (UINT)alternative); k++)
	{
		usleep(5000);
		got = answer(index);
	}
	return got;
}

/* Checks the frame buffers and visibility counts when drawing one frame in four is requested.
   The buffers swap at every present, so graphics_frames.c rounds the interval up to five
   to keep the last drawn frame in front when the next one is drawn. */
static void one_in_four(void)
{
	bool drawn_pixels_correct = true, skipped_pixels_absent = true, front_correct = true;
	bool counts_correct = true, all_tests_ended = true;
	DWORD newest = presented + 1, first = newest;
	port_frames_counts before = counts();
	port_frames_choose("4", -1);
	for (int i = 0; i < 24; i++)
	{
		DWORD const frame = presented + 1;
		DWORD const index = visibility_index(SLOT, frame);
		bool const drawn = (frame - first) % 5 == 0;
		begin_frame();
		if (drawn)
		{
			/* the memory shown is the last drawn frame's */
			front_correct = front_correct && (frame == first || shown(-1) == color_of(newest));
			newest = frame;
		}
		all_tests_ended = all_tests_ended && visibility(index, pixels_of(frame));
		drawn_pixels_correct = drawn_pixels_correct && (!drawn || shown(0) == color_of(frame));
		skipped_pixels_absent = skipped_pixels_absent && (drawn || shown(0) != color_of(frame));
		present();
		/* a drawn frame's count comes once its draws are finished; from
		   then on it is what each frame left out answers */
		UINT got = answer(index);
		if (drawn)
			got = wait_for_count(index, got, pixels_of(frame), NO_ALTERNATIVE, 2000);
		if (got != pixels_of(newest))
		{
			printf("frame %lu: %u pixels, not %u\n", (unsigned long)(frame - first), got, pixels_of(newest));
			counts_correct = false;
		}
	}
	port_frames_counts after = counts();
	TEST_CHECK("frames", "one in four: every fifth frame is drawn and holds its own pixels", drawn_pixels_correct);
	TEST_CHECK("frames", "a frame left out leaves the back buffer as it was", skipped_pixels_absent);
	TEST_CHECK("frames", "when a frame is drawn the front buffer holds the last drawn frame", front_correct);
	TEST_CHECK("frames", "each visibility test ends with S_OK, and one of a frame left out answers the last drawn "
		"frame's count", all_tests_ended && counts_correct);
	/* of the 24 frames 5 are drawn (the first was counted before) and
	   19 left out; the 25th, begun by the last present, is one more */
	TEST_CHECK("frames", "the frames left out are counted, with their 19 clears and 38 draws",
		after.left_out - before.left_out == 20 && after.drawn - before.drawn == 4 &&
		after.clears - before.clears == 19 && after.draws - before.draws == 38);
}

/* a constant that a vertex program writes in a frame left out is there in the next drawn one: by a draw from the
   registers, and by one from a stream */
static void constants_written(void)
{
	port_frames_counts before;
	for (int stream = 0; stream < 2; stream++)
	{
		DWORD const color = stream ? 0xffcc6633u : 0xff3366ccu;
		begin_frame();   /* left out: the constant written there */
		use_own_program(true);
		(stream ? stream_quad : quad)(10, 10, 20, 20, color);
		begin_game_program();
		present();
		before = counts();
		while (counts().drawn == before.drawn)
		{
			begin_frame();
			present();
		}
		/* drawn: the color is the constant */
		begin_frame();
		use_own_program(false);
		quad(0, 0, WIDTH, HEIGHT, 0xffffffff);
		DWORD const got = shown(0);
		TEST_CHECK("frames", stream ? "and one written by a draw from a stream" :
			"a constant a vertex program writes in a frame left out is there in the next drawn one", got == color);
		if (got != color)
			printf("the constant's color: %08lx\n", (unsigned long)got);
		begin_game_program();
		present();
	}
}

struct small_target
{
	D3DTexture *texture;
	D3DSurface *level;
};

/* Make a texture and its level-zero surface so a test can draw into it and read back the texels. */
static small_target create_small_target(D3DFORMAT format)
{
	small_target target;
	target.texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, format, D3DRTYPE_TEXTURE);
	target.level = D3DTexture_GetSurfaceLevel2(target.texture, 0);
	return target;
}

/* Release the surface before its texture. */
static void release_small_target(small_target const &target)
{
	D3DResource_Release(target.level);
	D3DResource_Release(target.texture);
}

/* Select the target and clear its full viewport. */
static inline __attribute__((always_inline)) void clear_small_target(small_target const &target, DWORD color)
{
	D3DDevice_SetRenderTarget(target.level, NULL);
	set_viewport(0, 0, 64, 64);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, color, 1.0f, 0);
}

/* Leave the clear color on the right and draw over the left half. */
static inline __attribute__((always_inline)) void draw_target_halves(small_target const &target, DWORD left, DWORD right)
{
	clear_small_target(target, right);
	quad(0, 0, 32, 64, left);
}

/* Checks that a swizzled texture drawn into and a constant written in a frame left out are there afterwards. */
static void kept_from_frames_left_out(void)
{
	small_target target = create_small_target(D3DFMT_A8R8G8B8);
	D3DLOCKED_RECT locked;
	bool kept = true;
	port_frames_choose("9", -1);
	begin_frame();
	present();
	port_frames_counts before = counts();
	begin_frame();   /* left out */
	draw_target_halves(target, 0xff445566, 0xff112233);
	D3DTexture_LockRect(target.texture, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 64; y++)
		for (DWORD x = 0; x < 64; x++)
		{
			DWORD const at = swizzled(x, y, 64, 64);
			kept = kept && ((DWORD const *)locked.pBits)[at] == (x < 32 ? 0xff445566u : 0xff112233u);
		}
	D3DTexture_UnlockRect(target.texture, 0);
	present();
	port_frames_counts after = counts();
	TEST_CHECK("frames", "a swizzled texture cleared and drawn into in a frame left out has its pixels", kept &&
		after.kept - before.kept == 2 && after.left_out - before.left_out == 1);
	constants_written();
	release_small_target(target);
}

/* Checks which of the frames left out draw into a target in rows that is neither the back nor the front buffer. */
static void target_in_rows(void)
{
	small_target target = create_small_target(LINEAR_ARGB);
	/* Each character is a frame, starting with a drawn one. '-' leaves the target alone.
	   'm' requests a clear and a draw that take effect. 'p' requests both but expects neither.
	   A skipped frame updates the target only if neither of the last two drawn frames drew
	   into it and neither of the previous two frames requested it.
	   made counts the clears and draws kept in skipped frames. */
	static struct { char const *every, *steps; DWORD made; } const lists[2] = {
		{ "3", "-mpmp--p--m--", 4 },      /* (i3 is a drawn frame; a clear and a draw each) */
		{ "11", "-------mppp-p--mp", 4 },   /* (i0 and i11 are drawn) */
	};
	for (int list = 0; list < 2; list++)
	{
		char const *const steps = lists[list].steps;
		bool right = true;
		DWORD shows = 0;
		port_frames_choose(lists[list].every, -1);
		port_frames_counts before = counts();
		for (DWORD i = 0; steps[i]; i++)
		{
			D3DLOCKED_RECT locked;
			begin_frame();
			if (steps[i] != '-')
			{
				DWORD const color = 0xff102030u + i * 0x030201u;
				draw_target_halves(target, color, color + 0x505050u);
				if (steps[i] == 'm')
					shows = color;
			}
			if (shows)
			{
				D3DTexture_LockRect(target.texture, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 64; y++)
					for (DWORD x = 0; x < 64; x++)
						right = right && ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x] ==
							(x < 32 ? shows : shows + 0x505050u);
				D3DTexture_UnlockRect(target.texture, 0);
			}
			present();
		}
		port_frames_counts after = counts();
		printf("frames: list %d: kept %lu\n", list, after.kept - before.kept);
		TEST_CHECK("frames", list ? "of several frames left out in a row that draw into a target the first alone makes "
			"it, and again after two that did not" : "a target drawn into in a frame left out has its pixels when neither "
			"of the last two drawn frames drew into it, and is passed over when one did",
			right && after.kept - before.kept == lists[list].made);
	}
	release_small_target(target);
}

/* a swizzled target drawn into in every frame left out: on Vulkan each goes to the host device at its own
   present, not at the next drawn frame's */
static void given_at_its_own_present(void)
{
	small_target target = create_small_target(D3DFMT_A8R8G8B8);
	unsigned long given;
	port_frames_choose("9", -1);
	begin_frame();
	present();
	given = port_vulkan_given_left_out();
	for (DWORD i = 0; i < 6; i++)
	{
		begin_frame();   /* left out */
		draw_target_halves(target, 0xff445566, 0xff112233);
		present();
	}
	given = port_vulkan_given_left_out() - given;
	TEST_CHECK("frames", "what each frame left out draws goes to the host device at its own present",
		given == (port_vulkan_on() ? 6u : 0u));
	release_small_target(target);
}

/* Checks that a swizzled target asked for in many frames left out in a row is updated in the first 32 alone, and
   again after two frames that do not ask. Here 41 frames ask, two do not, and one more does. */
static void swizzled_in_a_row(void)
{
	small_target target = create_small_target(D3DFMT_A8R8G8B8);
	bool right = true;
	port_frames_choose("99", -1);
	/* (the texture may lie where the last part's did, asked for in
	   the preceding frame) */
	for (DWORD i = 0; i < 3; i++)
	{
		begin_frame();
		present();
	}
	port_frames_counts before = counts();
	for (DWORD i = 0; i < 44; i++)
	{
		D3DLOCKED_RECT locked;
		DWORD const color = 0xff102030u + (i < 32 || i == 43 ? i : 31) * 0x030201u;
		begin_frame();   /* left out */
		if (i < 41 || i == 43)
			clear_small_target(target, 0xff102030u + i * 0x030201u);
		D3DTexture_LockRect(target.texture, 0, &locked, NULL, 0);
		for (DWORD at = 0; at < 64 * 64; at++)
			right = right && ((DWORD const *)locked.pBits)[at] == color;
		D3DTexture_UnlockRect(target.texture, 0);
		present();
	}
	port_frames_counts after = counts();
	printf("frames: swizzled in a row: kept %lu, pixels %d\n", after.kept - before.kept, right);
	TEST_CHECK("frames", "a swizzled target asked for in frame after frame is made by the first 32 left out in a row, "
		"and again after two that did not ask", right && after.kept - before.kept == 33);
	release_small_target(target);
}

/* Checks that at least 149 ms pass from the start of one present that selects
   a timed draw to the end of the next such present, and that an odd number
   of presents separates the draws. */
static void by_the_clock(void)
{
	DWORD last = presented + 1, drawn = 0;
	/* the device chooses within a present: the time before and after the last one, and before the one that chose the
	   frame drawn last */
	double before = now_ms(), after, chosen = before;
	bool odd = true, spaced = true;
	port_frames_choose("0.15s", -1);
	begin_frame();
	present();
	after = now_ms();
	for (int i = 0; i < 1000 && drawn < 3; i++)
	{
		/* the frame that begins now */
		if (!port_frame_left_out)
		{
			odd = odd && ((presented + 1 - last) & 1);
			spaced = spaced && (!drawn || after - chosen >= 149.0);
			last = presented + 1;
			chosen = before;
			drawn++;
		}
		begin_frame();
		before = now_ms();
		present();
		after = now_ms();
		usleep(8000);
	}
	TEST_CHECK("frames", "one frame every 0.15 s: three drawn that far apart, an odd number of presents each",
		drawn == 3 && odd && spaced);
}

/* Checks that an invalid frame interval or an interval of one frame
   makes the device draw every frame. */
static void neither_setting(void)
{
	static char const *const words[] = { "", "0", "1", "-3", "2.5", "x", "s", "10 s", "5sec" };
	port_frames_counts before = counts();
	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); i++)
	{
		port_frames_choose(words[i], -1);
		for (int k = 0; k < 3; k++)
		{
			begin_frame();
			present();
		}
	}
	TEST_CHECK("frames", "a setting that is neither a number of frames nor of seconds, or 1, draws every frame",
		counts().left_out == before.left_out);
}

/* Check that a visibility slot keeps the latest completed count even when later tests reuse the
   same index before earlier tests finish. The sixth test counts 250 pixels. While the next test
   is still running, the two indices read from the slot must both return 250. */
static void reads_of_later_tests(void)
{
	DWORD const index = visibility_index(SLOT, 1);
	for (int i = 0; i < 6; i++)
	{
		begin_frame();
		draw_busy_quads(30);
		visibility(index, 200 + 10 * (UINT)i);
		answer(index);
		present();
	}
	begin_frame();
	 shown(-1);   /* every draw into the front buffer has finished */
	draw_busy_quads(60);
	visibility(index + 1, 300);   /* the same slot's next index, expected still pending */
	UINT const previous = answer(index);
	UINT const next = answer(index + 1);   /* software workers may already have finished the new test */
	TEST_CHECK("frames", "tests whose index went to a later one before their count came still give the slot its last "
		"known count", previous == 250 && (next == 250 || (!port_vulkan_on() && next == 300)));
	present();
}

/* Checks which visibility count the slot returns when a second test reuses the index before the first read.
   Vulkan has received only the first test, so its count must come back. The software path may have the second. */
static void test_given_and_one_not(void)
{
	DWORD const index = visibility_index(SLOT, 1);
	begin_frame();
	shown(-1);
	draw_busy_quads(60);
	visibility(index, 410);
	present();
	begin_frame();
	visibility(index, 420);
	{
		UINT const got = wait_for_count(index, answer(index + 1), 410, 420);
		printf("the slot's count with a test given and one not: %u\n", got);
		TEST_CHECK("frames", "a count that comes after its index went to a later test, itself still out, is the slot's",
			got == 410 || (got == 420 && !port_vulkan_on()));
	}
	present();
}

/* Check immediate visibility results with waiting enabled and disabled.
   Also check delayed results with waiting disabled. */
static void visibility_reads(void)
{
	enum { LOST_COUNTS = 6, TESTS_LEFT_OUT = 8, READS_FROM_LAST = 9 };   /* port_visibility_counts */
	unsigned long before[PORT_VISIBILITY_COUNTS], after[PORT_VISIBILITY_COUNTS];
	DWORD const index = visibility_index(SLOT, 1);
	bool waited = true, known = true, came = true;
	UINT last = 0;
	port_visibility_counts(before);
	blended(true);
	for (int wait_for_result = 1; wait_for_result >= 0; wait_for_result--)
		for (int i = 0; i < 4; i++)
		{
			UINT const mine = 100 + 10 * (UINT)i + 1000 * (UINT)wait_for_result;
			port_frames_choose("1", wait_for_result);
			begin_frame();
			draw_busy_quads(60);
			visibility(index, mine);
			UINT got = answer(index);
			if (wait_for_result)
				waited = waited && got == mine;
			else
			{
				known = known && got == last;
				present();
				got = wait_for_count(index, got, mine);
				came = came && got == mine;
			}
			last = got;
			if (wait_for_result)
				present();
		}
	TEST_CHECK("frames", "a visibility test's result read at once waits for its own count", waited);
	TEST_CHECK("frames", "without the wait it answers the last count known", known);
	TEST_CHECK("frames", "and its own once the draws are finished", came);
	reads_of_later_tests();
	test_given_and_one_not();
	port_visibility_counts(after);
	TEST_CHECK("frames", "no count is lost", after[LOST_COUNTS] == before[LOST_COUNTS]);
	printf("frames: %lu tests of frames left out, %lu reads answered with the last count known\n",
		after[TESTS_LEFT_OUT], after[READS_FROM_LAST]);
}

/* Checks that a pending water test returns one pixel and a pending flare
   test returns zero when the last known count is zero. Both must return
   their own count once it arrives. Every frame is drawn and reads do not wait. */
static void water_without_a_wait(void)
{
	bool early = true, came = true;
	port_frames_choose("1", 0);
	for (int i = 0; i < 6; i++)
	{
		bool const marks = i & 1;
		DWORD const index = visibility_index(marks ? WATER : FLARE, i / 2);
		begin_frame();
		visibility(index, 0, marks);
		present();
		UINT got = wait_for_count(index, answer(index), 0);
		came = came && got == 0;   /* a pending flare can also give zero */
		if (got)
			printf("water: test %d: %u pixels, not 0\n", i, got);
		begin_frame();
		blended(true);
		draw_busy_quads(60);
		visibility(index, 200, marks);
		got = answer(index);
		early = early && got == (marks ? 1u : 0u);
		present();
		got = wait_for_count(index, got, 200);
		came = came && got == 200;
		if (got != 200)
			printf("water: test %d: %u pixels, not 200\n", i, got);
		blended(false);
	}
	TEST_CHECK("frames", "without a wait the water's test answers one pixel, a flare's none, until the count is there",
		early);
	TEST_CHECK("frames", "and its own count then, and 0 where that is its own", came);
	blended(true);   /* (as the part before leaves it) */
}

/* 11: the water's test. One frame in five is drawn; the water and a flare come into view, 120 pixels of each,
   between two drawn frames, and go again. When visibility reads are enabled,
   visibility_slots_read_results checks tests from two frames ago. Before that read,
   water_test_visibility hides the water for a requested
   slot if the test bit for two frames ago is set and the stored visible fraction is zero. A flare
   fades toward the brightness its read gives it */
static void water_test(void)
{
	enum { STEP = 5 };
	/* seen[0] is for frame i = 0. Each later entry covers the next four skipped frames
	   and the drawn frame that follows them. */
	static UINT const seen[6] = { 0, 0, 120, 120, 0, 0 };
	UINT water[6] = { 0 }, flare[6] = { 0 };
	bool some = true;
	port_frames_choose("5", -1);
	for (DWORD i = 0; i <= 5 * STEP; i++)
	{
		DWORD const frame = presented + 1;
		UINT const mine = seen[(i + STEP - 1) / STEP];
		begin_frame();
		if (i >= 2)
		{
			UINT const w = answer(visibility_index(WATER, frame - 2));
			UINT const f = answer(visibility_index(FLARE, frame - 2));
			if (i % STEP == 0)
			{
				water[i / STEP] = w;
				flare[i / STEP] = f;
			}
			some = some && (w || i % STEP == 2);   /* (there it is a drawn frame's own count) */
		}
		visibility(visibility_index(WATER, frame), mine, true);
		visibility(visibility_index(FLARE, frame), mine);
		if (i % STEP == 0)
			shown(0);   /* finish the draws before the later reads collect their counts */
		present();
	}
	printf("water: the reads before the drawn frames: %u %u %u %u %u; a flare's: %u %u %u %u %u\n", water[1], water[2],
		water[3], water[4], water[5], flare[1], flare[2], flare[3], flare[4], flare[5]);
	TEST_CHECK("frames", "the water's test never answers 0 for a frame left out, so the first frame drawn after a turn "
		"to the water has it", some && water[1] == 1 && water[2] == 1 && water[3] == 120 && water[4] == 120 &&
		water[5] == 1);
	TEST_CHECK("frames", "a flare's answers the last count known, 0 or not", flare[1] == 0 && flare[2] == 0 &&
		flare[3] == 120 && flare[4] == 120 && flare[5] == 0);
	water_without_a_wait();
}

/* Vary the rectangle in steps of ten pixels so a late read can detect a different frame or test. */
static inline __attribute__((always_inline)) UINT visibility_pixels(int frame, int test)
{
	return (UINT)((frame * 7 + test * 13) % 50 + 1) * 10;
}

/* Returns true if every visibility result read two frames later matches
   the original test's pixel count. The game reads results this way in
   visibility_slots_read_results. A passing run issues 480 tests and reads 456.
   The last two frames have no later read in this run. */
static bool tests_of_two_frames_before(void)
{
	enum { TESTS = 12, FRAMES = 40 };
	bool own = true;
	for (int i = 0; i < FRAMES; i++)
	{
		begin_frame();
		draw_busy_quads(10);
		for (int t = 0; t < TESTS; t++)
			visibility(visibility_index(SLOT + 1 + t, i), visibility_pixels(i, t));
		/* visibility_slots_read_results's read: the tests of two frames before */
		for (int t = 0; t < TESTS && i >= 2; t++)
			own = own && answer(visibility_index(SLOT + 1 + t, i - 2)) == visibility_pixels(i - 2, t);
		present();
	}
	return own;
}

/* one frame with more tests than the pool has places */
static void more_tests_than_places(void)
{
	enum { MANY = 300, FROM = 100 };
	bool own = true;
	begin_frame();
	for (int t = 0; t < MANY; t++)
		visibility(visibility_index(FROM + t, 0), (UINT)(t % 61 + 1) * 10);
	present();
	for (int i = 0; i < 2; i++)
	{
		begin_frame();
		present();
	}
	for (int t = 0; t < MANY; t++)
		own = own && answer(visibility_index(FROM + t, 0)) == (UINT)(t % 61 + 1) * 10;
	TEST_CHECK("frames", "300 tests in one frame, more than the backend's pool has places, give each its own count", own);
}

/* Check that reading a finished visibility count does not wait for the next heavy frame.
   Compare the total read time over five trials with the time left to finish those frames.
   On Vulkan the reads must take less than 5 ms in all or less than a quarter of the
   remaining drawing time. The printed times are averages per trial. */
static void finished_count_read_at_once(void)
{
	bool const vulkan = port_vulkan_on();
	enum { TRIALS = 5, REST_TO_READ_RATIO = 4 };
	double const total_read_limit_ms = 5.0;
	double read = 0, rest = 0;
	bool own = true;
	for (int i = 0; i < TRIALS; i++)
	{
		begin_frame();
		visibility(visibility_index(WAIT_SLOT, 0), 610 + 10 * (UINT)i);
		present();
		begin_frame();
		draw_busy_quads(600);
		present();
		begin_frame();
		double const start = now_ms();
		own = own && answer(visibility_index(WAIT_SLOT, 0)) == 610 + 10 * (UINT)i;
		double const answered = now_ms();
		shown(-1);   /* the front buffer's draws finished */
		rest += now_ms() - answered;
		read += answered - start;
		present();
	}
	printf("a finished count read in %.2f ms while the frame after it takes %.2f ms more\n", read / TRIALS, rest / TRIALS);
	TEST_CHECK("frames", "a finished test's count does not wait for the frame after it", own &&
		(!vulkan || read < total_read_limit_ms || read * REST_TO_READ_RATIO < rest));
}

/* Checks how much work Vulkan waits for when reading visibility counts.
   Reads one or two frames later must get their own counts without a full wait.
   Reading a query still being recorded makes Vulkan submit and wait for all pending commands. */
static void waits_of_the_reads(void)
{
	enum { QUERY_DRAIN = 2, WAIT_FOR_ALL = 2 };   /* indices in port_vulkan_waits */
	port_vulkan_waits before, after;
	bool const vulkan = port_vulkan_on();
	bool own;
	port_frames_choose("1", 1);
	port_vulkan_waits_of(&before);
	own = tests_of_two_frames_before();
	port_vulkan_waits_of(&after);
	TEST_CHECK("frames", "456 tests read two frames after, as the game reads them, give each its own count, and none "
		"has the host finish everything", own && after.drains[QUERY_DRAIN] == before.drains[QUERY_DRAIN] &&
		after.settles[WAIT_FOR_ALL] == before.settles[WAIT_FOR_ALL]);
	own = true;
	for (int i = 0; i < 6; i++)
	{
		begin_frame();
		draw_busy_quads(60);
		visibility(visibility_index(WAIT_SLOT, 1), 500 + 10 * (UINT)i);
		present();
		begin_frame();
		own = own && answer(visibility_index(WAIT_SLOT, 1)) == 500 + 10 * (UINT)i;
		present();
	}
	port_vulkan_waits_of(&after);
	TEST_CHECK("frames", "read a frame after, a test's own commands are waited for alone", own &&
		after.drains[QUERY_DRAIN] == before.drains[QUERY_DRAIN] && after.settles[WAIT_FOR_ALL] == before.settles[WAIT_FOR_ALL]);
	begin_frame();
	visibility(visibility_index(WAIT_SLOT, 2), 390);
	own = answer(visibility_index(WAIT_SLOT, 2)) == 390;
	present();
	port_vulkan_waits_of(&after);
	TEST_CHECK("frames", "and in the test's own frame everything given is, once", own &&
		after.settles[WAIT_FOR_ALL] - before.settles[WAIT_FOR_ALL] == (vulkan ? 1u : 0u) &&
		after.drains[QUERY_DRAIN] - before.drains[QUERY_DRAIN] == (vulkan ? 1u : 0u));
	more_tests_than_places();
	finished_count_read_at_once();
	printf("visibility reads: %lu found finished, %lu waited for alone, %lu with everything given\n",
		after.settles[0] - before.settles[0], after.settles[1] - before.settles[1], after.settles[WAIT_FOR_ALL] - before.settles[WAIT_FOR_ALL]);
}

static void print_checked(void)
{
	unsigned long checked[PORT_BACKEND_COUNTS];
	port_backend_counts(checked);
	printf("frames checked %lu, different %lu\n",
		checked[PORT_BACKEND_FRAMES_CHECKED], checked[PORT_BACKEND_FRAMES_DIFFERENT]);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL frames no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	begin_game_program();
	char const *every = getenv("HALO2_PORT_DRAW_FRAMES");
	if (every)
	{
		if (every[0] == '0' + HEAVY_EVERY)
		{
			begin_frame();
			return heavy_frames();
		}
		return plain_frames();
	}
	one_in_four();
	kept_from_frames_left_out();
	target_in_rows();
	given_at_its_own_present();
	swizzled_in_a_row();
	by_the_clock();
	neither_setting();
	visibility_reads();
	water_test();
	waits_of_the_reads();
	print_checked();
	printf("done %d failures\n", test_failures);
	return test_end();
}
