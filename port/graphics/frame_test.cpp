/* port/graphics/frame_test.cpp tests viewport clears, direct writes to the back buffer,
   depth and stencil clears, and the pixels presented. Start at main for the order of the tests.
   They also cover other render targets, reuse of video memory, resizing the buffers and
   creating a second device.

   The test makes each frame with the game's calls. It compares its own copies of the expected
   buffers byte for byte with both the memory the game locks and the pixels the backend holds.

   test.py runs it on the software path, whose pixels lie in the back buffer's memory; on the Vulkan
   backend, whose pixels lie in an image; there with the check (HALO2_PORT_GRAPHICS_CHECK), which keeps
   both and compares them at every present; and with other settings turned.

   The device flips as the console does: after the Swap the back buffer is the other memory, which holds
   the frame before the one presented (black at first), and the front buffer holds the one presented. So
   the test has a copy of each and exchanges them at every Swap.

   For each presented frame it prints "frame <number> <width> <height> <checksum>", the checksum of its
   copy, against which test.py holds the frame file the run wrote. */

#include "test_scenes.h"
#include "graphics_core.h"   /* the two views of video memory */

static DWORD const PHYSICAL_ADDRESS_MASK = 0x0fffffffu;
enum { BUFFER_PIXELS = 720 * 480, BUFFER_BYTES = BUFFER_PIXELS * sizeof(DWORD) };   /* room for the larger size after Reset */

static void *g_device;            /* the game's g_render_device */
static D3DSurface *g_back;        /* g_frame_buffer_surfaces[0] */
static D3DSurface *g_depth;       /* g_frame_buffer_depth_surface */
static D3DSurface *g_front;
static bool g_drawing;    /* the Vulkan backend is on (the checks call it the drawing backend), */
static bool g_checking;   /* and with its check, so the memory is kept alongside the image */

/* the test's own copy of the back buffer: what the frame must hold */
static DWORD g_width, g_height;
static DWORD *g_expected;
/* the copy of the front buffer: the frame last presented */
static DWORD *g_shown;
static unsigned char *g_read;
static int g_frames;
/* the test's own copy of the depth and stencil buffer (format 0x2a: a
   24-bit depth above an 8-bit stencil in each word) */
static DWORD *g_depth_expected;

/* ---- the test's own copy ---- */

/* Return the bytes in one frame at the current width, which changes on Reset. */
static unsigned current_frame_bytes(void)
{
	return g_width * g_height * sizeof(DWORD);
}

/* Replace the selected bits inside the rectangle, clipped to the current buffer size. */
static void fill_masked_rectangle(DWORD *buffer, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask, DWORD word)
{
	for (DWORD row = y; row < y + height && row < g_height; row++)
		for (DWORD column = x; column < x + width && column < g_width; column++)
		{
			DWORD *pixel = &buffer[row * g_width + column];
			*pixel = (*pixel & ~mask) | (word & mask);
		}
}

/* a depth word: the clear's depth (0 to 1) as the nearest of the 24-bit
   steps, above the stencil byte */
static DWORD depth_word(float z, DWORD stencil)
{
	DWORD depth = !(z > 0.0f) ? 0 : z >= 1.0f ? (DWORD)DEPTH_STEPS : (DWORD)((double)z * DEPTH_STEPS + 0.5);
	return (depth << 8) | (stencil & 0xff);
}

static void expect_depth_clear(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, float z, DWORD stencil)
{
	DWORD mask = ((flags & CLEAR_DEPTH) ? 0xffffff00u : 0) | ((flags & CLEAR_STENCIL) ? 0xffu : 0);
	fill_masked_rectangle(g_depth_expected, x, y, width, height, mask, depth_word(z, stencil));
}

/* Compare the visible bytes of each row with the packed copy, skipping any padding between rows. */
static bool rows_match(BYTE const *bits, DWORD pitch, DWORD const *expected)
{
	for (DWORD y = 0; y < g_height; y++)
		if (memcmp(bits + y * pitch, expected + y * g_width, g_width * 4) != 0)
			return false;
	return true;
}

/* ---- what the game does ---- */

/* render_target_clear_full_screen: the whole picture to black, the viewport kept */
static void clear_whole_picture(void)
{
	D3DVIEWPORT8 saved;
	D3DDevice_GetViewport(&saved);
	set_viewport(0, 0, 640, 480);
	D3DDevice_Clear(0, 0, CLEAR_COLOR, 0, 0.0f, 0);
	D3DDevice_SetViewport(&saved);
	fill_masked_rectangle(g_expected, 0, 0, 640, 480, 0xffffffffu, 0);
}

enum { CLEAR_RED = 0x10, CLEAR_GREEN = 0x20, CLEAR_BLUE = 0x40, CLEAR_ALPHA = 0x80 };

