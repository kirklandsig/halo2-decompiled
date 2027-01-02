/* port/graphics/faults_test.cpp: tests of drawing rules whose effects are hard to see in a game.
   The command-line argument selects one test. Start at main. Its parts table names the
   function for each test. set_for selects settings before the device starts.
   test.py runs all the tests on the software path and all but room, rows, wrap and half on Vulkan too.

   filter   a filter of 3 weighs four texels where a texture is magnified
   kill     alpha kill leaves a pixel untouched when the texel has zero alpha
   caster   the same for a draw into the depth buffer alone
   room     the memory the queue's lists hold, during and after long draws
   rows     a swizzled draw and its copy back age the texture cache once each
   wrap     the queue's draw numbers past 2^32
   half     and past 2^31, where a signed number turns negative
   sliver   how far thin triangles' depths and blue values stray outside their corners' ranges
   zcut     the cut at the depth range, a corner behind the eye among them
   rain     a trail across the eye keeps its width and blends only once
   blue     which product's blue goes to its register's alpha
   range    the depth clip control's three values
   sum      the final combiner's sum of two registers (V1 + R0) past 1
   self     a draw that reads its own target at other rows
   bias     a biased mark on a wall or floor stays behind a post
   nowhere  a texture coordinate that is no number is a place off the texture
   busy     textures and targets rewritten after draws are queued
   tint     four of the five vectors sent from register 81 place the tint over the whole view
   strips   a strip of quads is its quads, however its corners are given
   larger   blue drawn into a depth buffer's memory while a larger one there does the depth test
   border   the lighter way's draws into the stencil bytes have a texture's border color
   counted  with the check on, each triangle counts once if any texture stage
            has a calculated level of detail above 0.25

   Each check prints a line of test.h's; some tests also print counts or colors on "note ..." lines. */

#include "test_scenes.h"
#include "graphics_shader_internal.h"   /* combiner flags */
#include "graphics_draw_internal.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	ALPHA_KILL_ON = 4,
	CLAMP_DEPTH = 0x10
};

/* a corner at a window place (its w 1), its color and its first stage's
   coordinates */
static void corner(float x, float y, float z, DWORD color, float u, float v)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	D3DDevice_SetVertexData4f(texture_program[0].from, u, v, 0.0f, 1.0f);
	send_position(D3DVSDE_VERTEX, x, y, z, 1.0f);
}

/* a rectangle of the window, the coordinates U0, V0 to U1, V1 across it */
static void sheet(float x0, float y0, float x1, float y1, float z, DWORD color, float u0, float v0, float u1, float v1)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(x0, y0, z, color, u0, v0);
	corner(x1, y0, z, color, u1, v0);
	corner(x1, y1, z, color, u1, v1);
	corner(x0, y1, z, color, u0, v1);
	D3DDevice_End();
}

static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT];
static D3DPIXELSHADERDEF g_program;

/* Sample stage 0 and show its result from texture register T0. */
static inline __attribute__((always_inline)) void show_texture_sample(void)
{
	show_register(&g_program, MODE_FLAT, T0);
}

/* Show the interpolated vertex color from V0 without sampling a texture. */
static inline __attribute__((always_inline)) void show_vertex_color(void)
{
	show_register(&g_program, 0, V0);
}

static int start(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = 0;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL faults no device\n");
		return 0;
	}
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	return 1;
}

static void clear_all(DWORD color)
{
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, color, 1.0f, 0);
}

static void read_back(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
}

static void depth_states(DWORD test, DWORD function, DWORD write, DWORD control)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, test);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, function);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, write);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, control);
}

/* a texture of rows of 32-bit texels */
static D3DTexture *texture_of(DWORD side)
{
	return D3DDevice_CreateTexture2(side, side, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
}

/* Return a pointer to the first word in a locked row. The pitch includes padding in bytes. */
static inline __attribute__((always_inline)) DWORD *locked_row(D3DLOCKED_RECT const &locked, long y)
{
	return (DWORD *)((BYTE *)locked.pBits + y * locked.Pitch);
}

/* Fill each texel with the value for its column and row. */
template <typename Texel>
static void fill(D3DTexture *t, int side, Texel texel)
{
	D3DLOCKED_RECT r;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	for (int y = 0; y < side; y++)
		for (int x = 0; x < side; x++)
			locked_row(r, y)[x] = texel(x, y);
	D3DTexture_UnlockRect(t, 0);
}

/* ---- filter ---- */

static DWORD board_texel(int x, int y)
{
	return (x ^ y) & 1 ? 0xffffffffu : 0xff000000u;
}

static void filter_part(void)
{
	enum { ANISOTROPIC = 3 };
	static DWORD pictures[ANISOTROPIC + 1][WIDTH * HEIGHT];
	D3DTexture *t = texture_of(16);
	long point = 0, linear = 0, control = 0;
	/* Magnify the same checkerboard with point (1), linear (2) and anisotropic (3) filtering.
	   At this magnification 3 should give the same picture as 2. */
	fill(t, 16, board_texel);
	for (int filter = D3DTEXF_POINT; filter <= ANISOTROPIC; filter++)
	{
		clear_all(0xff000000);
		stage_states(filter, D3DTADDRESS_CLAMP);
		D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, filter == ANISOTROPIC ? 4 : 0);
		show_texture_sample();
		D3DDevice_SetTexture(0, t);
		sheet(100, 100, 420, 420, 0.5f, 0xffffffff, 0.5f, 0.5f, 15.5f, 15.5f);
		read_back();
		for (int i = 0; i < WIDTH * HEIGHT; i++)
			pictures[filter][i] = g_pixels[i];
	}
	for (int i = 0; i < WIDTH * HEIGHT; i++)
	{
		control += pictures[D3DTEXF_POINT][i] != pictures[D3DTEXF_LINEAR][i];
		point += pictures[ANISOTROPIC][i] != pictures[D3DTEXF_POINT][i];
		linear += pictures[ANISOTROPIC][i] != pictures[D3DTEXF_LINEAR][i];
	}
	printf("note of %d pixels: filter 1 and 2 differ at %ld, 3 and 1 at %ld, 3 and 2 at %ld\n",
		WIDTH * HEIGHT, control, point, linear);
	TEST_CHECK("filter", "control: the point and the linear filter give two pictures", control > 50000);
	TEST_CHECK("filter", "3 weighs the four texels as 2 does where the texture is magnified", linear == 0);
}

/* ---- kill, caster ---- */

static DWORD half_clear_texel(int x, int y)
{
	(void)y;
	return x < 32 ? 0x00ff0000u : 0xff00ff00u;
}

static DWORD faint_texel(int x, int y)
{
	(void)y;
	return x < 32 ? 0x00ff0000u : 0x0100ff00u;
}

/* Checks that alpha kill leaves the pixel untouched when the texel's alpha rounds to zero. */
static void kill_part(void)
{
	D3DTexture *t = texture_of(64);
	DWORD seen[2][2];
	fill(t, 64, half_clear_texel);
	/* with the blend off and on, as the pixel stage has steps of its own for each; the factors, one and
	   nothing, leave the colors as they are */
	for (int blends = 0; blends < 2; blends++)
	{
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, blends);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, PORT_BLEND_ZERO);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		for (int on = 0; on < 2; on++)
		{
			clear_all(0xff102030);
			stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
			D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, on ? ALPHA_KILL_ON : 0);
			show_texture_sample();
			D3DDevice_SetTexture(0, t);
			sheet(100, 100, 164, 164, 0.5f, 0xffffffff, 0, 0, 64, 64);
			read_back();
			seen[on][0] = g_pixels[130 * WIDTH + 110];
			seen[on][1] = g_pixels[130 * WIDTH + 150];
		}
		printf("note blend %d, texel alpha 0: off %08lx, on %08lx; alpha 1: off %08lx, on %08lx\n", blends,
			(unsigned long)seen[0][0], (unsigned long)seen[1][0], (unsigned long)seen[0][1], (unsigned long)seen[1][1]);
		TEST_CHECK("kill", "control: off, both halves are drawn", seen[0][0] == 0x00ff0000 && seen[0][1] == 0xff00ff00);
		TEST_CHECK("kill", "on, a texel of alpha 1 is drawn", seen[1][1] == 0xff00ff00);
		TEST_CHECK("kill", "on, a texel of alpha 0 leaves the pixel", seen[1][0] == 0xff102030);
	}
	/* from the middle of the last texel of alpha 0 to that of the first of
	   alpha 1 (of 255) over 100 pixels, filtered */
	fill(t, 64, faint_texel);
	clear_all(0xff102030);
	stage_states(D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, ALPHA_KILL_ON);
	D3DDevice_SetTexture(0, t);
	sheet(100, 100, 200, 164, 0.5f, 0xffffffff, 31.5f, 0, 32.5f, 64);
	read_back();
	long left = 0, last = -1;
	for (int x = 0; x < 100; x++)
		if (g_pixels[130 * WIDTH + 100 + x] == 0xff102030)
		{
			left++;
			last = x;
		}
	printf("note of 100 pixels from alpha 0 to 1 of 255: %ld left out, the last the %ldth\n", left, last);
	TEST_CHECK("kill", "on, a filtered alpha is left out where it is nearest to 0, half the way to 1", left >= 49 &&
		left <= 51 && last == left - 1);
}

