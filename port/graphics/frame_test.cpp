/* port/graphics/frame_test.cpp: tests of the frame's pixels: the clear
   within the viewport, the pixels the game writes into the back buffer
   itself, the depth and stencil buffer's clear, and the frame that is
   presented. port/graphics/test.py runs it
   on the headless device, which keeps the pixels in the back buffer's
   memory, with the Vulkan drawing backend on (HALO2_PORT_GRAPHICS=vulkan),
   which keeps them in an image of its own, and with the backend's check
   on as well (HALO2_PORT_GRAPHICS_CHECK=1), which keeps both and compares
   them at every presented frame.
   The test makes every frame as the game's own code does (surface_select_with_viewport:
   the target and the viewport; render_target_clear and render_target_clear_full_screen: the
   clear; screen_overlay_draw: grey pixels into a rectangle of the back buffer
   through the 0xf0000000 view; back_buffer_swap: the presentation), keeps
   its own copy of what the frame must hold, and compares byte for byte:
   the memory the game locks, and the pixels the backend holds.
   Since round 349 the device flips as the console does: after the Swap
   the back buffer is the other memory, which holds the frame before the
   one presented (black at first), and the front buffer holds the frame
   presented. The test keeps a copy of each and exchanges them at every
   Swap; the frame presented is compared through a lock of the front
   buffer.

   For each presented frame it prints "frame <number> <width> <height>
   <checksum>" with a checksum of its own copy; test.py compares the
   frame file each run wrote with it, and the two runs' files with each
   other. */

#include "test.h"

extern "C" void *__cdecl malloc(unsigned int size);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" int __cdecl strncmp(const char *a, const char *b, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);

static void *g_device;            /* the game's g_render_device */
static D3DSurface *g_back;        /* g_frame_buffer_surfaces[0] */
static D3DSurface *g_depth;       /* g_frame_buffer_depth_surface */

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