/* Clear the viewport and apply the selected channels to the expected color buffer. */
static void clear_viewport(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, DWORD color)
{
	DWORD mask = ((flags & CLEAR_RED) ? 0x00ff0000u : 0) | ((flags & CLEAR_GREEN) ? 0x0000ff00u : 0) |
		((flags & CLEAR_BLUE) ? 0x000000ffu : 0) | ((flags & CLEAR_ALPHA) ? 0xff000000u : 0);
	set_viewport(x, y, width, height);
	D3DDevice_Clear(0, NULL, flags, color, 1.0f, 0);
	fill_masked_rectangle(g_expected, x, y, width, height, mask, color);
}

/* render_target_clear's clear of the depth (device flag 1) and the stencil (device flag 2)
   alone, within the viewport */
static void clear_depth(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, float z, DWORD stencil)
{
	set_viewport(x, y, width, height);
	D3DDevice_Clear(0, NULL, flags, 0, z, stencil);
	expect_depth_clear(x, y, width, height, flags, z, stencil);
}

/* Writes a gray ramp into a rectangle of the back buffer through screen_overlay_draw's view and
   into the test's copy. scale multiplies the brightness. Returns false if the surface size is wrong
   or, with compare set, the back buffer differs from the copy before the write. */
static bool game_writes_rectangle(long left, long top, long right, long bottom, long scale, bool compare)
{
	bool same = true;
	D3DSurface *surface = D3DDevice_GetBackBuffer2(0);
	D3DSURFACE_DESC description;
	D3DSurface_GetDesc(surface, &description);
	if (description.Size == description.Width * description.Height * 4)
	{
		BYTE *bits;
		DWORD pitch, width, height, slice;
		D3D::BlockOnResource(surface);
		D3D::PixelJar::FindSurfaceWithinTexture(surface, (D3DCUBEMAP_FACES)0, 0, &bits, &pitch, &width, &height, &slice);
		bits = (BYTE *)((DWORD)bits | PORT_VIDEO_WRITE_COMBINED);
		if (compare)
			same = rows_match(bits, pitch, g_expected);
		long columns = right - left;
		long rows = bottom - top;
		for (long y = 0; y < rows; ++y)
		{
			for (long x = 0; x < columns; ++x)
			{
				/* the byte image: a ramp across and down */
				long value = (long)(BYTE)(x * 3 + y * 5) * scale;
				BYTE level = (BYTE)(value < 0 ? 0 : value > 255 ? 255 : value);
				DWORD pixel = (DWORD)level * 0x01010101u;
				((DWORD *)(bits + (top + y) * pitch))[left + x] = pixel;
				g_expected[(top + y) * g_width + left + x] = pixel;
			}
		}
		D3DSurface_UnlockRect(surface);
	}
	else
		same = false;
	D3DResource_Release(surface);
	return same;
}

/* Present the frame as the game's back_buffer_swap does, print its "frame" line and exchange the test's two copies. */
static void present(void)
{
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_Swap(0);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	g_frames++;
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)checksum((unsigned char const *)g_expected, current_frame_bytes()));
	/* the flip: the frame presented is the front buffer's now, and the
	   back buffer is the memory shown before it */
	DWORD *shown = g_shown;
	g_shown = g_expected;
	g_expected = shown;
}

/* ---- the comparisons ---- */

/* the pixels the backend holds (its image, or the device's memory)
   against the test's copy, byte for byte */
static bool backend_holds_expected(void)
{
	unsigned bytes = current_frame_bytes();
	return port_backend_read_back_buffer(g_read, bytes) == bytes && memcmp(g_read, g_expected, bytes) == 0;
}

/* A surface's memory, as a lock gives it, against a copy. ADDRESS_BITS are set in the address at which it is read. */
static bool locked_rows_match(D3DSurface *surface, DWORD const *expected, DWORD address_bits)
{
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	bool const same = rows_match((BYTE const *)((DWORD)locked.pBits | address_bits), locked.Pitch, expected);
	D3DSurface_UnlockRect(surface);
	return same;
}

/* the back buffer's memory, as a lock gives it, against the copy */
static bool memory_holds_expected(void)
{
	return locked_rows_match(g_back, g_expected, PORT_VIDEO_WRITE_COMBINED);
}

/* the front buffer's memory, as a lock gives it (any newer pixels from the backend's image
   come to it first), against the copy of the frame last presented */
static bool shown_holds_expected(void)
{
	D3DSurface *front = NULL;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return false;
	bool const same = locked_rows_match(front, g_shown, PORT_VIDEO_WRITE_COMBINED);
	D3DResource_Release(front);
	return same;
}

/* the depth and stencil buffer as the backend holds it (its image, or the
   device's memory) against the test's copy */
static bool depth_holds_expected(void)
{
	unsigned bytes = current_frame_bytes();
	return port_backend_read_depth_buffer(g_read, bytes) == bytes && memcmp(g_read, g_depth_expected, bytes) == 0;
}

/* the depth buffer's memory, as a lock gives it, against the copy */
static bool depth_memory_holds_expected(void)
{
	return locked_rows_match(g_depth, g_depth_expected, 0);
}