static void caster_part(void)
{
	D3DTexture *t = texture_of(64);
	fill(t, 64, half_clear_texel);
	for (int kill = 0; kill < 2; kill++)
	{
		D3DLOCKED_RECT r;
		long clear = 0, full = 0;
		clear_all(0xff000000);
		stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, kill ? ALPHA_KILL_ON : 0);
		show_texture_sample();
		D3DDevice_SetTexture(0, t);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
		depth_states(1, D3DCMP_LESSEQUAL, 1, 1);
		sheet(100, 100, 420, 420, 0.25f, 0xffffffff, 0, 0, 64, 64);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		read_back();
		D3DSurface_LockRect(depth, &r, NULL, 0);
		for (int y = 110; y < 410; y++)
			for (int x = 110; x < 410; x++)
			{
				DWORD z = locked_row(r, y)[x] >> 8;
				clear += x < 255 && z != (DWORD)DEPTH_STEPS;
				full += x > 265 && z != (DWORD)DEPTH_STEPS;
			}
		D3DSurface_UnlockRect(depth);
		printf("note kill %d: depth written at %ld pixels of clear texels, %ld of the others\n", kill * ALPHA_KILL_ON, clear, full);
		TEST_CHECK("caster", kill ? "with the kill the texture's full half still casts" : "control: without the kill both halves cast",
			full == 144 * 300 && (kill || clear == 145 * 300));
		if (kill)
			TEST_CHECK("caster", "with the kill no clear texel writes a depth", clear == 0);
	}
}

/* ---- room, wrap: the queue ---- */

/* one draw of COUNT small triangles */
static void many(int count, DWORD color)
{
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < count; i++)
	{
		float x = (float)(i % 600), y = (float)(i / 600);
		corner(x, y, 0.5f, color, 0, 0);
		corner(x + 1, y, 0.5f, color, 0, 0);
		corner(x, y + 1, 0.5f, color, 0, 0);
	}
	D3DDevice_End();
}

static void room_part(void)
{
	/* Allow 16 MiB above the queue's peak limit (graphics_queue.h) and 8 MiB above its retained limit. */
	unsigned long const peak_limit = (256ul + 16) << 20;
	unsigned long const retained_limit = (128ul + 8) << 20;
	unsigned long after[2], again[2];
	long wrong = 0;
	show_vertex_color();
	clear_all(0xff000000);
	/* more long draws in a row than the queue has places (256) */
	for (int d = 0; d < 280; d++)
		many(8200, 0xff000000u + d);
	read_back();
	for (int i = 0; i < 8200; i++)
		wrong += g_pixels[(i / 600) * WIDTH + i % 600] != 0xff000000u + 279;
	port_raster_lists_bytes(after);
	for (int d = 0; d < 600; d++)
		sheet(10, 10, 40, 40, 0.5f, 0xffffffff, 0, 0, 0, 0);
	read_back();
	port_raster_lists_bytes(again);
	printf("note 280 draws of 8200 triangles: the queue's lists had %lu MB at most, %lu MB after 600 small draws\n",
		after[1] >> 20, again[0] >> 20);
	TEST_CHECK("room", "the queue's lists stay under 272 MB while long draws follow each other", after[1] <= peak_limit);
	TEST_CHECK("room", "and under 136 MB once small draws have gone round the queue", again[0] <= retained_limit);
	TEST_CHECK("room", "the last long draw's pixels are all there", wrong == 0);
}

extern "C" unsigned long port_kept_beats;  /* graphics_plan.h */

static void rows_part(void)
{
	unsigned long copies[4];
	D3DTexture *t = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DSurface *level = D3DTexture_GetSurfaceLevel2(t, 0);
	read_back();   /* The first wait enables queuing. */
	show_vertex_color();
	D3DDevice_SetRenderTarget(level, NULL);
	set_viewport(0, 0, 64, 64);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0, 1.0f, 0);
	port_calls_finish();
	unsigned long const before = port_kept_beats;
	for (int i = 0; i < 2; i++)
		sheet(0, 0, 32, 32, 0.5f, 0xff223344 + i, 0, 0, 0, 0);
	port_queued_copy_counts(copies);
	printf("note %lu copies into rows, %lu beats for two draws\n", copies[0], port_kept_beats - before);
	TEST_CHECK("rows", "two queued draws and copies back cost four beats", copies[0] == 3 && port_kept_beats - before == 4);
	TEST_CHECK("rows", "the last color reaches the swizzled texture", surface_word_at(level, 0, 0) == 0xff223345);
	D3DDevice_SetRenderTarget(back, depth);
	D3DResource_Release(level);
	D3DResource_Release(t);
}

/* ---- wrap and half ---- */

extern "C" unsigned long port_raster_queued_count;  /* graphics_queue.h */
static unsigned long boundary;

static DWORD blended_frames(void)
{
	DWORD sum = PORT_HASH32;
	seed = 88172645u;
	for (int frame = 0; frame < 3; frame++)
	{
		clear_all(0xff000000);
		for (int i = 0; i < 300; i++)
		{
			float x = (float)(next() % 200), y = (float)(next() % 160);
			sheet(x, y, x + 400, y + 300, 0.5f, 0x40000000u | (next() >> 8), 0, 0, 0, 0);
		}
		read_back();
		for (int i = 0; i < WIDTH * HEIGHT; i++)
			sum = checksum_step(sum, g_pixels[i]);
	}
	return sum;
}

/* Checks that blended draws give the same picture across the point where draw numbers
   wrap around or reach 2^31 as they do when repeated after it. */
static void wrap_part(void)
{
	DWORD across, after;
	show_vertex_color();
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	port_calls_finish();
	unsigned long const first = port_raster_queued_count;
	across = blended_frames();
	unsigned long const queued = port_raster_queued_count - first;
	printf("note first 900 draws and their clears used %lu queue entries\n", queued);
	TEST_CHECK("wrap", "the first three frames cross the queue counter boundary",
		first != boundary && queued > boundary - first);
	after = blended_frames();
	printf("note 900 blended draws across the number's end: %08lx, after it: %08lx\n", (unsigned long)across, (unsigned long)after);
	TEST_CHECK("wrap", "the draws go on across the number's end, and the picture is the one after it", across == after);
}

/* ---- sliver ---- */

static void sliver_part(void)
{
	static DWORD words[WIDTH * HEIGHT];
	show_vertex_color();
	seed = 2463534242u;
	bool const cases[] = { false, true };
	for (bool vary_w : cases)
	{
		long total = 0, colors_outside = 0, depths_outside = 0, worst_c = 0, worst_d = 0;
		long const lo = (long)(0.4f * DEPTH_STEPS), hi = (long)(0.6f * DEPTH_STEPS);
		for (int n = 0; n < 120; n++)
		{
			depth_states(1, D3DCMP_ALWAYS, 1, CLAMP_DEPTH);
			clear_all(0x00000000);
			for (int k = 0; k < 24; k++)
			{
				/* Give each triangle its own cell. Pick a point along AB and offset it
				   by 1/1024 to 1/2 pixel in each axis to make the third corner. */
				float ax = 100.0f * (k % 6) + 10.0f + (next() % 1024) / 1024.0f,
					ay = 110.0f * (k / 6) + 8.0f + (next() % 1024) / 1024.0f;
				float bx = ax + 80.0f, by = ay + (next() % 90),
					t = (next() % 1000) / 1000.0f, wide = (1 + next() % 512) / 1024.0f;
				float const xs[3] = { ax, bx, ax + (bx - ax) * t - wide }, ys[3] = { ay, by, ay + (by - ay) * t + wide };
				D3DDevice_Begin(D3DPT_TRIANGLELIST);
				for (int i = 0; i < 3; i++)
				{
					float w = vary_w ? 1.0f + i : 1.0f;
					D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xff000000u | (i == 2 ? 0x90u : 0x70u) * 0x010101u);
					send_position(D3DVSDE_VERTEX, xs[i], ys[i], (i == 2 ? 0.6f : 0.4f) * w, w);
				}
				D3DDevice_End();
			}
			read_back();
			port_backend_read_depth_buffer((unsigned char *)words, sizeof(words));
			/* how far each pixel's blue and depth lie outside its corners' */
			for (long i = 0; i < WIDTH * HEIGHT; i++)
				if (g_pixels[i] >> 24)
				{
					long c = g_pixels[i] & 0xff, d = words[i] >> 8;
					long e = c < 0x70 ? 0x70 - c : c > 0x90 ? c - 0x90 : 0;
					total++;
					colors_outside += e > 1;
					worst_c = e > worst_c ? e : worst_c;
					e = d < lo ? lo - d : d > hi ? d - hi : 0;
					depths_outside += e > (long)DEPTH_STEPS / 1000;
					worst_d = e > worst_d ? e : worst_d;
				}
		}
		printf("note %s: %ld pixels; color outside the corners' at %ld (%ld steps at most); depth more than a 1000th of the "
			"range outside at %ld (%.4f of the range at most)\n", !vary_w ? "one w" : "three ws", total, colors_outside, worst_c,
			depths_outside, (double)worst_d / DEPTH_STEPS);
		TEST_CHECK("sliver", !vary_w ? "one w: colors between the corners'" : "three ws: colors between the corners'", colors_outside == 0);
		TEST_CHECK("sliver", !vary_w ? "one w: depths between the corners'" : "three ws: depths between the corners'", depths_outside == 0);
	}
}