static D3DPRESENT_PARAMETERS present_parameters(DWORD width, DWORD height)
{
	/* render_device_configure's block at the game's display size, presenting at once */
	D3DPRESENT_PARAMETERS parameters;
	unsigned char *bytes = (unsigned char *)&parameters;
	for (unsigned i = 0; i < sizeof(parameters); i++)
		bytes[i] = 0;
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = width;
	parameters.BackBufferHeight = height;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* ---- the test's own copy ---- */

static void expect_clear(DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask, DWORD color)
{
	for (DWORD row = y; row < y + height && row < g_height; row++)
		for (DWORD column = x; column < x + width && column < g_width; column++)
		{
			DWORD *pixel = &g_expected[row * g_width + column];
			*pixel = (*pixel & ~mask) | (color & mask);
		}
}

/* a depth word: the clear's depth (0 to 1) as the nearest of the 24-bit
   steps, above the stencil byte */
static DWORD depth_word(float z, DWORD stencil)
{
	DWORD depth = !(z > 0.0f) ? 0 : z >= 1.0f ? 0xffffffu : (DWORD)((double)z * 16777215.0 + 0.5);
	return (depth << 8) | (stencil & 0xff);
}

static void expect_depth_clear(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, float z, DWORD stencil)
{
	DWORD mask = ((flags & 1) ? 0xffffff00u : 0) | ((flags & 2) ? 0xffu : 0), word = depth_word(z, stencil);
	for (DWORD row = y; row < y + height && row < g_height; row++)
		for (DWORD column = x; column < x + width && column < g_width; column++)
		{
			DWORD *pixel = &g_depth_expected[row * g_width + column];
			*pixel = (*pixel & ~mask) | (word & mask);
		}
}

/* a checksum of the copy's bytes (each byte in turn: xor, then times
   16777619, from 2166136261) */
static DWORD expected_checksum(void)
{
	unsigned char const *bytes = (unsigned char const *)g_expected;
	DWORD sum = 2166136261u;
	for (DWORD i = 0; i < g_width * g_height * 4; i++)
		sum = (sum ^ bytes[i]) * 16777619u;
	return sum;
}

/* ---- what the game does ---- */

/* surface_select_with_viewport's part: the viewport on the target */
static void set_viewport(DWORD x, DWORD y, DWORD width, DWORD height)
{
	D3DVIEWPORT8 viewport = { x, y, width, height, 0.0f, 1.0f };
	D3DDevice_SetViewport(&viewport);
}

/* render_target_clear_full_screen: the whole picture to black, the viewport kept */
static void clear_whole_picture(void)
{
	D3DVIEWPORT8 viewport;
	D3DVIEWPORT8 saved;
	viewport.X = 0;
	viewport.Y = 0;
	viewport.Width = 640;
	viewport.Height = 480;
	viewport.MinZ = 0.0f;
	viewport.MaxZ = 1.0f;
	D3DDevice_GetViewport(&saved);
	D3DDevice_SetViewport(&viewport);
	D3DDevice_Clear(0, 0, 0xf0, 0, 0.0f, 0);
	D3DDevice_SetViewport(&saved);
	expect_clear(0, 0, 640, 480, 0xffffffffu, 0);
}

/* render_target_clear's clear of the viewport */
static void clear_viewport(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, DWORD color)
{
	DWORD mask = ((flags & 0x10) ? 0x00ff0000u : 0) | ((flags & 0x20) ? 0x0000ff00u : 0) |
		((flags & 0x40) ? 0x000000ffu : 0) | ((flags & 0x80) ? 0xff000000u : 0);
	set_viewport(x, y, width, height);
	D3DDevice_Clear(0, NULL, flags, color, 1.0f, 0);
	expect_clear(x, y, width, height, mask, color);
}

/* render_target_clear's clear of the depth (flag 1) and the stencil (flag 2)
   alone, within the viewport */
static void clear_depth(DWORD x, DWORD y, DWORD width, DWORD height, DWORD flags, float z, DWORD stencil)
{
	set_viewport(x, y, width, height);
	D3DDevice_Clear(0, NULL, flags, 0, z, stencil);
	expect_depth_clear(x, y, width, height, flags, z, stencil);
}

/* screen_overlay_draw: the back buffer found and waited for, its memory
   compared with the test's copy when asked (what the game would read
   there), then a byte image scaled into a rectangle of it as grey pixels,
   through the 0xf0000000 view; the same pixels go into the test's copy.
   Returns whether the memory held the copy (true when not asked). */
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
		bits = (BYTE *)((DWORD)bits | 0xf0000000);
		if (compare)
			for (DWORD y = 0; y < g_height && same; y++)
				same = memcmp(bits + y * pitch, g_expected + y * g_width, g_width * 4) == 0;
		long columns = right - left;
		long rows = bottom - top;
		for (long y = 0; y < rows; ++y)
		{
			for (long x = 0; x < columns; ++x)
			{
				/* the byte image: a ramp across and down */
				long value = (long)(BYTE)(x * 3 + y * 5) * scale;
				BYTE level = (BYTE)(value < 0 ? 0 : value > 255 ? 255 : value);
				DWORD pixel = (((((DWORD)level << 8) | level) << 8 | level) << 8) | level;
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

/* back_buffer_swap's end of a frame */
static void present(void)
{
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_Swap(0);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	g_frames++;
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)expected_checksum());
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
	unsigned bytes = g_width * g_height * 4;
	return port_backend_read_back_buffer(g_read, bytes) == bytes && memcmp(g_read, g_expected, bytes) == 0;
}

/* the back buffer's memory, as a lock gives it, against the copy */
static bool memory_holds_expected(void)
{
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	BYTE *bits = (BYTE *)((DWORD)locked.pBits | 0xf0000000);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp(bits + y * locked.Pitch, g_expected + y * g_width, g_width * 4) == 0;
	return same;
}

/* the front buffer's memory, as a lock gives it (the backend's image
   comes to it first), against the copy of the frame last presented */
static bool shown_holds_expected(void)
{
	D3DSurface *front = NULL;
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return false;
	D3DSurface_LockRect(front, &locked, NULL, 0);
	BYTE *bits = (BYTE *)((DWORD)locked.pBits | 0xf0000000);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp(bits + y * locked.Pitch, g_shown + y * g_width, g_width * 4) == 0;
	D3DSurface_UnlockRect(front);
	D3DResource_Release(front);
	return same;
}

/* the depth and stencil buffer as the backend holds it (its image, or the
   device's memory) against the test's copy */
static bool depth_holds_expected(void)
{
	unsigned bytes = g_width * g_height * 4;
	return port_backend_read_depth_buffer(g_read, bytes) == bytes && memcmp(g_read, g_depth_expected, bytes) == 0;
}

/* the depth buffer's memory, as a lock gives it, against the copy */
static bool depth_memory_holds_expected(void)
{
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DSurface_LockRect(g_depth, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp((BYTE *)locked.pBits + y * locked.Pitch, g_depth_expected + y * g_width, g_width * 4) == 0;
	return same;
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

/* the x87 unit's precision: 0x200 is 53 bits, what the game's threads run
   with (_control87(0x9001f, 0xfffff), game_loop.cpp), 0x300 the host's 64 */
static void x87_precision(unsigned short bits)
{
#ifdef PORT_ARM64_32
	/* ARM double operations already have 53 bits of precision. */
	(void)bits;
#else
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	word = (unsigned short)((word & ~0x300) | bits);
	__asm__ __volatile__("fldcw %0" : : "m"(word));
#endif
}

/* a fixed pseudo-random sequence (the same in every run) */
static DWORD g_seed = 20261211;

static DWORD next_random(DWORD below)
{
	g_seed = g_seed * 1664525u + 1013904223u;
	return (g_seed >> 8) % below;
}

/* 256 small clears side by side, each channel going through every byte
   value in its own order */
static void clear_every_level(DWORD top)
{
	for (DWORD i = 0; i < 256; i++)
		clear_viewport(i * 2, top, 2, 8, 0xf0, (i << 24) | ((255 - i) << 16) | (((i * 7) & 0xff) << 8) | (i ^ 0x55));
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
	bool drawing = strncmp(backend, "vulkan", 6) == 0;
	/* the backend's check: the memory is kept alongside the image */
	bool checking = drawing && strstr(backend, "checked") != NULL;
	printf("backend %s\n", backend);

	g_width = 640;
	g_height = 480;
	g_expected = (DWORD *)malloc(720 * 480 * 4);
	g_shown = (DWORD *)malloc(720 * 480 * 4);
	g_read = (unsigned char *)malloc(720 * 480 * 4);
	g_depth_expected = (DWORD *)malloc(720 * 480 * 4);
	for (DWORD i = 0; i < 720 * 480; i++)
		g_expected[i] = g_shown[i] = g_depth_expected[i] = 0;

	/* frame_buffers_create: the frame buffers */
	D3DSurface *front;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);

	TEST_CHECK("frame", "a new back buffer is black (every byte 0)", backend_holds_expected());

	/* ---- frame 1: a letterboxed picture, as the game clears it, and the
	   game's own pixels ---- */
	{
		counts before = read_counts();
		set_viewport(0, 60, 640, 360);
		clear_whole_picture();
		clear_viewport(0, 60, 640, 360, 0xf0, 0x80204060);
		counts after = read_counts();
		TEST_CHECK("frame", "the two clears were done where the backend keeps its pixels (both places with the check)",
			after.backend_clears == before.backend_clears + (drawing ? 2 : 0) &&
			after.software_clears == before.software_clears + (!drawing || checking ? 2 : 0));
		TEST_CHECK("frame", "the clear fills the viewport with the colour word and the rest stays, byte for byte",
			backend_holds_expected());
		D3DVIEWPORT8 kept;
		D3DDevice_GetViewport(&kept);
		TEST_CHECK("frame", "render_target_clear_full_screen's clear leaves the caller's viewport", kept.Y == 60 && kept.Height == 360);
		bool same = game_writes_rectangle(200, 150, 440, 330, 1, true);
		TEST_CHECK("frame", "the game reads the clear's result in the back buffer's memory (screen_overlay_draw's view)", same);
		counts locked = read_counts();
		TEST_CHECK("frame", "the image's pixels came to the memory once (drawing backend), or the memory had them",
			drawing && !checking ? locked.downloads == after.downloads + 1
				: locked.downloads == 0 && (checking || locked.uploads == 0));
		DWORD back_data = g_back->Data, front_data = front->Data;
		present();
		TEST_CHECK("frame", "the frame presented holds the clear and the game's pixels, byte for byte (the front "
			"buffer's memory)", shown_holds_expected());
		TEST_CHECK("frame", "the Swap flips: the back and front buffers exchange their memory, as texture_stage_bind_render_target "
			"follows them by the frame count's parity", g_back->Data == front_data && front->Data == back_data);
		TEST_CHECK("frame", "and the back buffer is now the other memory, black as it was made, in the backend and "
			"in the memory", backend_holds_expected() && memory_holds_expected());
	}

	/* ---- frame 2: no clear of the whole picture: what the buffer held
	   (since the flip, the frame before last's) stays outside the
	   viewport ---- */
	{
		clear_viewport(100, 50, 200, 150, 0xf0, 0x11aa22bb);
		TEST_CHECK("frame", "a clear of a smaller viewport keeps what the buffer held around it",
			backend_holds_expected());
		bool same = game_writes_rectangle(250, 100, 400, 260, 2, true);
		TEST_CHECK("frame", "the memory holds the frame before the game writes again", same);
		present();
		TEST_CHECK("frame", "the second frame, byte for byte", shown_holds_expected());
	}

	/* ---- frame 3: viewports at and past the target's edges, clears of
	   some channels, depth and stencil alone ---- */
	{
		clear_viewport(600, 440, 100, 100, 0xf0, 0xffc08040);
		TEST_CHECK("frame", "a viewport past the right and bottom edges clears up to the edges", backend_holds_expected());
		clear_viewport(700, 10, 50, 50, 0xf0, 0xffffffff);
		clear_viewport(10, 500, 50, 50, 0xf0, 0xffffffff);
		clear_viewport(20, 20, 0, 30, 0xf0, 0xffffffff);
		TEST_CHECK("frame", "a viewport outside the target, or an empty one, clears nothing", backend_holds_expected());
		counts before = read_counts();
		depth_counts depth_before = read_depth_counts();
		clear_viewport(0, 60, 640, 360, 3, 0x12345678);
		expect_depth_clear(0, 60, 640, 360, 3, 1.0f, 0);
		counts after = read_counts();
		depth_counts depth_after = read_depth_counts();
		TEST_CHECK("frame", "depth and stencil alone (flags 3) leave the colour as it is",
			backend_holds_expected() && after.uncleared == before.uncleared + 1);
		TEST_CHECK("depth", "and clear the depth buffer's viewport to depth 1 and stencil 0, where the backend keeps it",
			depth_holds_expected() &&
			depth_after.backend_clears == depth_before.backend_clears + (drawing ? 1 : 0) &&
			depth_after.software_clears == depth_before.software_clears + (!drawing || checking ? 1 : 0));
		/* render_target_clear(0x10, 0xffffff, 0.0f, 0): one channel (0x80) */
		clear_viewport(0, 60, 320, 180, 0x80, 0x00ffffff);
		clear_viewport(320, 60, 320, 180, 0x10, 0x5a000000 | 0x00a50000);
		clear_viewport(0, 240, 320, 180, 0x60, 0x00123456);
		counts masked = read_counts();
		/* round 353: with the drawing backend on, on its image through the
		   drawing pipeline of the clear's channels, with no copy back (and
		   with the check in memory too); on the headless device in memory */
		TEST_CHECK("frame", "a clear of some channels is drawn on the backend's image with no copy back (in memory too "
			"with the check), and done in memory on the headless device",
			masked.software_clears == after.software_clears + (!drawing || checking ? 3 : 0) &&
			masked.backend_clears == after.backend_clears + (drawing ? 3 : 0) && masked.downloads == after.downloads);
		bool same = game_writes_rectangle(300, 200, 340, 260, 1, true);
		TEST_CHECK("frame", "clears of one and two channels change those bytes of each pixel only", same);
		present();
		TEST_CHECK("frame", "the third frame, byte for byte", shown_holds_expected());
	}

	/* ---- frame 4: every byte value in every channel, at the host's
	   floating-point precision and at the game's ---- */
	{
		clear_whole_picture();
		clear_every_level(16);
		TEST_CHECK("frame", "256 clears: every byte value of every channel comes back as it went in",
			backend_holds_expected());
		x87_precision(0x200);
		clear_every_level(40);
		bool same = backend_holds_expected();
		x87_precision(0x300);
		TEST_CHECK("frame", "the same at the game's floating-point precision (53 bits)", same);
		game_writes_rectangle(64, 100, 576, 400, 1, false);
		present();
		TEST_CHECK("frame", "the fourth frame, byte for byte", shown_holds_expected());
		TEST_CHECK("frame", "and the back buffer holds the third again, in the backend and in the memory",
			backend_holds_expected() && memory_holds_expected());
	}

	/* ---- frame 5: the depth and stencil buffer: each part alone keeps
	   the other, viewports at and past the edges, every stencil byte and
	   a depth step for each, the game's own words in its memory, and 40
	   clears in a fixed pseudo-random order; compared at every step with
	   the backend's copy and through a lock ---- */
	{
		clear_depth(100, 100, 200, 100, 1, 0.5f, 0x77);
		TEST_CHECK("depth", "a clear of the depth alone (flag 1) keeps the stencil", depth_holds_expected());
		clear_depth(150, 120, 300, 200, 2, 0.75f, 0x5a);
		TEST_CHECK("depth", "a clear of the stencil alone (flag 2) keeps the depth", depth_holds_expected());
		clear_depth(0, 0, 64, 64, 3, 0.25f, 0xa5);
		clear_depth(600, 440, 100, 100, 3, 0.0f, 0xff);
		clear_depth(700, 10, 50, 50, 3, 0.5f, 1);
		clear_depth(20, 20, 0, 30, 3, 0.5f, 1);
		TEST_CHECK("depth", "both parts; a viewport past the edges stops at them, one outside or empty clears nothing",
			depth_holds_expected());
		/* 256 clears side by side: every stencil byte, and depths from 0
		   to 1 in 255 steps; at the host's precision and at the game's */
		for (DWORD i = 0; i < 256; i++)
			clear_depth(i * 2, 300, 2, 8, 3, (float)i / 255.0f, i);
		TEST_CHECK("depth", "256 clears: every stencil byte and 256 depths come back as the nearest 24-bit step",
			depth_holds_expected());
		x87_precision(0x200);
		for (DWORD i = 0; i < 256; i++)
			clear_depth(i * 2, 320, 2, 8, 3, 1.0f - (float)i / 300.0f, 255 - i);
		bool same = depth_holds_expected();
		x87_precision(0x300);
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
		clear_depth(320, 410, 100, 30, 1, 0.125f, 0);
		clear_depth(500, 395, 100, 30, 2, 0.0f, 0x3c);
		TEST_CHECK("depth", "the game's own words in the depth buffer's memory stay, and clear around them",
			depth_holds_expected());
		bool all_same = true;
		for (int i = 0; i < 40; i++)
		{
			DWORD x = next_random(700), y = next_random(520);
			float z = (float)next_random(0x1000001) / 16777216.0f;
			clear_depth(x, y, next_random(400), next_random(300), 1 + next_random(3), z, next_random(256));
			if (!depth_holds_expected())
				all_same = false;
		}
		TEST_CHECK("depth", "40 clears in a fixed pseudo-random order, compared after each", all_same);
		TEST_CHECK("depth", "and the depth buffer's memory holds the same, through a lock", depth_memory_holds_expected());
		/* after the lock the memory is newer: a clear goes to the image
		   with the memory's words around it */
		clear_depth(0, 0, 640, 30, 3, 1.0f, 0);
		TEST_CHECK("depth", "a clear after the lock keeps what the memory held", depth_holds_expected());
		D3DDevice_SetRenderTarget(g_back, g_depth);
		present();
		TEST_CHECK("frame", "the colour is untouched by the depth clears: the fifth frame is the third (its buffer), "
			"byte for byte", shown_holds_expected());
	}

	/* ---- the game's colour view of the depth buffer as the target
	   (frame_buffers_create's g_frame_buffer_depth_color_surface: the back buffer's words over the depth
	   buffer's data; surface_select_with_viewport's case 3), and a target the device
	   does not work on ---- */
	{
		static D3DSurface view;
		view = *g_back;
		view.Data = g_depth->Data;
		D3DDevice_SetRenderTarget(&view, NULL);
		set_viewport(0, 0, 640, 480);
		D3DDevice_Clear(0, NULL, 0xf0, 0x01020304, 1.0f, 0);
		set_viewport(8, 8, 16, 16);
		D3DDevice_Clear(0, NULL, 0xf0, 0xa1b2c3d4, 1.0f, 0);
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
		for (DWORD y = 0; y < 480; y++)
			for (DWORD x = 0; x < 640; x++)
				g_depth_expected[y * 640 + x] = (x >= 8 && x < 24 && y >= 8 && y < 24) ? 0xa1b2c3d4 : 0x01020304;
		TEST_CHECK("depth", "the depth buffer holds what the colour view cleared", depth_holds_expected());
		D3DDevice_SetRenderTarget(&view, g_depth);
		clear_depth(16, 16, 32, 32, 1, 0.5f, 0);
		TEST_CHECK("depth", "and a depth clear after it changes the depth part of those words alone",
			depth_holds_expected() && depth_memory_holds_expected());

		/* a 64 x 64 texture's level as the target (small_render_targets_create's render
		   textures, surface_select_with_viewport's targets 16, 29 and 17; round 344's
		   scratch print found the title drawing into one: the format word
		   0x06610629). Since round 346 the device works on it: swizzled,
		   in bitmap_get_swizzled_offsets's order (the column's bits on the even bits of
		   the offset, the row's on the odd ones, for a square level), so
		   a whole clear fills every word and a clear of the viewport's
		   rectangle the words the rectangle's pixels have in that order */
		D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
		counts before = read_counts();
		bool swizzled = level != NULL;
		if (level)
		{
			D3DDevice_SetRenderTarget(level, NULL);
			set_viewport(0, 0, 64, 64);
			D3DDevice_Clear(0, NULL, 0xf0, 0xff406080, 1.0f, 0);
			set_viewport(8, 4, 16, 8);
			D3DDevice_Clear(0, NULL, 0xf0, 0xffa0b0c0, 1.0f, 0);
			set_viewport(0, 0, 64, 64);
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
			for (DWORD y = 0; y < 64 && swizzled; y++)
				for (DWORD x = 0; x < 64 && swizzled; x++)
				{
					DWORD at = 0;
					for (DWORD bit = 0; bit < 6; bit++)
						at |= (((x >> bit) & 1u) << (2 * bit)) | (((y >> bit) & 1u) << (2 * bit + 1));
					bool inside = x >= 8 && x < 24 && y >= 4 && y < 12;
					swizzled = ((DWORD const *)locked.pBits)[at] == (inside ? 0xffa0b0c0u : 0xff406080u);
				}
			D3DTexture_UnlockRect(texture, 0);
		}
		counts after = read_counts();
		/* round 348: with the drawing backend on, the two clears are the
		   backend's, on its image of the level (with the check the memory
		   gets them too); the lock brings the image's pixels to the memory
		   in the swizzled order */
		TEST_CHECK("frame", "a clear of a swizzled render texture's level (small_render_targets_create's) fills it in the swizzled "
			"order, a viewport's rectangle the rectangle's own words, none of it counted as not cleared (by the "
			"drawing backend on its image when it is on)",
			level && swizzled && after.uncleared == before.uncleared &&
			after.backend_clears == before.backend_clears + (drawing ? 2 : 0) &&
			after.software_clears == before.software_clears + (!drawing || checking ? 2 : 0));
		/* small_render_targets_dispose releases a render texture's surface and the
		   texture while the surface may still be the target: a clear
		   after that must not read the surface that went */
		if (level)
			D3DResource_Release(level);
		if (texture)
			D3DResource_Release(texture);
		before = read_counts();
		D3DDevice_Clear(0, NULL, 0xf0, 0xffffffff, 1.0f, 0);
		after = read_counts();
		TEST_CHECK("frame", "a clear after its target was released draws nothing and is counted",
			after.uncleared == before.uncleared + 1 && backend_holds_expected());
		D3DDevice_SetRenderTarget(g_back, g_depth);
		present();
		TEST_CHECK("frame", "the sixth frame is the fourth again (its buffer), byte for byte", shown_holds_expected());
	}

	/* ---- memory the game hands on (stop 13): a render surface in memory
	   the texture cache lends (render_target_create_temporary's surface 18), drawn into,
	   then taken back by the cache (texture_cache_take_back_block) and written by its
	   next user. The game calls the page-protection call after each lend
	   and taking back; the drawing backend then drops its image of the
	   surface, and its pixels must never come back over what the next
	   user wrote (they did: port_vk_texture_of wrote surface 18's image
	   over the next level's tag block) ---- */
	{
		DWORD const size = 640 * 480 * 4;
		DWORD *block = (DWORD *)port_video_alloc(size, 4096);
		DWORD *elsewhere = (DWORD *)port_video_alloc(8192, 4096);
		static D3DSurface lent;
		D3DVIEWPORT8 saved;
		D3DDevice_GetViewport(&saved);
		lent = *g_back;
		lent.Data = block ? port_video_physical(block) & 0x0fffffff : 0;
		unsigned long dropped = port_vulkan_images_dropped();
		/* the cache's lend (texture_cache_borrow_memory) and the surface made in it
		   (render_target_create_temporary): no image is there yet */
		XPhysicalProtect(block, size, PAGE_READWRITE);
		XPhysicalProtect(block, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		TEST_CHECK("frame", "the lend's page-protection calls drop nothing where the backend has no image",
			block && elsewhere && port_vulkan_images_dropped() == dropped);
		D3DDevice_SetRenderTarget(&lent, NULL);
		set_viewport(0, 0, 640, 480);
		D3DDevice_Clear(0, NULL, 0xf0, 0x5a6b7c8d, 1.0f, 0);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		/* the cache takes the memory back (texture_cache_take_back_block), and its next
		   user fills it */
		XPhysicalProtect(block, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		unsigned long taken_back = port_vulkan_images_dropped();
		TEST_CHECK("frame", "the taking back's page-protection call drops the surface's image (drawing backend)",
			taken_back == dropped + (drawing ? 1 : 0));
		for (DWORD i = 0; block && i < size / 4; i++)
			block[i] = 0x13570000u + i * 2654435761u;
		D3DLOCKED_RECT locked;
		D3DSurface_LockRect(&lent, &locked, NULL, 0);
		bool kept = locked.pBits == (void *)block || locked.pBits == (void *)((DWORD)block | 0x80000000);
		for (DWORD i = 0; kept && i < size / 4; i++)
			kept = block[i] == 0x13570000u + i * 2654435761u;
		TEST_CHECK("frame", "what the memory's next user wrote stays: the image is not copied back over it", kept);
		/* a surface made in that memory again starts from what the memory
		   holds, and a change of protection elsewhere leaves its image */
		D3DDevice_SetRenderTarget(&lent, NULL);
		set_viewport(8, 8, 16, 16);
		D3DDevice_Clear(0, NULL, 0xf0, 0xa1b2c3d4, 1.0f, 0);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		XPhysicalProtect(elsewhere, 8192, PAGE_READWRITE);
		TEST_CHECK("frame", "a page-protection call over other memory leaves the image",
			port_vulkan_images_dropped() == taken_back);
		D3DSurface_LockRect(&lent, &locked, NULL, 0);
		bool again = block != NULL;
		for (DWORD y = 0; again && y < 480; y++)
			for (DWORD x = 0; again && x < 640; x++)
			{
				DWORD i = y * 640 + x;
				again = block[i] == ((x >= 8 && x < 24 && y >= 8 && y < 24) ? 0xa1b2c3d4u : 0x13570000u + i * 2654435761u);
			}
		TEST_CHECK("frame", "a surface made there again: its clear over what the memory held, through a lock", again);
		/* handed on once more (a map's block over it): its image goes */
		XPhysicalProtect(block, size, PAGE_READWRITE);
		TEST_CHECK("frame", "and handed on once more, its image goes too",
			port_vulkan_images_dropped() == taken_back + (drawing ? 1 : 0));
		D3DDevice_SetViewport(&saved);
		TEST_CHECK("frame", "the back buffer is untouched by the lent surface", backend_holds_expected());
	}

	/* ---- 40 more frames: the same calls in a fixed pseudo-random order
	   (clears of all and of some channels over viewports in, across and
	   outside the target, the whole-picture clear, the game's rectangles),
	   compared at every lock and every presentation ---- */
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
					clear_viewport(x, y, next_random(400), next_random(300), 0xf0, next_random(0x1000000) * 251u + frame);
				}
				else if (kind == 4)
				{
					DWORD flags = (1 + next_random(14)) << 4;
					DWORD x = next_random(600), y = next_random(440);
					clear_viewport(x, y, 1 + next_random(300), 1 + next_random(200), flags, next_random(0x1000000) * 253u);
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

	/* ---- render_device_configure's reset to another size: new frame buffers ---- */
	{
		parameters = present_parameters(720, 480);
		D3DDevice_Reset(&parameters);
		g_width = 720;
		for (DWORD i = 0; i < 720 * 480; i++)
			g_expected[i] = g_shown[i] = g_depth_expected[i] = 0;
		D3DDevice_SetRenderTarget(g_back, g_depth);
		TEST_CHECK("frame", "after the reset the back buffer is 720 wide and black", backend_holds_expected());
		clear_depth(0, 0, 720, 480, 3, 1.0f, 0);
		clear_depth(700, 0, 20, 480, 2, 0.0f, 0x81);
		TEST_CHECK("depth", "the new depth buffer (720 x 480) clears to its edges", depth_holds_expected());
		clear_viewport(40, 30, 640, 420, 0xf0, 0xff336699);
		bool same = game_writes_rectangle(680, 440, 720, 480, 3, true);
		TEST_CHECK("frame", "the clear and the lock on the new back buffer", same);
		present();
		TEST_CHECK("frame", "the first frame after the reset (720 x 480), byte for byte", shown_holds_expected());
		TEST_CHECK("frame", "and the back buffer after it is the other new buffer, black",
			backend_holds_expected() && memory_holds_expected());
	}

	/* ---- the totals, and the shutdown ---- */
	{
		counts total = read_counts();
		printf("counts software_clears %lu backend_clears %lu uncleared %lu uploads %lu downloads %lu frames_written %lu "
			"frames_checked %lu frames_different %lu\n",
			total.software_clears, total.backend_clears, total.uncleared, total.uploads, total.downloads,
			total.frames_written, total.frames_checked, total.frames_different);
		TEST_CHECK("frame", "the drawing backend did the whole-colour clears (it is on), or none (headless)",
			drawing ? total.backend_clears > 500 && total.uploads > 0 && (checking ? total.downloads == 0 : total.downloads > 0)
				: total.backend_clears == 0 && total.uploads == 0 && total.downloads == 0);
		TEST_CHECK("frame", "with the check, every presented frame's image was compared with the memory and none differed",
			total.frames_checked == (checking ? (unsigned long)g_frames : 0) && total.frames_different == 0);
		depth_counts depth = read_depth_counts();
		printf("depth software_clears %lu backend_clears %lu uncleared %lu checked %lu different %lu\n",
			depth.software_clears, depth.backend_clears, depth.uncleared, depth.checked, depth.different);
		TEST_CHECK("depth", "the drawing backend did the depth clears (it is on), or the memory did (headless)",
			drawing ? depth.backend_clears > 500 && depth.software_clears == (checking ? depth.backend_clears : 0)
				: depth.backend_clears == 0 && depth.software_clears > 500);
		TEST_CHECK("depth", "with the check, depth images were compared with the memory at presented frames and none differed",
			(checking ? depth.checked > 0 : depth.checked == 0) && depth.different == 0);
		D3DResource_Release(g_back);
		D3DResource_Release(front);
		D3DResource_Release(g_depth);
		D3DDevice_Release();
		TEST_CHECK("frame", "the device goes with the backend's images", D3D__pDevice == NULL);
		Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
			(D3DDevice **)&g_device);
		g_width = 720;
		for (DWORD i = 0; i < 720 * 480; i++)
			g_expected[i] = g_shown[i] = 0;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		D3DDevice_SetRenderTarget(g_back, NULL);
		clear_viewport(0, 0, 720, 480, 0xf0, 0x00000000);
		clear_viewport(1, 1, 718, 478, 0xf0, 0xfffefdfc);
		present();
		TEST_CHECK("frame", "a second device (the game creates two) clears and presents, byte for byte",
			shown_holds_expected() && backend_holds_expected() && memory_holds_expected());
		D3DResource_Release(g_back);
		D3DDevice_Release();
	}

	/* round 363: the frame file's writer thread, where it ran, took the
	   runtime's alternate signal stack first (lane 12's round 290); test.py
	   checks that it ran, with the stack, in the plain runs */
	{
		int writer = port_frame_writer_fault_stack();
		printf("thread stacks %d\n", writer);
		TEST_CHECK("D3DDevice_Swap", "the frame file's writer thread, where it ran, has the runtime's alternate "
			"signal stack (port_host_fault_stack)", writer != 0);
	}
	test_window_line();
	printf("done %d failures\n", test_failures);
	return test_end();
}