struct depth_counts
{
	unsigned long software_clears, backend_clears, uncleared, checked, different;
};

static depth_counts read_depth_counts(void)
{
	depth_counts c;
	port_backend_depth_counts((unsigned long *)&c);
	return c;
}

struct counts
{
	unsigned long software_clears, backend_clears, uncleared, uploads, downloads, frames_written;
	unsigned long frames_checked, frames_different;
};

static counts read_counts(void)
{
	counts c;
	port_backend_counts((unsigned long *)&c);
	return c;
}

/* Return true if each active path counted the expected clears. Checking Vulkan runs both paths. */
template <typename Counts>
static bool clear_counts_match(Counts const &before, Counts const &after, unsigned long clears)
{
	return after.backend_clears == before.backend_clears + (g_drawing ? clears : 0) &&
		after.software_clears == before.software_clears + (!g_drawing || g_checking ? clears : 0);
}

enum { X87_53_BITS = 0x200, X87_64_BITS = 0x300, X87_PRECISION_MASK = 0x300 };

/* Sets the x87 precision for color and depth clear tests.
   Use 0x200 for the game's 53 bits and 0x300 for the host's 64 bits.
   Does nothing on ARM, where there is no x87 unit and doubles already have 53 bits of precision. */
static void x87_precision(unsigned short bits)
{
#if defined(__i386__) || defined(__x86_64__)
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	word = (unsigned short)((word & ~X87_PRECISION_MASK) | bits);
	__asm__ __volatile__("fldcw %0" : : "m"(word));
#else
	(void)bits;
#endif
}

/* a fixed pseudo-random sequence (the same in every run) */
static DWORD g_seed = 20261211;

static DWORD next_random(DWORD below)
{
	return next_24_bits(g_seed) % below;
}

/* 256 small clears side by side, each channel going through every byte
   value in its own order */
static void clear_every_level(DWORD top)
{
	for (DWORD i = 0; i < 256; i++)
		clear_viewport(i * 2, top, 2, 8, CLEAR_COLOR, (i << 24) | ((255 - i) << 16) | (((i * 7) & 0xff) << 8) | (i ^ 0x55));
}

/* frame 1: a letterboxed picture, as the game clears it, and the game's own pixels */
static void first_frame(void)
{
	counts before = read_counts();
	set_viewport(0, 60, 640, 360);
	clear_whole_picture();
	D3DVIEWPORT8 kept;
	D3DDevice_GetViewport(&kept);
	clear_viewport(0, 60, 640, 360, CLEAR_COLOR, 0x80204060);
	counts after = read_counts();
	TEST_CHECK("frame", "the two clears were done where the backend keeps its pixels (both places with the check)",
		clear_counts_match(before, after, 2));
	TEST_CHECK("frame", "the clear fills the viewport with the colour word and the rest stays, byte for byte",
		backend_holds_expected());
	TEST_CHECK("frame", "render_target_clear_full_screen's clear leaves the caller's viewport", kept.Y == 60 && kept.Height == 360);
	bool same = game_writes_rectangle(200, 150, 440, 330, 1, true);
	TEST_CHECK("frame", "the game reads the clear's result in the back buffer's memory (screen_overlay_draw's view)", same);
	counts locked = read_counts();
	TEST_CHECK("frame", "the image's pixels came to the memory once (drawing backend), or the memory had them",
		g_drawing && !g_checking ? locked.downloads == after.downloads + 1
			: locked.downloads == 0 && (g_checking || locked.uploads == 0));
	DWORD back_data = g_back->Data, front_data = g_front->Data;
	present();
	TEST_CHECK("frame", "the frame presented holds the clear and the game's pixels, byte for byte (the front "
		"buffer's memory)", shown_holds_expected());
	TEST_CHECK("frame", "the Swap flips: the back and front buffers exchange their memory, as texture_stage_bind_render_target "
		"follows them by the frame count's parity", g_back->Data == front_data && g_front->Data == back_data);
	TEST_CHECK("frame", "and the back buffer is now the other memory, black as it was made, in the backend and "
		"in the memory", backend_holds_expected() && memory_holds_expected());
}

/* Checks that a partial clear leaves the pixels outside the viewport black.
   The first flip gives this frame the other buffer, still black. */
static void second_frame(void)
{
	clear_viewport(100, 50, 200, 150, CLEAR_COLOR, 0x11aa22bb);
	TEST_CHECK("frame", "a clear of a smaller viewport keeps what the buffer held around it",
		backend_holds_expected());
	bool same = game_writes_rectangle(250, 100, 400, 260, 2, true);
	TEST_CHECK("frame", "the memory holds the frame before the game writes again", same);
	present();
	TEST_CHECK("frame", "the second frame, byte for byte", shown_holds_expected());
}