/* ---- zcut, range ---- */

struct clip_triangle
{
	double corners[3][3];   /* one column (x*w, y*w, w) per corner */
	double z_times_w[3];
};

/* Draw a random triangle and save its coordinates for the reference.
   Negate w at the indicated corner to put it behind the eye. Use -1 to keep all three in front. */
static inline __attribute__((always_inline)) void draw_zcut_triangle(clip_triangle &triangle, int behind_corner)
{
	float x[3], y[3], z[3], w[3];
	clear_all(0);
	for (int c = 0; c < 3; c++)
	{
		x[c] = between(100, 540);
		y[c] = between(80, 400);
		z[c] = between(-0.3f, 1.3f);
		w[c] = between(100, 4000);
		if (c == behind_corner)
			w[c] = -w[c];
	}
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int c = 0; c < 3; c++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xff406080u + c * 0x102030);
		/* Multiply before dividing here to preserve the clipping test's rounding. */
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x[c] - 320.0f) * w[c] / 320.0f, (240.0f - y[c]) * w[c] / 240.0f, z[c] * w[c],
			w[c]);
		triangle.corners[0][c] = x[c] * (double)w[c];
		triangle.corners[1][c] = y[c] * (double)w[c];
		triangle.corners[2][c] = w[c];
		triangle.z_times_w[c] = (double)(z[c] * w[c]);
	}
	D3DDevice_End();
	read_back();
}

/* Invert the corner matrix so that multiplying by (px, py, 1) gives the three corner weights. */
static inline __attribute__((always_inline)) void find_weight_matrix(double const m[3][3], double v[3][3])
{
	double const det =
		m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
		m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
		m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
		{
			int a1 = (j + 1) % 3, a2 = (j + 2) % 3, b1 = (i + 1) % 3, b2 = (i + 2) % 3;
			v[i][j] = (m[a1][b1] * m[a2][b2] - m[a1][b2] * m[a2][b1]) / det;
		}
}

struct coverage
{
	long expected_pixels, missing, extra;
};

/* Count pixels with nonnegative weights and depth in [0, 1], and both kinds of disagreement with the draw. */
static inline __attribute__((always_inline)) coverage compare_coverage(double const v[3][3], double const z_times_w[3])
{
	coverage pixels = {};
	for (int py = 0; py < HEIGHT; py++)
		for (int px = 0; px < WIDTH; px++)
		{
			double at = 0;
			int in = 1, got = g_pixels[py * WIDTH + px] != 0;
			for (int i = 0; i < 3; i++)
			{
				double b = v[i][0] * px + v[i][1] * py + v[i][2];
				in &= b >= 0;
				at += b * z_times_w[i];
			}
			in &= at >= 0 && at <= 1;
			pixels.expected_pixels += in;
			pixels.missing += in && !got;
			pixels.extra += !in && got;
		}
	return pixels;
}

/* Checks which pixels survive depth clipping with the depth clip control set to 1.
   Draws one triangle at a time, first with all corners in front of the eye and
   then with one behind it. The reference uses the corners before division by w
   to find each pixel center that lies inside the triangle, in front of the eye
   and within the depth range. A triangle fails if more than 1,000 pixels are
   missing or more than 1,000 extra pixels appear. Each group of 120 triangles
   must have more than 60 with visible pixels in the reference. */
static void zcut_part(void)
{
	show_vertex_color();
	depth_states(1, D3DCMP_ALWAYS, 1, 1);
	for (int behind = 0; behind < 2; behind++)
	{
		int wrong = 0, expected_visible = 0;
		seed = 88172645u;
		for (int n = 0; n < 120; n++)
		{
			clip_triangle triangle;
			double weights[3][3];
			draw_zcut_triangle(triangle, behind ? n % 3 : -1);
			find_weight_matrix(triangle.corners, weights);
			coverage const pixels = compare_coverage(weights, triangle.z_times_w);
			expected_visible += pixels.expected_pixels > 0;
			if (pixels.missing > 1000 || pixels.extra > 1000)
			{
				if (wrong++ < 4)
					printf("note wrong %d: %ld pixels of the triangle, %ld of them not drawn, %ld drawn outside it\n",
						n, pixels.expected_pixels, pixels.missing, pixels.extra);
			}
		}
		printf("note %s: %d of 120 wrong, %d with pixels\n",
			behind ? "a corner behind the eye" : "before the eye", wrong, expected_visible);
		TEST_CHECK("zcut", behind ? "each triangle with a corner behind the eye draws the pixels it covers (within 1,000)" :
			"each triangle before the eye draws the pixels it covers (within 1,000)", wrong == 0 && expected_visible > 60);
	}
}

/* At w = 100 the line from (380.25, -900) to (420.25, 900) reaches x = 580.25.
   The end at w = 0 has the same position there, given before division as in the game.
   The strip at y = 160 is the opposite-sign edge in the console test w_zero_len_line_strip. */
static void rain_part(void)
{
	static struct
	{
		char const *what;
		DWORD test;
		float y, x, w, front_x, front_w, z, front_z;
		int row, right;
	} const cases[] = {
		{ "rain crossing the near plane", D3DZB_USEW, 240.5f, 380.25f, -900, 420.25f, 900, 0, 0, 240, 580 },
		{ "the trail starts on the eye plane", D3DZB_USEW, 240.5f, 0, 0, 420.25f, 900, 0, 0, 240, 580 },
		{ "the console's strip goes right in row 159 alone", 0, 160, 220, -8.24472f, 420, 0.980577f, 0, 0, 159, WIDTH },
		{ "a strip crosses the eye with no depth test", 0, 240.5f, 380.25f, -900, 420.25f, 900, 0, 0, 240, WIDTH },
		{ "the strip reaches z zero", 1, 240.5f, 380.25f, -900, 420.25f, 900, -500, 400, 240, 580 },
		{ "the strip reaches the largest z", 1, 240.5f, 380.25f, -900, 420.25f, 900, -400, 500, 240, 580 }
	};
	show_vertex_color();
	D3DDevice_SetDepthClipPlanes(100, DEPTH_STEPS, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	float width = 1.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	for (auto const &c : cases)
	{
		clear_all(0x80000000);
		depth_states(c.test, D3DCMP_LESSEQUAL, 0, 1);
		bool const reverse = c.test == 1;
		D3DDevice_Begin(c.test == D3DZB_USEW ? D3DPT_LINELIST : D3DPT_LINESTRIP);
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0x80ffffff);
		if (reverse)
			set_window_vertex(c.front_x, c.y, c.front_z, c.front_w);
		if (c.w == 0)
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, 56.25f, 0, 0, 0);
		else
			set_window_vertex(c.x, c.y, c.z, c.w);
		if (!reverse)
			set_window_vertex(c.front_x, c.y, c.front_z, c.front_w);
		D3DDevice_End();
		read_back();
		int wrong = 0;
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < WIDTH; x++)
				wrong += g_pixels[y * WIDTH + x] != (y == c.row && x >= 420 && x < c.right ? 0x80808080u : 0x80000000u);
		if (wrong)
			printf("note %d pixels differ\n", wrong);
		TEST_CHECK("rain", c.what, !wrong);
	}
}

static void range_part(void)
{
	static DWORD const values[] = { 1, CLAMP_DEPTH, 0 };
	show_vertex_color();
	for (int k = 0; k < 3; k++)
	{
		long in = 0, out = 0;
		clear_all(0xff000000);
		depth_states(1, D3DCMP_ALWAYS, 1, values[k]);
		/* its z from -0.5 at the left to 1.5 at the right */
		D3DDevice_Begin(D3DPT_QUADLIST);
		corner(100, 100, -0.5f, 0xffffffff, 0, 0);
		corner(500, 100, 1.5f, 0xffffffff, 0, 0);
		corner(500, 200, 1.5f, 0xffffffff, 0, 0);
		corner(100, 200, -0.5f, 0xffffffff, 0, 0);
		D3DDevice_End();
		read_back();
		for (int y = 100; y < 200; y++)
			for (int x = 100; x < 500; x++)
				if (g_pixels[y * WIDTH + x] == 0xffffffff)
					(x >= 200 && x < 400 ? in : out)++;
		printf("note control %02lx: %ld pixels in the range, %ld outside it\n", (unsigned long)values[k], in, out);
		if (values[k] == CLAMP_DEPTH)
			TEST_CHECK("range", "0x10 holds the pixels outside the range at its ends", in == 20000 && out == 20000);
		else
			TEST_CHECK("range", values[k] ? "1 leaves out the pixels outside the range" : "0 leaves them out too (no clamp asked)",
				in > 19700 && out < 300);
	}
	/* the same with the depth test on w: a rectangle past the far plane,
	   as the sky's, over a cleared depth and over a nearer one */
	D3DDevice_SetDepthClipPlanes(100.0f, DEPTH_STEPS, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	for (int k = 0; k < 3; k++)
	{
		long past = 0, over = 0;
		clear_all(0xff000000);
		for (int far_one = 0; far_one < 2; far_one++)
		{
			float w = far_one ? 3.0e7f : 1.0e6f, left = far_one ? 100.0f : 300.0f;
			DWORD color = far_one ? 0xffffffffu : 0xff00ff00u;
			depth_states(D3DZB_USEW, D3DCMP_LESSEQUAL, !far_one, far_one ? values[k] : 0);
			D3DDevice_Begin(D3DPT_QUADLIST);
			for (int c = 0; c < 4; c++)
			{
				float x = c == 1 || c == 2 ? 500.0f : left, y = c > 1 ? 200.0f : 100.0f;
				D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
				send_position(D3DVSDE_VERTEX, x, y, 0.5f * w, w);
			}
			D3DDevice_End();
		}
		read_back();
		for (int y = 100; y < 200; y++)
			for (int x = 100; x < 500; x++)
				if (g_pixels[y * WIDTH + x] == 0xffffffff)
					(x < 300 ? past : over)++;
		printf("note control %02lx on w: %ld pixels past the far plane, %ld over a nearer one\n", (unsigned long)values[k], past, over);
		if (values[k] == CLAMP_DEPTH)
			TEST_CHECK("range", "on w, 0x10 holds what lies past the far plane at the end, behind what is nearer",
				past == 20000 && over == 0);
		else
			TEST_CHECK("range", "on w, without it what lies past the far plane is left out", past == 0 && over == 0);
	}
}

/* ---- blue, sum: the combiners ---- */

static void blue_part(void)
{
	/* Each input occupies one byte. Inverting zero gives the multiplier 1. */
	DWORD const inputs = combiner_inputs(C0, INPUT_ONE, C1, INPUT_ONE);
	/* A x B: constant 0 (blue 0x40) to r0; C x D: constant 1 (blue 0xc0) to r1 */
	static struct { DWORD bit, reg, want; char const *name; } const cases[] = {
		{ 0, R1, 0x00, "control: no bit, r1's alpha stays 0" },
		{ PORT_AB_BLUE_TO_ALPHA, R0, 0x40, "0x80000: A x B's blue in r0's alpha" },
		{ PORT_AB_BLUE_TO_ALPHA, R1, 0x00, "0x80000: r1's alpha stays 0" },
		{ PORT_CD_BLUE_TO_ALPHA, R1, 0xc0, "0x40000: C x D's blue in r1's alpha" },
		{ PORT_CD_BLUE_TO_ALPHA, R0, 0x00, "0x40000: r0's alpha stays 0 (no texture)" } };
	for (int i = 0; i < 5; i++)
	{
		DWORD got;
		clear_all(0);
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = COMBINER_FLAGS | 1;
		g_program.PSConstant0[0] = 0x11102040;
		g_program.PSConstant1[0] = 0x226080c0;
		g_program.PSRGBInputs[0] = inputs;
		g_program.PSAlphaInputs[0] = inputs | (ALPHA_INPUT * 0x01010101u);
		/* (the alpha half writes nothing: a write of its own would come after) */
		g_program.PSRGBOutputs[0] = R1 | AB_TO_R0 | cases[i].bit;
		/* the register's alpha as the color */
		g_program.PSFinalCombinerInputsABCD = ALPHA_INPUT | cases[i].reg;
		g_program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | cases[i].reg) << 8;
		D3DDevice_SetPixelShaderProgram(&g_program);
		sheet(100, 100, 300, 300, 0.5f, 0xffffffff, 0, 0, 0, 0);
		read_back();
		got = g_pixels[200 * WIDTH + 200] & 0xff;
		printf("note bit %05lx register %lx: %02lx, wanted %02lx\n", (unsigned long)cases[i].bit, (unsigned long)cases[i].reg,
			(unsigned long)got, (unsigned long)cases[i].want);
		TEST_CHECK("blue", cases[i].name, got == cases[i].want);
	}
}

/* the final combiner's RGB with these flags and inputs, a white R0 and a constant of 128/255 */
static DWORD summed(DWORD flags, DWORD abcd)
{
	clear_all(0xff000000);
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS | 1;
	g_program.PSRGBInputs[0] = combiner_inputs(V0, INPUT_ONE);
	g_program.PSRGBOutputs[0] = AB_TO_R0;
	g_program.PSFinalCombinerInputsABCD = abcd;
	g_program.PSFinalCombinerInputsEFG = (INPUT_ONE << 8) | flags;
	g_program.PSFinalCombinerConstant0 = 0xff808080;
	D3DDevice_SetPixelShaderProgram(&g_program);
	sheet(100, 100, 200, 200, 0.5f, 0xffffffff, 0, 0, 0, 0);
	read_back();
	return g_pixels[150 * WIDTH + 150] & 0xffffff;
}

static void sum_part(void)
{
	/* A is the constant (128/255). B is V1 + R0. Flag 0x40 inverts V1 from 0 to 1,
	   so the sum is 2. Adding flag 0x80 clamps it to 1 before multiplication. */
	enum { V1_PLUS_R0 = 14 };   /* PORT_REG_V1R0 in graphics_plan.h */
	DWORD const half_times_sum = combiner_inputs(C0, V1_PLUS_R0);
	DWORD const open = summed(PORT_FINAL_INVERT_V1, half_times_sum);
	DWORD const held = summed(PORT_FINAL_INVERT_V1 | PORT_FINAL_CLAMP_SUM, half_times_sum);
	DWORD const alone = summed(PORT_FINAL_INVERT_V1, combiner_inputs(0, 0, 0, V1_PLUS_R0));
	/* With the sum unclamped, its inverse should give a black pixel. */
	DWORD const inverse = summed(PORT_FINAL_INVERT_V1, combiner_inputs(C0, INVERT_INPUT | V1_PLUS_R0));
	printf("note a half times the sum: no flag %06lx, flag %06lx; the sum alone %06lx; a half times its inverse %06lx\n",
		(unsigned long)open, (unsigned long)held, (unsigned long)alone, (unsigned long)inverse);
	TEST_CHECK("sum", "control: with the flag a half times the sum is a half", held == 0x808080);
	TEST_CHECK("sum", "control: the sum alone is white", alone == 0xffffff);
	TEST_CHECK("sum", "control: its inverse is no less than 0", inverse == 0);
	TEST_CHECK("sum", "without the flag a half times 1 + 1 is 1", open == 0xffffff);
}

/* ---- nowhere ---- */

static DWORD const FAR_COORDINATE = 0xce800000u;   /* -2^30 as a float */

static DWORD dark_texel(int x, int y)
{
	return 0xff000000u | (x * 1000 + y);
}

/* Draws a square with special texture coordinates at the corners selected by each set bit in corners.
   Selected corners take the float encoded by bits for all four coordinates, except that the fourth stays 1
   for -2^30. The others take (0.5, 0.5, 0.5, 1). With vary_w set, each corner has a different position w.
   Otherwise all have w = 1. */