/* frame 3: viewports at and past the target's edges, clears of some channels, depth and stencil alone */
static void third_frame(void)
{
	clear_viewport(600, 440, 100, 100, CLEAR_COLOR, 0xffc08040);
	TEST_CHECK("frame", "a viewport past the right and bottom edges clears up to the edges", backend_holds_expected());
	clear_viewport(700, 10, 50, 50, CLEAR_COLOR, 0xffffffff);
	clear_viewport(10, 500, 50, 50, CLEAR_COLOR, 0xffffffff);
	clear_viewport(20, 20, 0, 30, CLEAR_COLOR, 0xffffffff);
	TEST_CHECK("frame", "a viewport outside the target, or an empty one, clears nothing", backend_holds_expected());
	counts before = read_counts();
	depth_counts depth_before = read_depth_counts();
	clear_viewport(0, 60, 640, 360, CLEAR_DEPTH | CLEAR_STENCIL, 0x12345678);
	expect_depth_clear(0, 60, 640, 360, CLEAR_DEPTH | CLEAR_STENCIL, 1.0f, 0);
	counts after = read_counts();
	depth_counts depth_after = read_depth_counts();
	TEST_CHECK("frame", "depth and stencil alone (flags 3) leave the colour as it is",
		backend_holds_expected() && after.uncleared == before.uncleared + 1);
	TEST_CHECK("depth", "and clear the depth buffer's viewport to depth 1 and stencil 0, where the backend keeps it",
		depth_holds_expected() && clear_counts_match(depth_before, depth_after, 1));
	/* render_target_clear translates the game's alpha flag 0x10 to the device's 0x80.
	   The three clears select alpha, then red, then green and blue, in device flags. */
	clear_viewport(0, 60, 320, 180, CLEAR_ALPHA, 0x00ffffff);
	clear_viewport(320, 60, 320, 180, CLEAR_RED, 0x5a000000 | 0x00a50000);
	clear_viewport(0, 240, 320, 180, CLEAR_GREEN | CLEAR_BLUE, 0x00123456);
	counts masked = read_counts();
	/* Vulkan draws into the selected channels without downloading the image.
	   The software path clears memory, also when checking Vulkan. */
	TEST_CHECK("frame", "a clear of some channels is drawn on the backend's image with no copy back (in memory too "
		"with the check), and done in memory on the headless device",
		clear_counts_match(after, masked, 3) && masked.downloads == after.downloads);
	bool same = game_writes_rectangle(300, 200, 340, 260, 1, true);
	TEST_CHECK("frame", "clears of one and two channels change those bytes of each pixel only", same);
	present();
	TEST_CHECK("frame", "the third frame, byte for byte", shown_holds_expected());
}

/* frame 4: every byte value in every channel, at the host's floating-point precision and at the game's */
static void fourth_frame(void)
{
	clear_whole_picture();
	clear_every_level(16);
	TEST_CHECK("frame", "256 clears: every byte value of every channel comes back as it went in",
		backend_holds_expected());
	x87_precision(X87_53_BITS);
	clear_every_level(40);
	bool same = backend_holds_expected();
	x87_precision(X87_64_BITS);
	TEST_CHECK("frame", "the same at the game's floating-point precision (53 bits)", same);
	game_writes_rectangle(64, 100, 576, 400, 1, false);
	present();
	TEST_CHECK("frame", "the fourth frame, byte for byte", shown_holds_expected());
	TEST_CHECK("frame", "and the back buffer holds the third again, in the backend and in the memory",
		backend_holds_expected() && memory_holds_expected());
}

/* Frame 5 tests depth and stencil clears separately and together, including
   clipped viewports and direct writes to memory. Check the backend after
   each of 40 random clears, then check the same result through a lock. */
static void fifth_frame(void)
{
	clear_depth(100, 100, 200, 100, CLEAR_DEPTH, 0.5f, 0x77);
	TEST_CHECK("depth", "a clear of the depth alone (flag 1) keeps the stencil", depth_holds_expected());
	clear_depth(150, 120, 300, 200, CLEAR_STENCIL, 0.75f, 0x5a);
	TEST_CHECK("depth", "a clear of the stencil alone (flag 2) keeps the depth", depth_holds_expected());
	clear_depth(0, 0, 64, 64, CLEAR_DEPTH | CLEAR_STENCIL, 0.25f, 0xa5);
	clear_depth(600, 440, 100, 100, CLEAR_DEPTH | CLEAR_STENCIL, 0.0f, 0xff);
	clear_depth(700, 10, 50, 50, CLEAR_DEPTH | CLEAR_STENCIL, 0.5f, 1);
	clear_depth(20, 20, 0, 30, CLEAR_DEPTH | CLEAR_STENCIL, 0.5f, 1);
	TEST_CHECK("depth", "both parts; a viewport past the edges stops at them, one outside or empty clears nothing",
		depth_holds_expected());
	/* Both rows cover every stencil byte. Depth runs from 0 to 1 in steps
	   of 1/255 at host precision, then from 1 down in steps of 1/300 at game precision. */
	for (DWORD i = 0; i < 256; i++)
		clear_depth(i * 2, 300, 2, 8, CLEAR_DEPTH | CLEAR_STENCIL, (float)i / 255.0f, i);
	TEST_CHECK("depth", "256 clears: every stencil byte and 256 depths come back as the nearest 24-bit step",
		depth_holds_expected());
	x87_precision(X87_53_BITS);
	for (DWORD i = 0; i < 256; i++)
		clear_depth(i * 2, 320, 2, 8, CLEAR_DEPTH | CLEAR_STENCIL, 1.0f - (float)i / 300.0f, 255 - i);
	bool same = depth_holds_expected();
	x87_precision(X87_64_BITS);
	TEST_CHECK("depth", "the same at the game's floating-point precision (53 bits)", same);
	/* words the game would write into the depth buffer's memory itself
	   (a lock, as back_buffer_swap reads it): kept, and a later clear
	   of part of it keeps the rest */
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(g_depth, &locked, NULL, 0);
	for (DWORD y = 400; y < 420; y++)
		for (DWORD x = 0; x < 640; x++)
		{
			DWORD word = (x * 2654435761u) ^ (y * 40503u);
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = word;
			g_depth_expected[y * g_width + x] = word;
		}
	D3DSurface_UnlockRect(g_depth);
	clear_depth(320, 410, 100, 30, CLEAR_DEPTH, 0.125f, 0);
	clear_depth(500, 395, 100, 30, CLEAR_STENCIL, 0.0f, 0x3c);
	TEST_CHECK("depth", "the game's own words in the depth buffer's memory stay, and clear around them",
		depth_holds_expected());
	bool all_same = true;
	for (int i = 0; i < 40; i++)
	{
		DWORD x = next_random(700), y = next_random(520);
		float z = (float)next_24_bits(g_seed) / 16777216.0f;
		clear_depth(x, y, next_random(400), next_random(300), 1 + next_random(3), z, next_random(256));
		if (!depth_holds_expected())
			all_same = false;
	}
	TEST_CHECK("depth", "40 clears in a fixed pseudo-random order, compared after each", all_same);
	TEST_CHECK("depth", "and the depth buffer's memory holds the same, through a lock", depth_memory_holds_expected());
	/* Vulkan treats locked memory as potentially modified. A partial clear
	   must preserve the words outside the viewport. */
	clear_depth(0, 0, 640, 30, CLEAR_DEPTH | CLEAR_STENCIL, 1.0f, 0);
	TEST_CHECK("depth", "a clear after the lock keeps what the memory held", depth_holds_expected());
	D3DDevice_SetRenderTarget(g_back, g_depth);
	present();
	TEST_CHECK("frame", "the colour is untouched by the depth clears: the fifth frame is the third (its buffer), "
		"byte for byte", shown_holds_expected());
}

/* Checks that a clear reaches the right texels in a swizzled render target and that a clear
   after release leaves the back buffer alone. The 64 x 64 texture stores its texels in the
   order given by bitmap_get_swizzled_offsets, called swizzled in test_drawing.h.
   A viewport clear must find each pixel's word in that order.

   small_render_targets_create makes these textures for targets 16, 29 and 17 in
   surface_select_with_viewport. The title draws into one with format word 0x06610629. */
static void swizzled_level_as_target(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
	counts before = read_counts();
	bool in_order = level != NULL;
	if (level)
	{
		D3DDevice_SetRenderTarget(level, NULL);
		set_viewport(0, 0, 64, 64);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff406080, 1.0f, 0);
		set_viewport(8, 4, 16, 8);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xffa0b0c0, 1.0f, 0);
		set_viewport(0, 0, 64, 64);
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 64 && in_order; y++)
			for (DWORD x = 0; x < 64 && in_order; x++)
			{
				bool inside = x >= 8 && x < 24 && y >= 4 && y < 12;
				in_order = ((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)] == (inside ? 0xffa0b0c0u : 0xff406080u);
			}
		D3DTexture_UnlockRect(texture, 0);
	}
	counts after = read_counts();
	/* Vulkan clears the image in rows. The lock copies newer pixels back
	   in swizzled order. With checking on, the software path also clears memory. */
	TEST_CHECK("frame", "a clear of a swizzled render texture's level (small_render_targets_create's) fills it in the swizzled "
		"order, a viewport's rectangle the rectangle's own words, none of it counted as not cleared (by the "
		"drawing backend on its image when it is on)",
		level && in_order && after.uncleared == before.uncleared && clear_counts_match(before, after, 2));
	/* small_render_targets_dispose releases a render texture's surface and the
	   texture while the surface may still be the target: a clear
	   after that must not read the surface that went */
	if (level)
		D3DResource_Release(level);
	if (texture)
		D3DResource_Release(texture);
	before = read_counts();
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xffffffff, 1.0f, 0);
	after = read_counts();
	TEST_CHECK("frame", "a clear after its target was released draws nothing and is counted",
		after.uncleared == before.uncleared + 1 && backend_holds_expected());
}