static void square_with(DWORD bits, int corners, bool vary_w)
{
	static float const at[4][2] = { { 100, 100 }, { 300, 100 }, { 300, 300 }, { 100, 300 } };
	union { DWORD bits; float number; } const place = { bits };
	float u = place.number;
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		bool const selected = (corners & (1 << i)) != 0;
		float const w = vary_w ? 1.0f + i * 0.75f : 1.0f;
		float const c = selected ? u : 0.5f;
		float const q = selected && bits != FAR_COORDINATE ? u : 1.0f;
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xffffffff);
		D3DDevice_SetVertexData4f(texture_program[0].from, c, c, c, q);
		send_position(D3DVSDE_VERTEX, at[i][0], at[i][1], 0.5f * w, w);
	}
	D3DDevice_End();
}

/* Clear the back buffer, draw the square of square_with and count its inner pixels with the wrong RGB.
   The parameter address is the texture's address mode. */
static long count_wrong_square_pixels(DWORD bits, int corners, bool vary_w, DWORD address, DWORD wanted)
{
	long wrong = 0;
	clear_all(0xff204060);
	stage_states(D3DTEXF_LINEAR, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0x00ffffff);
	square_with(bits, corners, vary_w);
	read_back();
	for (int y = 110; y < 290; y++)
		for (int x = 110; x < 290; x++)
			wrong += (g_pixels[y * WIDTH + x] & 0xffffff) != wanted;
	return wrong;
}

static void nowhere_part(void)
{
	enum { ALL_CORNERS = 0xf, OPPOSITE_CORNERS = 1 | 4 };
	static struct { DWORD bits; char const *name; } const kinds[] = {
		{ FAR_COORDINATE, "control: a place far off the texture" },
		{ 0x7fc00000u, "not a number" }, { 0xffc00000u, "not a number, the sign set" }, { 0x7f800000u, "infinite" },
		{ 0xff800000u, "infinite, below 0" } };
	D3DTexture *t = texture_of(16);
	fill(t, 16, dark_texel);
	show_texture_sample();
	D3DDevice_SetTexture(0, t);
	/* the picture times the texel, as the game darkens a floor with a shadow */
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, PORT_BLEND_DEST_COLOR);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, PORT_BLEND_ZERO);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
	{
		/* The white border leaves RGB unchanged. Clamping to the first texel gives black */
		DWORD const bits = kinds[k].bits;
		long const wrong_equal_w = count_wrong_square_pixels(bits, ALL_CORNERS, false, D3DTADDRESS_BORDER, 0x204060);
		long const wrong_varying_w = count_wrong_square_pixels(bits, ALL_CORNERS, true, D3DTADDRESS_BORDER, 0x204060);
		long const wrong_clamped = count_wrong_square_pixels(bits, ALL_CORNERS, true, D3DTADDRESS_CLAMP, 0);
		long const wrong_two_corners = bits == FAR_COORDINATE ? 0 :
			count_wrong_square_pixels(bits, OPPOSITE_CORNERS, true, D3DTADDRESS_BORDER, 0x204060);

		printf("note %s: pixels not left as they were: %ld at one w, %ld at four different w values, %ld with two corners of four; "
			"clamped, not the first texel's: %ld\n", kinds[k].name,
			wrong_equal_w, wrong_varying_w, wrong_two_corners, wrong_clamped);
		TEST_CHECK("nowhere", kinds[k].name,
			wrong_equal_w == 0 && wrong_varying_w == 0 && wrong_two_corners == 0 && wrong_clamped == 0);
	}
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetTexture(0, NULL);
}

/* ---- self, busy: memory read and written ---- */

enum { SIDE = 256 };

static DWORD row_texel(int x, int y)
{
	(void)x;
	return 0xff000000u | (y * 0x010101u);
}

static void self_part(void)
{
	static DWORD first[SIDE * SIDE];
	static int const shifts[] = { 0, 40, -40 };
	static char const *const same[] = { "control: its own rows, the same picture every time", "40 rows down: the same picture every time",
		"40 rows up: the same picture every time" };
	static char const *const before[] = { "control: its own rows, every pixel as it was", "40 rows down: the pixels from before the draw",
		"40 rows up: the pixels from before the draw" };
	D3DTexture *t = texture_of(SIDE);
	D3DSurface *level = D3DTexture_GetSurfaceLevel2(t, 0);
	for (int s = 0; s < 3; s++)
	{
		int apart = 0, wrong = 0;
		long worst = 0;
		for (int run = 0; run < 40; run++)
		{
			D3DLOCKED_RECT r;
			long bad = 0, other = 0;
			fill(t, SIDE, row_texel);
			D3DDevice_SetRenderTarget(level, NULL);
			set_viewport(0, 0, SIDE, SIDE);
			stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
			show_texture_sample();
			D3DDevice_SetTexture(0, t);
			sheet(48, 48, 208, 208, 0.5f, 0xffffffff, 48, 48.0f + shifts[s], 208, 208.0f + shifts[s]);
			D3DDevice_SetTexture(0, NULL);
			D3DDevice_SetRenderTarget(back, depth);
			D3DTexture_LockRect(t, 0, &r, NULL, 0);
			for (int y = 0; y < SIDE; y++)
				for (int x = 0; x < SIDE; x++)
				{
					DWORD got = locked_row(r, y)[x];
					int in = x >= 48 && x < 208 && y >= 48 && y < 208;
					bad += got != row_texel(x, in ? y + shifts[s] : y);
					if (!run)
						first[y * SIDE + x] = got;
					other += first[y * SIDE + x] != got;
				}
			D3DTexture_UnlockRect(t, 0);
			wrong += bad != 0;
			apart += other != 0;
			worst = bad > worst ? bad : worst;
		}
		printf("note shift %d: %d of 40 runs hold a pixel that is not the target's from before the draw (%ld at most), %d differ "
			"from the first run\n", shifts[s], wrong, worst, apart);
		TEST_CHECK("self", same[s], apart == 0);
		TEST_CHECK("self", before[s], wrong == 0);
	}
}

/* the pixels read back that are not of this color */
static long unlike(DWORD want)
{
	long n = 0;
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			n += g_pixels[y * WIDTH + x] != want;
	return n;
}

enum { SMALL = 128 };

/* Fill the texture with a single color through a lock. */
static void fill_busy_texture(D3DTexture *texture, DWORD color)
{
	fill(texture, SMALL, [color](int, int) { return color; });
}

/* Send twelve full-screen draws that read the bound texture. */
static void queue_texture_draws(void)
{
	for (int i = 0; i < 12; i++)
		sheet(0, 0, WIDTH, HEIGHT, 0.5f, 0xffffffff, 0, 0, SMALL, SMALL);
}

/* Return true if every pixel keeps the original color when the texture is rewritten through a lock. */
static bool rewrite_busy_texture(D3DTexture *texture, DWORD original, DWORD replacement)
{
	fill_busy_texture(texture, original);
	clear_all(0xff000000);
	stage_states(D3DTEXF_LINEAR, D3DTADDRESS_CLAMP);
	show_texture_sample();
	D3DDevice_SetTexture(0, texture);
	queue_texture_draws();
	fill_busy_texture(texture, replacement);
	read_back();
	return unlike(original) == 0;
}

/* Return true if queued draws keep the original color after the texture is released and replaced.
   The caller must have the texture bound to stage 0 with the texture sample selected for display.
   The function unbinds and releases that texture and gives the caller the new one in texture. */
static bool replace_busy_texture(D3DTexture *&texture, DWORD original, DWORD replacement)
{
	fill_busy_texture(texture, original);
	queue_texture_draws();
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release((struct D3DResource *)texture);
	texture = texture_of(SMALL);
	fill_busy_texture(texture, replacement);
	read_back();
	return unlike(original) == 0;
}

/* Return true if each strip shows the target color written just before it was sampled. */
static bool alternate_target_reads(D3DTexture *texture, D3DSurface *level, DWORD a)
{
	clear_all(0xff000000);
	for (int k = 0; k < 6; k++)
	{
		D3DDevice_SetRenderTarget(level, NULL);
		set_viewport(0, 0, SMALL, SMALL);
		show_vertex_color();
		sheet(0, 0, SMALL, SMALL, 0.5f, a + k * 0x010203, 0, 0, 0, 0);
		D3DDevice_SetRenderTarget(back, depth);
		set_viewport(0, 0, WIDTH, HEIGHT);
		show_texture_sample();
		D3DDevice_SetTexture(0, texture);
		sheet(k * 100.0f, 0, k * 100.0f + 100, HEIGHT, 0.5f, 0xffffffff, 0, 0, SMALL, SMALL);
		D3DDevice_SetTexture(0, NULL);
	}
	read_back();
	long n = 0;
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < 600; x++)
			n += g_pixels[y * WIDTH + x] != a + (x / 100) * 0x010203;
	return n == 0;
}