/* Check that color clears through the game's view of the depth buffer change its words
   and leave the back buffer intact. A later depth clear must preserve the stencil bytes.
   frame_buffers_create makes g_frame_buffer_depth_color_surface from the back buffer's
   description and the depth buffer's data. surface_select_with_viewport selects it in case 3.
   Then test a texture level as a render target and present the unchanged back buffer. */
static void other_targets(void)
{
	static D3DSurface view;
	view = *g_back;
	view.Data = g_depth->Data;
	D3DDevice_SetRenderTarget(&view, NULL);
	set_viewport(0, 0, 640, 480);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0x01020304, 1.0f, 0);
	set_viewport(8, 8, 16, 16);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xa1b2c3d4, 1.0f, 0);
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(&view, &locked, NULL, 0);
	DWORD *first = (DWORD *)locked.pBits;
	DWORD *inner = (DWORD *)((BYTE *)locked.pBits + 8 * locked.Pitch) + 8;
	DWORD *last = (DWORD *)((BYTE *)locked.pBits + 479 * locked.Pitch) + 639;
	TEST_CHECK("frame", "a clear on the game's own view of other memory lands in that memory",
		*first == 0x01020304 && *inner == 0xa1b2c3d4 && *last == 0x01020304);
	TEST_CHECK("frame", "and leaves the back buffer as it was", backend_holds_expected());
	/* that memory is the depth buffer's: its words are now the
	   colour view's, and a depth clear after it starts from them */
	fill_masked_rectangle(g_depth_expected, 0, 0, g_width, g_height, 0xffffffffu, 0x01020304);
	fill_masked_rectangle(g_depth_expected, 8, 8, 16, 16, 0xffffffffu, 0xa1b2c3d4);
	TEST_CHECK("depth", "the depth buffer holds what the colour view cleared", depth_holds_expected());
	D3DDevice_SetRenderTarget(&view, g_depth);
	clear_depth(16, 16, 32, 32, CLEAR_DEPTH, 0.5f, 0);
	TEST_CHECK("depth", "and a depth clear after it changes the depth part of those words alone",
		depth_holds_expected() && depth_memory_holds_expected());

	swizzled_level_as_target();
	D3DDevice_SetRenderTarget(g_back, g_depth);
	present();
	TEST_CHECK("frame", "the sixth frame is the fourth again (its buffer), byte for byte", shown_holds_expected());
}

/* Give each word of the reclaimed block a distinct value for its next user. */
static inline __attribute__((always_inline)) DWORD next_user_word(DWORD i)
{
	return 0x13570000u + i * 2654435761u;
}

/* Checks that locking a surface after a simulated return of its memory to the texture cache leaves
   the next user's data intact. When texture_cache_take_back_block reclaims the memory,
   XPhysicalProtect tells Vulkan to discard the image. */
static void memory_handed_on(void)
{
	DWORD const size = current_frame_bytes();
	DWORD const other_size = 2 * PORT_VIDEO_PAGE;
	DWORD *block = (DWORD *)port_video_alloc(size, PORT_VIDEO_PAGE);
	DWORD *elsewhere = (DWORD *)port_video_alloc(other_size, PORT_VIDEO_PAGE);
	static D3DSurface lent;
	D3DVIEWPORT8 saved;
	D3DDevice_GetViewport(&saved);
	lent = *g_back;
	lent.Data = block ? port_video_physical(block) & PHYSICAL_ADDRESS_MASK : 0;
	unsigned long dropped = port_vulkan_images_dropped();
	/* the cache's lend (texture_cache_borrow_memory) and the surface made in it
	   (render_target_create_temporary): no image is there yet */
	XPhysicalProtect(block, size, PAGE_READWRITE);
	XPhysicalProtect(block, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	TEST_CHECK("frame", "the lend's page-protection calls drop nothing where the backend has no image",
		block && elsewhere && port_vulkan_images_dropped() == dropped);
	D3DDevice_SetRenderTarget(&lent, NULL);
	set_viewport(0, 0, 640, 480);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0x5a6b7c8d, 1.0f, 0);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	/* the cache takes the memory back (texture_cache_take_back_block), and its next
	   user fills it */
	XPhysicalProtect(block, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	unsigned long taken_back = port_vulkan_images_dropped();
	TEST_CHECK("frame", "the taking back's page-protection call drops the surface's image (drawing backend)",
		taken_back == dropped + (g_drawing ? 1 : 0));
	for (DWORD i = 0; block && i < size / 4; i++)
		block[i] = next_user_word(i);
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(&lent, &locked, NULL, 0);
	bool kept = locked.pBits == (void *)block || locked.pBits == (void *)((DWORD)block | PORT_VIDEO_CACHED);
	for (DWORD i = 0; kept && i < size / 4; i++)
		kept = block[i] == next_user_word(i);
	TEST_CHECK("frame", "what the memory's next user wrote stays: the image is not copied back over it", kept);
	/* a surface made in that memory again starts from what the memory
	   holds, and a change of protection elsewhere leaves its image */
	D3DDevice_SetRenderTarget(&lent, NULL);
	set_viewport(8, 8, 16, 16);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xa1b2c3d4, 1.0f, 0);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	XPhysicalProtect(elsewhere, other_size, PAGE_READWRITE);
	TEST_CHECK("frame", "a page-protection call over other memory leaves the image",
		port_vulkan_images_dropped() == taken_back);
	D3DSurface_LockRect(&lent, &locked, NULL, 0);
	bool again = block != NULL;
	for (DWORD y = 0; again && y < g_height; y++)
		for (DWORD x = 0; again && x < g_width; x++)
		{
			DWORD i = y * g_width + x;
			again = block[i] == ((x >= 8 && x < 24 && y >= 8 && y < 24) ? 0xa1b2c3d4u : next_user_word(i));
		}
	TEST_CHECK("frame", "a surface made there again: its clear over what the memory held, through a lock", again);
	/* handed on once more (a map's block over it): its image goes */
	XPhysicalProtect(block, size, PAGE_READWRITE);
	TEST_CHECK("frame", "and handed on once more, its image goes too",
		port_vulkan_images_dropped() == taken_back + (g_drawing ? 1 : 0));
	D3DDevice_SetViewport(&saved);
	TEST_CHECK("frame", "the back buffer is untouched by the lent surface", backend_holds_expected());
}

/* 40 more frames: the same calls in a fixed pseudo-random order (clears of all and of some channels over viewports
   in, across and outside the target, the whole-picture clear, the game's rectangles), compared at every lock and
   every presentation */
static void frames_in_any_order(void)
{
	bool memory_same = true, backend_same = true;
	for (int frame = 0; frame < 40; frame++)
	{
		DWORD steps = 1 + next_random(6);
		for (DWORD step = 0; step < steps; step++)
		{
			DWORD kind = next_random(8);
			if (kind < 4)
			{
				DWORD x = next_random(700), y = next_random(520);
				clear_viewport(x, y, next_random(400), next_random(300), CLEAR_COLOR, next_24_bits(g_seed) * 251u + frame);
			}
			else if (kind == 4)
			{
				DWORD flags = (1 + next_random(14)) << 4;
				DWORD x = next_random(600), y = next_random(440);
				clear_viewport(x, y, 1 + next_random(300), 1 + next_random(200), flags, next_24_bits(g_seed) * 253u);
			}
			else if (kind == 5)
				clear_whole_picture();
			else
			{
				/* screen_overlay_draw's own bounds: inside 640 x 480 */
				long left = (long)next_random(600), top = (long)next_random(440);
				long right = left + 1 + (long)next_random(640 - left), bottom = top + 1 + (long)next_random(480 - top);
				if (!game_writes_rectangle(left, top, right, bottom, 1 + (long)next_random(3), true))
					memory_same = false;
			}
		}
		present();
		if (!shown_holds_expected())
			backend_same = false;
	}
	TEST_CHECK("frame", "40 frames in a fixed pseudo-random order: the memory holds the frame at every lock", memory_same);
	TEST_CHECK("frame", "and the backend holds it at every presentation, byte for byte", backend_same);
	TEST_CHECK("frame", "and the back buffer's memory after the last of them (the frame before it)",
		memory_holds_expected());
}

/* Initialize all three copies over the full allocation, including the extra columns used after Reset. */
static void clear_expected_buffers(void)
{
	for (DWORD i = 0; i < BUFFER_PIXELS; i++)
		g_expected[i] = g_shown[i] = g_depth_expected[i] = 0;
}

/* Check the clears, the game's writes and the presented frame after Reset makes the buffers 720 x 480.
   On a resize, Reset gives the existing surfaces new memory.
   The test keeps using g_back and g_depth without fetching them again. */
static void reset_to_another_size(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(720, 480);
	D3DDevice_Reset(&parameters);
	g_width = 720;
	clear_expected_buffers();
	D3DDevice_SetRenderTarget(g_back, g_depth);
	TEST_CHECK("frame", "after the reset the back buffer is 720 wide and black", backend_holds_expected());
	clear_depth(0, 0, 720, 480, CLEAR_DEPTH | CLEAR_STENCIL, 1.0f, 0);
	clear_depth(700, 0, 20, 480, CLEAR_STENCIL, 0.0f, 0x81);
	TEST_CHECK("depth", "the new depth buffer (720 x 480) clears to its edges", depth_holds_expected());
	clear_viewport(40, 30, 640, 420, CLEAR_COLOR, 0xff336699);
	bool same = game_writes_rectangle(680, 440, 720, 480, 3, true);
	TEST_CHECK("frame", "the clear and the lock on the new back buffer", same);
	present();
	TEST_CHECK("frame", "the first frame after the reset (720 x 480), byte for byte", shown_holds_expected());
	TEST_CHECK("frame", "and the back buffer after it is the other new buffer, black",
		backend_holds_expected() && memory_holds_expected());
}