/* Return true if the top half holds the last draw and the bottom half the last clear. */
static bool clear_between_draws(DWORD a)
{
	show_vertex_color();
	for (int k = 0; k < 8; k++)
	{
		clear_all(0xff000000 | k);
		sheet(0, 0, WIDTH, HEIGHT / 2, 0.5f, a + k, 0, 0, 0, 0);
	}
	read_back();
	long n = 0;
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			n += g_pixels[y * WIDTH + x] != (y < HEIGHT / 2 ? a + 7 : 0xff000007);
	return n == 0;
}

static void busy_part(void)
{
	static char const *const names[4] = { "a texture written again through a lock", "a texture given back and its memory used anew",
		"a target drawn and read in turn", "clears between draws" };
	int bad[4] = { 0, 0, 0, 0 };
	for (int run = 0; run < 40; run++)
	{
		DWORD a = 0xff000000u | (run * 40503u & 0xffffff), b = a ^ 0x5a5a5a;
		D3DTexture *texture = texture_of(SMALL);
		bad[0] += !rewrite_busy_texture(texture, a, b);
		bad[1] += !replace_busy_texture(texture, a, b);
		D3DSurface *level = D3DTexture_GetSurfaceLevel2(texture, 0);
		bad[2] += !alternate_target_reads(texture, level, a);
		bad[3] += !clear_between_draws(a);
		D3DResource_Release((struct D3DResource *)level);
		D3DResource_Release((struct D3DResource *)texture);
	}
	for (int k = 0; k < 4; k++)
	{
		printf("note %s: %d of 40 runs wrong\n", names[k], bad[k]);
		TEST_CHECK("busy", names[k], bad[k] == 0);
	}
}

/* ---- bias ---- */

/* Return the wall's w at a window position. Its 1 / w runs evenly over the window. */
static float w_of(float x, float y)
{
	return 1.0f / (1.0f / 9.0e4f + (x - 100.0f) * 3.1e-8f + (y - 100.0f) * 1.7e-8f);
}

/* Draws a rectangle at the wall's depth or closer to the eye.
   The parameter nearer gives the fraction by which to reduce each corner's w.
   Zero puts the rectangle on the wall. */
static void wall(float x0, float y0, float x1, float y1, float nearer, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float w = w_of(xs[i], ys[i]) * (1.0f - nearer);
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i], 0.0f, w);
	}
	D3DDevice_End();
}

/* At the center of the view the surface is 262144 steps away. With a focal length of
   1024 pixels, 1/w grows by cot(angle)/1024 of its central value per pixel along the
   wall (x) or down the floor (y). Advance the post half a pixel along that slope. */
static void tilted_quad(bool floor, float gradient, float radius, float right, float advance, DWORD color)
{
	float const x[4] = { -radius, right, right, -radius }, y[4] = { -radius, -radius, radius, radius };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float const distance = floor ? y[i] : x[i];
		float const w = 262144.0f / (1.0f + gradient * (distance + advance));
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, 320 + x[i], 240 + y[i], 0.0f, w);
	}
	D3DDevice_End();
}

static void test_mark_at_angle(bool floor, int degrees)
{
	float const radians = degrees * (3.14159265f / 180.0f);
	float const gradient = 1.0f / (1024.0f * __builtin_tanf(radians));
	DWORD const post = 0xff00ff00, mark = 0xffff0000;
	depth_states(D3DZB_USEW, D3DCMP_LESSEQUAL, 1, 0);
	clear_all(0xff000000);
	tilted_quad(floor, gradient, 16, 16, 0, 0xff0000ff);
	tilted_quad(floor, gradient, 12, 0, 0.5f, post);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 1);
	tilted_quad(floor, gradient, 8, 8, 0, mark);
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	read_back();

	int hidden = 0, through = 0;
	for (int y = 234; y <= 246; y++)
		for (int x = 1; x <= 6; x++)
		{
			through += g_pixels[y * WIDTH + 320 - x] != post;
			hidden += g_pixels[y * WIDTH + 320 + x] != mark;
		}
	printf("note %s at %d degrees, %d mark pixels hidden, %d post pixels lost\n",
		floor ? "floor" : "wall", degrees, hidden, through);
	TEST_CHECK("bias", "the mark beats its surface and stays behind the post", !hidden && !through);
}

static void bias_part(void)
{
	long lost[2] = { 0, 0 }, all = 0, through = 0;
	show_vertex_color();
	for (int bias = 0; bias < 2; bias++)
		for (int n = 0; n < 40; n++)
		{
			/* a decal in the wall's plane, cut into other triangles; a post
			   a 50th of the way before the wall stands over its left part */
			float x = 150.3f + n * 1.7f, y = 130.6f + n * 1.3f;
			depth_states(D3DZB_USEW, D3DCMP_LESSEQUAL, 1, 0);
			clear_all(0xff000000);
			wall(100, 100, 500, 400, 0, 0xff0000ff);
			wall(x - 5, y - 5, x + 20, y + 95, 0.02f, 0xff00ff00);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, bias);
			wall(x, y, x + 101.3f, y + 90.7f, 0, 0xffff0000);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
			read_back();
			for (int py = (int)y + 2; py < (int)y + 88; py++)
				for (int px = (int)x + 2; px < (int)x + 98; px++)
				{
					DWORD got = g_pixels[py * WIDTH + px];
					if (px < (int)x + 18)
						through += got != 0xff00ff00;
					else if (px > (int)x + 22)
					{
						all += bias;
						lost[bias] += got != 0xffff0000;
					}
				}
		}
	printf("note of %ld pixels of the decal the wall it lies on hides %ld without the bias and %ld with it; %ld show through a post "
		"before it\n", all, lost[0], lost[1], through);
	TEST_CHECK("bias", "with the bias every pixel of the decal is drawn", lost[1] == 0);
	TEST_CHECK("bias", "and none where something stands before it", through == 0);

	int const angles[] = { 2, 10, 45 };
	for (int i = 0; i < 3; i++)
	{
		test_mark_at_angle(false, angles[i]);
		test_mark_at_angle(true, angles[i]);
	}
}

/* ---- tint ---- */

enum { TINT_REGISTER = 81 };

/* Loads and selects a vertex program that places screen_flash_draw's tint rectangle over the whole view.
   It transforms the corners with the first four vectors sent starting at register 81. Changing the view size
   exposes a wrong starting register or a count taken in floats instead of vectors. */
static void use_tint_program(void)
{
	static DWORD own[1 + 4 * 6];
	DWORD *words = own + 1;
	own[0] = 6u << 16;
	for (DWORD part = 0; part < 4; part++, words += 4)
	{
		/* one part of temporary 12: the dot product of v0 with one of the four */
		words[0] = 0;
		words[1] = (7u << 21) | ((TINT_REGISTER - FIRST_VERTEX_CONSTANT + part) << 13) | SELECT_XYZW;
		words[2] = (2u << 26) | (3u << 11) | (SELECT_XYZW << 17);
		words[3] = ((8u >> part) << 24) | (12u << 20);
	}
	/* Copy only the scale and center instructions. The first move would overwrite temporary 12 with v0. */
	enum { WORDS_PER_INSTRUCTION = 4 };
	DWORD end[3 * WORDS_PER_INSTRUCTION];
	own_program_end(end);
	memcpy(words, end + WORDS_PER_INSTRUCTION, 2 * WORDS_PER_INSTRUCTION * sizeof(DWORD));
	load_and_select_program(own);
}