/* Check that a second device clears and presents after the first is released.
   The game creates two devices, one after the other. */
static void a_second_device(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(720, 480);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	g_width = 720;
	/* The second device uses only the color buffers. */
	for (DWORD i = 0; i < BUFFER_PIXELS; i++)
		g_expected[i] = g_shown[i] = 0;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_SetRenderTarget(g_back, NULL);
	clear_viewport(0, 0, 720, 480, CLEAR_COLOR, 0x00000000);
	clear_viewport(1, 1, 718, 478, CLEAR_COLOR, 0xfffefdfc);
	present();
	TEST_CHECK("frame", "a second device (the game creates two) clears and presents, byte for byte",
		shown_holds_expected() && backend_holds_expected() && memory_holds_expected());
	D3DResource_Release(g_back);
	D3DDevice_Release();
}

/* the totals and shutdown, then one frame on a second device */
static void totals_and_release(void)
{
	/* Frame four issues two sets of 256 color clears. Frame five does the same for depth.
	   Require over 500 of each on Vulkan. On software alone, only the depth count has this minimum. */
	enum { CLEAR_THRESHOLD = 500 };
	counts total = read_counts();
	printf("counts software_clears %lu backend_clears %lu uncleared %lu uploads %lu downloads %lu frames_written %lu "
		"frames_checked %lu frames_different %lu\n",
		total.software_clears, total.backend_clears, total.uncleared, total.uploads, total.downloads,
		total.frames_written, total.frames_checked, total.frames_different);
	TEST_CHECK("frame", "the drawing backend did the whole-colour clears (it is on), or none (headless)",
		g_drawing ? total.backend_clears > CLEAR_THRESHOLD && total.uploads > 0 && (g_checking ? total.downloads == 0 : total.downloads > 0)
			: total.backend_clears == 0 && total.uploads == 0 && total.downloads == 0);
	TEST_CHECK("frame", "with the check, every presented frame's image was compared with the memory and none differed",
		total.frames_checked == (g_checking ? (unsigned long)g_frames : 0) && total.frames_different == 0);
	depth_counts depth = read_depth_counts();
	printf("depth software_clears %lu backend_clears %lu uncleared %lu checked %lu different %lu\n",
		depth.software_clears, depth.backend_clears, depth.uncleared, depth.checked, depth.different);
	TEST_CHECK("depth", "the drawing backend did the depth clears (it is on), or the memory did (headless)",
		g_drawing ? depth.backend_clears > CLEAR_THRESHOLD && depth.software_clears == (g_checking ? depth.backend_clears : 0)
			: depth.backend_clears == 0 && depth.software_clears > CLEAR_THRESHOLD);
	TEST_CHECK("depth", "with the check, depth images were compared with the memory at presented frames and none differed",
		(g_checking ? depth.checked > 0 : depth.checked == 0) && depth.different == 0);
	D3DResource_Release(g_back);
	D3DResource_Release(g_front);
	D3DResource_Release(g_depth);
	D3DDevice_Release();
	TEST_CHECK("frame", "the device goes with the backend's images", D3D__pDevice == NULL);
	a_second_device();
}

/* Checks that the frame file's writer thread has the runtime's alternate signal stack if it runs.
   port_frame_writer_fault_stack gives 0 for a thread without it and -1 if the thread has not run.
   frame_tests.py also requires the thread to run in EVERY_MODES. */
static void writer_thread_stack(void)
{
	int writer = port_frame_writer_fault_stack();
	printf("thread stacks %d\n", writer);
	TEST_CHECK("D3DDevice_Swap", "the frame file's writer thread, where it ran, has the runtime's alternate "
		"signal stack (port_host_fault_stack)", writer != 0);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL frame no device\n");
		return 1;
	}
	char const *backend = port_backend_name();
	g_drawing = strncmp(backend, "vulkan", 6) == 0;
	g_checking = g_drawing && strstr(backend, "checked") != NULL;
	printf("backend %s\n", backend);

	g_width = 640;
	g_height = 480;
	g_expected = (DWORD *)malloc(BUFFER_BYTES);
	g_shown = (DWORD *)malloc(BUFFER_BYTES);
	g_read = (unsigned char *)malloc(BUFFER_BYTES);
	g_depth_expected = (DWORD *)malloc(BUFFER_BYTES);
	clear_expected_buffers();

	/* frame_buffers_create: the frame buffers */
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &g_front);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);

	TEST_CHECK("frame", "a new back buffer is black (every byte 0)", backend_holds_expected());

	first_frame();
	second_frame();
	third_frame();
	fourth_frame();
	fifth_frame();
	other_targets();
	memory_handed_on();
	frames_in_any_order();
	reset_to_another_size();
	totals_and_release();
	writer_thread_stack();
	test_window_line();
	printf("done %d failures\n", test_failures);
	return test_end();
}