static void tint_part(void)
{
	/* one player's view, a quarter and a half of a split screen, and the
	   whole once more */
	static short const sizes[4][2] = { { 640, 480 }, { 320, 240 }, { 640, 240 }, { 640, 480 } };
	for (int view = 0; view < 4; view++)
	{
		short const width = sizes[view][0], height = sizes[view][1];
		float scale[8] = { width * 0.5f, height * -0.5f, DEPTH_STEPS, 0.0f, width * 0.5f + 0.5f, height * 0.5f + 0.5f, 0.0f, 0.0f };
		float const constants[20] = {
			2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
			0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
			0.0f, 0.0f, 0.0f, 0.5f,
			0.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 1.0f
		};
		long in = 0, out = 0;
		clear_all(0xff000000);
		use_tint_program();
		set_viewport(0, 0, width, height);
		D3DDevice_SetVertexShaderConstant(WINDOW_SCALE_REGISTER, scale, 2);
		D3DDevice_SetVertexShaderConstant(TINT_REGISTER, constants, 5);
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = COMBINER_FLAGS | 1;
		g_program.PSFinalCombinerInputsABCD = C0;
		g_program.PSFinalCombinerInputsEFG = FINAL_ALPHA_FROM_R0;
		g_program.PSFinalCombinerConstant0 = 0xffc02010;
		D3DDevice_SetPixelShaderProgram(&g_program);
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		D3DDevice_SetVertexData2s(0, 0, 0);
		D3DDevice_SetVertexData2s(0, width, 0);
		D3DDevice_SetVertexData2s(0, width, height);
		D3DDevice_SetVertexData2s(0, 0, height);
		D3DDevice_End();
		read_back();
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < WIDTH; x++)
				if ((g_pixels[y * WIDTH + x] & 0xffffff) == 0xc02010)
					x < width && y < height ? in++ : out++;
		printf("note a view of %d x %d: %ld of its pixels tinted, %ld outside it\n", width, height, in, out);
		TEST_CHECK("tint", "the whole of the view is tinted, to its corners, and nothing beside it", in == (long)width * height && out == 0);
	}
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
}

/* ---- strips ----

   In a strip of quads each two corners after the first two make a quad with the two before them.
   The weather's drifting fog is drawn so. The strips here are random. Some have an odd corner too many,
   some lie past the view's edges or behind the eye, some name a corner twice, and they are turned either way.
   Each is drawn three ways, which must give the same picture: its triangles as a plain list, the strip
   corner after corner, and the strip through indices from a stream. */

enum { QUAD_STRIP = 9 };     /* the primitive's number, which the platform headers do not name */

/* One corner of a strip: its x, y and z, each already multiplied by w, then w, and its color. */
struct strip_vertex
{
	float place[4];
	DWORD color;
};

static void strip_corner(strip_vertex const *v)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, v->color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, v->place[0], v->place[1], v->place[2], v->place[3]);
}

enum { STRIP_CORNERS = 14, STRIP_RUNS = 48 };

struct strip_stream
{
	D3DResource header;
	/* Each attribute occupies 16 bytes, even on hosts with eight-byte longs. */
	port_attribute_entry table[PORT_VERTEX_REGISTERS];
	DWORD streams[1][PORT_STREAM_WORDS];
	strip_vertex *pool;
};

struct strip_results
{
	int by_corner_unlike, indexed_unlike, blank;
	long lit;
};

/* Prepare the stream, color program and random sequence shared by all the strips. */
static void prepare_strips(strip_stream *stream)
{
	stream->pool = (strip_vertex *)port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	/* the corners as a stream: the place as four floats in register 0, the color in register 9 */
	stream->header.Common = 1;
	stream->header.Data = (DWORD)port_video_physical(stream->pool);
	for (int i = 0; i < PORT_VERTEX_REGISTERS; i++)
		stream->table[i].format = ATTRIBUTE_EMPTY;
	stream->table[0].format = ATTRIBUTE_FLOAT4;
	stream->table[TEST_COLOR_INPUT].format = ATTRIBUTE_PACKED_COLOR;
	stream->table[TEST_COLOR_INPUT].offset = offsetof(strip_vertex, color);
	stream->streams[0][PORT_STREAM_BUFFER] = (DWORD)&stream->header;
	stream->streams[0][PORT_STREAM_STRIDE] = sizeof(strip_vertex);
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS | 1;
	g_program.PSFinalCombinerInputsABCD = V0;
	g_program.PSFinalCombinerInputsEFG = FINAL_ALPHA_FROM_R0;
	seed = 0x2f6e2b1;
}

/* Make rows of two corners down the view and the order that names them. */
static void make_strip(strip_vertex *pool, WORD *order, int count, int run)
{
	float const past = run & 1 ? 1.6f : 0.95f;
	for (int i = 0; i < STRIP_CORNERS; i++)
	{
		float const w = run % 3 == 2 && next() % 5 == 0 ? between(-0.6f, 0.4f) : between(0.5f, 3.0f);
		pool[i].place[0] = (i & 1 ? between(0.0f, past) : between(-past, 0.1f)) * w;
		pool[i].place[1] = (past - 2.0f * past * (float)(i / 2) / (float)((count - 1) / 2) + between(-0.1f, 0.1f)) * w;
		pool[i].place[2] = between(0.1f, 0.9f) * w;
		pool[i].place[3] = w;
		pool[i].color = 0xff000000u | (next() & 0xffffffu);
		order[i] = (WORD)(i > 5 && next() % 6 == 0 ? order[next() % (unsigned)i] : i);
	}
}

/* Draw each complete quad as two triangles in the reference picture. */
static void draw_strip_triangles(strip_vertex const *pool, WORD const *order, int count)
{
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i + 3 < count; i += 2)
	{
		static int const corners[6] = { 0, 1, 3, 0, 3, 2 };
		for (int k = 0; k < 6; k++)
			strip_corner(&pool[order[i + corners[k]]]);
	}
	D3DDevice_End();
}

/* Send the strip to the device one corner at a time. */
static void draw_strip_by_corner(strip_vertex const *pool, WORD const *order, int count)
{
	D3DDevice_Begin((D3DPRIMITIVETYPE)QUAD_STRIP);
	for (int i = 0; i < count; i++)
		strip_corner(&pool[order[i]]);
	D3DDevice_End();
}

/* Draw the strip through indices into the vertex stream. */
static void draw_indexed_strip(strip_stream *stream, WORD *order, int count)
{
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)stream->table, 1, (D3DSTREAM_INPUT *)stream->streams);
	D3DDevice_SetIndices(NULL, 0);
	D3DDevice_DrawIndexedVertices((D3DPRIMITIVETYPE)QUAD_STRIP, (UINT)count, order);
}

enum strip_method { TRIANGLE_LIST, STRIP_BY_CORNER, STRIP_INDEXED };

/* Read back one picture with the same starting state for all three draws. */
static void draw_strip(strip_stream *stream, WORD *order, int count, strip_method way)
{
	clear_all(0xff000000);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetPixelShaderProgram(&g_program);
	if (way == TRIANGLE_LIST)
		draw_strip_triangles(stream->pool, order, count);
	else if (way == STRIP_BY_CORNER)
		draw_strip_by_corner(stream->pool, order, count);
	else
		draw_indexed_strip(stream, order, count);
	read_back();
}

/* Compare both strip draws with the triangle list and count the nonblack pixels in that list. */
static void compare_strip(strip_stream *stream, int run, strip_results *results)
{
	static DWORD want[WIDTH * HEIGHT];
	int const count = 4 + (int)(next() % (STRIP_CORNERS - 3));
	WORD order[STRIP_CORNERS];
	long here = 0;
	make_strip(stream->pool, order, count, run);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, run % 4 == 1 ? D3DCULL_CW : run % 4 == 2 ? D3DCULL_CCW : 0);
	depth_states(run % 5 == 4 ? D3DZB_USEW : 0, D3DCMP_LESSEQUAL, 1, 0);
	draw_strip(stream, order, count, TRIANGLE_LIST);
	for (int i = 0; i < WIDTH * HEIGHT; i++)
	{
		want[i] = g_pixels[i];
		here += (want[i] & 0xffffff) != 0;
	}
	strip_method const methods[] = { STRIP_BY_CORNER, STRIP_INDEXED };
	for (strip_method way : methods)
	{
		int &mismatches = way == STRIP_BY_CORNER ? results->by_corner_unlike : results->indexed_unlike;
		long apart = 0;
		draw_strip(stream, order, count, way);
		for (int i = 0; i < WIDTH * HEIGHT; i++)
			apart += want[i] != g_pixels[i];
		if (apart && ++mismatches == 1)
			printf("note strip %d of %d corners, way %d: %ld pixels unlike\n", run, count, way, apart);
	}
	results->lit += here;
	results->blank += here == 0;
}

static void strips_by_corner_match_triangles(strip_results const *results)
{
	TEST_CHECK("strips", "strips of quads given corner after corner are their triangles as a list", !results->by_corner_unlike);
}

static void indexed_strips_match_triangles(strip_results const *results)
{
	TEST_CHECK("strips", "strips of quads through indices are too", !results->indexed_unlike);
}

/* Check that enough strips and pixels were visible for the comparisons to count. */
static void strips_cover_enough_pixels(strip_results const *results)
{
	TEST_CHECK("strips", "the strips are to be seen", results->blank < STRIP_RUNS / 4 && results->lit > STRIP_RUNS * 10000l);
}

/* Check the two ways of drawing quad strips against the same set of triangle lists. */
static void strips_part(void)
{
	static strip_stream stream;
	strip_results results = {};
	prepare_strips(&stream);
	for (int run = 0; run < STRIP_RUNS; run++)
		compare_strip(&stream, run, &results);
	printf("note %d strips, %ld pixels, %d with none\n", STRIP_RUNS, results.lit, results.blank);
	strips_by_corner_match_triangles(&results);
	indexed_strips_match_triangles(&results);
	strips_cover_enough_pixels(&results);
}

/* ---- larger, border, counted: a depth buffer drawn into as a color target ---- */

/* a rectangle of pixels, up to its right and bottom edge and without them */
struct pixel_rectangle { long left, top, right, bottom; };

/* the rectangle drawn in one color, both coordinates of its texture from FROM to TO */
static void sheet_over(pixel_rectangle const &r, DWORD color, float from, float to)
{
	sheet((float)r.left, (float)r.top, (float)r.right, (float)r.bottom, 0.5f, color, from, from, to, to);
}

/* Write only blue, the stencil byte, as the game does for fog coverage. Leave depth unchanged.
   This test enables the depth test with D3DCMP_ALWAYS. The game disables it. */
static void coverage_states(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1);
	depth_states(1, D3DCMP_ALWAYS, 0, 1);
}

/* how many of a target's pixels have another word than INSIDE within the rectangle and OUTSIDE round it */
static long words_unlike(D3DSurface *surface, DWORD wide, DWORD high, pixel_rectangle const &within, DWORD inside,
	DWORD outside)
{
	D3DLOCKED_RECT r;
	long wrong = 0;
	D3DSurface_LockRect(surface, &r, NULL, 0);
	for (long y = 0; y < (long)high; y++)
		for (long x = 0; x < (long)wide; x++)
		{
			bool const in = x >= within.left && x < within.right && y >= within.top && y < within.bottom;
			wrong += locked_row(r, y)[x] != (in ? inside : outside);
		}
	D3DSurface_UnlockRect(surface);
	return wrong;
}

/* Check that blue writes follow the color target's row length.
   The target reuses the small depth buffer's memory and dimensions.
   The draw uses a larger depth buffer in the same memory, with longer rows. */
static void larger_part(void)
{
	enum { WIDE = 320, HIGH = 240 };
	static pixel_rectangle const drawn = { 40, 60, 120, 100 };
	DWORD const memory = port_video_physical(port_video_alloc(WIDTH * HEIGHT * sizeof(DWORD), PORT_VIDEO_PAGE));
	DWORD const picture_memory = port_video_physical(port_video_alloc(WIDE * HIGH * sizeof(DWORD), PORT_VIDEO_PAGE));
	D3DSurface picture, small_depth, target, large_depth;
	surface_at(&picture, picture_memory, COLOR_SURFACE, WIDE, HIGH);
	surface_at(&small_depth, memory, DEPTH_SURFACE, WIDE, HIGH);
	surface_at(&target, memory, COLOR_SURFACE, WIDE, HIGH);
	surface_at(&large_depth, memory, DEPTH_SURFACE, WIDTH, HEIGHT);
	D3DDevice_SetRenderTarget(&picture, &small_depth);
	set_viewport(0, 0, WIDE, HIGH);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 7);
	D3DDevice_SetRenderTarget(&target, &large_depth);
	set_viewport(0, 0, WIDE, HIGH);
	show_vertex_color();
	coverage_states();
	sheet_over(drawn, 0xff0000c8, 0, 1);
	D3DDevice_SetRenderTarget(back, depth);
	long const wrong = words_unlike(&target, WIDE, HIGH, drawn, 0xffffffc8, 0xffffff07);
	printf("note %ld pixels unlike\n", wrong);
	TEST_CHECK("larger", "blue goes to the target's own pixels where the depth buffer over them is larger", wrong == 0);
}

/* Draws a textured rectangle into the stencil bytes of the picture's depth
   buffer. Both texture coordinates run from FROM to TO. Returns true if the
   stencil byte equals BYTE inside the rectangle and 7 outside it, and every
   depth stays at its clear value. */
static bool coverage_is(D3DTexture *t, float from, float to, DWORD byte)
{
	static pixel_rectangle const drawn = { 100, 120, 116, 136 };
	D3DSurface target;
	clear_all(0xff000000);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 7);
	surface_at(&target, depth->Data, COLOR_SURFACE, WIDTH, HEIGHT);
	D3DDevice_SetRenderTarget(&target, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	show_texture_sample();
	D3DDevice_SetTexture(0, t);
	coverage_states();
	sheet_over(drawn, 0xffffffff, from, to);
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderTarget(back, depth);
	return words_unlike(depth, WIDTH, HEIGHT, drawn, 0xffffff00 | byte, 0xffffff07) == 0;
}

/* Check that sampling outside the texture writes the border color's blue byte to the stencil.
   The texture stores pairs of bytes in rows. The card holds them as floats. */
static void border_part(void)
{
	D3DFORMAT const PAIRS_IN_ROWS = (D3DFORMAT)0x17;
	D3DTexture *t = D3DDevice_CreateTexture2(8, 8, 1, 1, 0, PAIRS_IN_ROWS, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT r;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	memset(r.pBits, 0, r.Pitch * 8);
	D3DTexture_UnlockRect(t, 0);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_BORDER);
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff2060a0);
	bool const same = coverage_is(t, -40, -20, 0xa0);
	TEST_CHECK("border", "a texture read beside its edge gives the stencil bytes its border's blue", same);
}

static void counted_part(void)
{
	enum { LEVELS = 6 };
	D3DTexture *t = D3DDevice_CreateTexture2(32, 32, 1, LEVELS, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	for (int level = 0; level < LEVELS; level++)
	{
		D3DLOCKED_RECT r;
		D3DTexture_LockRect(t, level, &r, NULL, 0);
		memset(r.pBits, 0x33, (32 >> level) * (32 >> level) * 4);
		D3DTexture_UnlockRect(t, level);
	}
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
	unsigned long const before = port_pixel_past_level0_count();
	bool const drawn = coverage_is(t, 0, 1, 0x33);
	unsigned long const more = port_pixel_past_level0_count() - before;
	printf("note %lu triangles counted past level 0\n", more);
	TEST_CHECK("counted", "a texture half as large on the screen covers its square", drawn);
	TEST_CHECK("counted", "and its two triangles are counted once each", more == 2);
}

/* the settings that a part needs, before the device is there */
static void set_for(char const *part)
{
	if (!strcmp(part, "rows"))
	{
		setenv("HALO2_PORT_RASTER_QUEUE", "1", 1);
		setenv("HALO2_PORT_SWIZZLED_QUEUE", "1", 1);
	}
	/* Start 400 entries before the boundary. The queue ignores a new starting
	   number once its threads start.
	   Keep the 900 rectangles separate so the first three frames cross it. */
	if (!strcmp(part, "wrap") || !strcmp(part, "half"))
	{
		setenv("HALO2_PORT_RASTER_JOIN", "0", 1);
		boundary = part[0] == 'w' ? 0ul : 0x80000000ul;
		port_raster_number_from(boundary - 400);
	}
	if (!strcmp(part, "border"))
		setenv("HALO2_PORT_VULKAN_LIGHT", "1", 1);
	if (!strcmp(part, "counted"))
	{
		setenv("HALO2_PORT_GRAPHICS_CHECK", "1", 1);
		setenv("HALO2_PORT_RASTER_COUNTS", "1", 1);
	}
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	static struct { char const *name; void (*run)(void); } const parts[] = {
		{ "filter", filter_part },
		{ "kill", kill_part },
		{ "caster", caster_part },
		{ "room", room_part },
		{ "rows", rows_part },
		{ "wrap", wrap_part },
		{ "half", wrap_part },
		{ "sliver", sliver_part },
		{ "zcut", zcut_part },
		{ "rain", rain_part },
		{ "blue", blue_part },
		{ "range", range_part },
		{ "sum", sum_part },
		{ "self", self_part },
		{ "bias", bias_part },
		{ "nowhere", nowhere_part },
		{ "busy", busy_part },
		{ "tint", tint_part },
		{ "strips", strips_part },
		{ "larger", larger_part },
		{ "border", border_part },
		{ "counted", counted_part }
	};
	set_for(part);
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	{
		unsigned i;
		for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
			if (!strcmp(part, parts[i].name))
			{
				parts[i].run();
				break;
			}
		if (i == sizeof(parts) / sizeof(parts[0]))
			TEST_CHECK("faults", "the program's word names a part", 0);
	}
	printf("done %d\n", test_failures);
	return test_end();
}
