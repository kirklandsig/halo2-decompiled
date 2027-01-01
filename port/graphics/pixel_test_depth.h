/* port/graphics/pixel_test_depth.h tests depth stored as w, visibility counts, depth offsets, writes to the
   stencil byte through a color target, a surface's later layers laid nearer than it (HALO2_PORT_LAYERS_NEARER)
   and the sky in split-screen views.
   Start at draw_depth_frame at the end. The visibility tests use the depth buffer left by the earlier draws.
   The stencil test and the test of a surface's layers each clear the frame. The sky test clears it again and draws both
   views. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_DEPTH_H
#define PORT_GRAPHICS_PIXEL_TEST_DEPTH_H

#include "pixel_test.h"

/* Clear the frame and set the states of the game's 3D draws, with the depth test on w. A depth word then holds w itself,
   as the clip planes reach to its last step (16777215, as depth_range_apply_parameters sets them). The vertex program is the
   test's own and ends as the game's do (own_program_tail). Each corner is given before the division, with the w the
   test wants there */
static void set_depth_states(void)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
	set_text_registers(1.0f, 1.0f);
	load_own_program(NULL, 0);
	plain_program(0, VERTEX_COLOR_REGISTER);
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetDepthClipPlanes(100.0f, DEPTH_STEPS, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
}

static void test_nearest_and_equal_pass(void)
{
	/* far, nearer, then farther than both: the nearest wins wherever they meet */
	quad(40, 40, 200, 140, 4000, 4000, 0xffc02020);
	quad(120, 80, 280, 180, 2000, 2000, 0xff20c020);
	quad(20, 20, 300, 200, 6000, 6000, 0xff2020c0);
	expect_rectangle(20, 20, 300, 200, 0xffffffffu, 0xff2020c0);
	expect_rectangle(40, 40, 200, 140, 0xffffffffu, 0xffc02020);
	expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xff20c020);
	TEST_CHECK("pixel", "the depth test (w, less or equal, written): the nearest of three quads wins wherever they "
		"meet, drawn far, near, farther", drawn_as_expected());
	/* a second pass over the same corners under the equal test, writing no depth, as the game draws a surface's
	   later passes */
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	quad(120, 80, 280, 180, 2000, 2000, 0xffe0e020);
	quad(20, 20, 300, 200, 5999, 5999, 0xffffffff);
	expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xffe0e020);
	TEST_CHECK("pixel", "a second pass with the equal test over the same corners draws exactly the first pass's "
		"visible pixels; another depth draws none", drawn_as_expected());
}

/* The word at a pixel is at y * g_width + x. */
typedef DWORD depth_buffer[g_width * g_height];
static depth_buffer g_depth_words;

/* Return true if the backend supplied the entire depth buffer, including the stencil bytes. */
static bool read_depth_words(depth_buffer &words = g_depth_words)
{
	return port_backend_read_depth_buffer((unsigned char *)words, sizeof(words)) == sizeof(words);
}

/* Return true if every word in the rectangle matches. Report only the first mismatch. */
static bool words_are(long x0, long y0, long x1, long y1, DWORD word)
{
	for (long y = y0; y < y1; y++)
		for (long x = x0; x < x1; x++)
		{
			DWORD const got = g_depth_words[y * (long)g_width + x];
			if (got != word)
			{
				printf("depth word at %ld %ld: %08lx, not %08lx\n", x, y, (unsigned long)got, (unsigned long)word);
				return false;
			}
		}
	return true;
}

/* Draw a triangle across the near plane and mark the trapezoid left after clipping.
   A and B form the left edge at w 2000. C lies behind the eye at w -100.
   The edge AC reaches the near plane (w 100) at P = (340, 400), and BC at (340, 440).
   No pixel center lies on an edge. */
static inline __attribute__((always_inline)) void draw_near_plane_triangle(void)
{
	float const left = 300.0f, top_y = 409.5f, bottom_y = 430.5f;
	float const front_w = 2000.0f, near_w = 100.0f, behind_w = -100.0f;
	float a[4], p[4];
	place_in_window(a, left, top_y, 0.0f, front_w);
	place_in_window(p, 340.0f, 400.0f, 0.0f, near_w);
	/* P is this fraction of the way from A to C before division by w. */
	float const fraction = (near_w - front_w) / (behind_w - front_w);
	float const cx = a[0] + (p[0] - a[0]) / fraction, cy = a[1] + (p[1] - a[1]) / fraction;
	DWORD const color = 0xff80c040;
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	corner(left, top_y, front_w, color);
	corner(left, bottom_y, front_w, color);
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, cx, cy, 0.0f, behind_w);
	D3DDevice_End();
	for (long row = 395; row < 446; row++)
		for (long column = 295; column < 346; column++)
		{
			float x = (float)column + 0.5f, y = (float)row + 0.5f;
			float top = top_y - (x - left) * 9.5f / 40.0f, bottom = bottom_y + (x - left) * 9.5f / 40.0f;
			if (x > left && x < 340.0f && y > top && y < bottom)
				expect_pixel(column, row, 0xffffffffu, color);
		}
}

/* Return true if the flat quads, clear areas and clipped triangle have the expected depths. */
static bool depth_samples_match(void)
{
	if (!read_depth_words())
		return false;
	/* the word at a pixel of each visible flat quad, and the clear's outside them and where nothing may be drawn */
	struct check { long x, y; DWORD word; } const checks[] = {
		{ 10, 10, CLEARED_DEPTH }, { 30, 30, 6000u << 8 }, { 60, 60, 4000u << 8 }, { 150, 100, 2000u << 8 },
		{ 260, 320, 3000u << 8 }, { 450, 330, CLEARED_DEPTH }, { 560, 330, CLEARED_DEPTH }, { 450, 430, CLEARED_DEPTH },
		{ 20, 420, CLEARED_DEPTH } };
	for (check const &sample : checks)
		if (!words_are(sample.x, sample.y, sample.x + 1, sample.y + 1, sample.word))
			return false;
	/* in the cut triangle, w between the near plane and 2000 */
	DWORD const w = g_depth_words[420 * g_width + 320] >> 8;
	return w > 100 && w < 2000;
}

/* Check depth interpolation across a quad, clipping at both depth planes and the depth words read back.
   The test interpolates 1/w across the screen. A quad with w from 1000 at the left edge to 9000 at the
   right crosses a flat quad at w 3000 three quarters of the way across. Interpolating w itself would
   put the crossing one quarter of the way across. */
static void test_depth_across_quads(void)
{
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(100, 300, 300, 360, 3000, 3000, 0xff20c0c0);
	quad(100, 300, 300, 360, 1000, 9000, 0xffc020c0);
	expect_rectangle(100, 300, 250, 360, 0xffffffffu, 0xffc020c0);
	expect_rectangle(250, 300, 300, 360, 0xffffffffu, 0xff20c0c0);
	/* one beyond the far plane, one nearer than the near plane: not drawn */
	quad(400, 300, 500, 360, 20000000.0f, 20000000.0f, 0xffffffff);
	quad(520, 300, 600, 360, 50, 50, 0xffffffff);
	draw_near_plane_triangle();
	TEST_CHECK("pixel", "w weighed through its reciprocal across a slanted quad; w beyond the depth clip planes draws "
		"nothing; a triangle across the near plane is cut where its w reaches it", drawn_as_expected("depth"));
	TEST_CHECK("pixel", "the depth words hold w (24 bits above the stencil byte) where the test wrote it, the clear "
		"elsewhere", depth_samples_match());
}

struct visibility_test
{
	DWORD index;
	long x0, y0, x1, y1;
	float w;
	bool stencil;
	UINT expected;
};

/* Count the pixels that pass the quad's tests and return whether the device ended the test with S_OK. */
static inline __attribute__((always_inline)) bool issue_visibility_test(visibility_test const &test)
{
	if (test.stencil)
	{
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
	}
	begin_pixel_count(PORT_LOAD(void *, D3D__pDevice));
	quad((float)test.x0, (float)test.y0, (float)test.x1, (float)test.y1, test.w, test.w, 0xffffffff);
	bool const ended = D3DDevice_EndVisibilityTest(test.index) == S_OK;
	if (test.stencil)
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	return ended;
}

/* Read both results in reverse order and report every wrong count or failed read. */
static void check_visibility_results(visibility_test const tests[2])
{
	bool counted = true;
	for (int t = 1; t >= 0; t--)
	{
		UINT pixels = 0;
		ULONGLONG timestamp = 0;
		HRESULT status = D3DDevice_GetVisibilityTestResult(tests[t].index, &pixels, &timestamp);
		if (status != S_OK || pixels != tests[t].expected)
		{
			printf("visibility test %lu: %08lx, %u pixels, not %u\n", (unsigned long)tests[t].index,
				(unsigned long)status, pixels, tests[t].expected);
			counted = false;
		}
	}
	TEST_CHECK("pixel", "each visibility test's result is the pixels its draw passed the depth test with (60,800 "
		"and, with the stencil on, 2,800), read in the other order than they ended; a draw after the end adds none", counted);
}

/* Check that both visibility tests end and both results are read.
   A card that counts exactly must issue at least two queries and read every one without loss.
   Without such a card or without the backend, no query should be issued.
   When port_vulkan_checking() is true, the software path also counts and both paths must agree. */
static void check_visibility_counts(unsigned long const before[PORT_VISIBILITY_COUNTS])
{
	/* In the order returned by port_visibility_counts in graphics_visibility.c. */
	enum
	{
		TESTS_ENDED, RESULTS_READ, DISAGREEMENTS, LARGEST_DIFFERENCE, QUERIES_MADE, QUERIES_READ, COUNTS_LOST
	};
	unsigned long after[PORT_VISIBILITY_COUNTS];
	port_visibility_counts(after);
	unsigned long const made = after[QUERIES_MADE] - before[QUERIES_MADE];
	unsigned long const read = after[QUERIES_READ] - before[QUERIES_READ];
	bool const backend_counted = g_counting ?
		made >= 2 && read == made && after[COUNTS_LOST] == before[COUNTS_LOST] : made == 0;
	TEST_CHECK("pixel", g_counting ? "the backend counted the tests' pixels with host queries, every one read and none "
		"lost; with the check the two paths' counts are the same" : "without the backend, or a card that counts "
		"exactly, no query is made",
		backend_counted && after[DISAGREEMENTS] == before[DISAGREEMENTS] &&
		after[TESTS_ENDED] - before[TESTS_ENDED] == 2 && after[RESULTS_READ] - before[RESULTS_READ] == 2);
	printf("visibility tests: %lu ended, %lu read, %lu different (largest %lu), queries %lu made %lu read %lu "
		"lost\n", after[TESTS_ENDED], after[RESULTS_READ], after[DISAGREEMENTS], after[LARGEST_DIFFERENCE],
		after[QUERIES_MADE], after[QUERIES_READ], after[COUNTS_LOST]);
}

/* ZPass_pixel_count on the console leaves 1,024 depth marks for a sprite with half its texels transparent,
   512 with the alpha test on. Use two solid quads here to test the count independently of sprite sampling.
   Half of each quad lies beyond the right edge. Color and depth writes are still off. */
static void test_clipped_alpha_count(void)
{
	float const left = (float)g_width - 16, right = left + 32;
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 127);
	for (DWORD enabled = 0; enabled < 2; enabled++)
	{
		UINT pixels = 0;
		ULONGLONG timestamp = 0;
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, enabled);
		begin_pixel_count(PORT_LOAD(void *, D3D__pDevice));
		quad(left, 0, right, 32, 1000, 1000, 0x00ffffff);
		quad(left, 32, right, 64, 1000, 1000, 0xffffffff);
		bool const read = D3DDevice_EndVisibilityTest(0) == S_OK &&
			D3DDevice_GetVisibilityTestResult(0, &pixels, &timestamp) == S_OK;
		TEST_CHECK("pixel", enabled ? "only the opaque half counts after the alpha test" :
			"the transparent half counts too without the alpha test", read && pixels == (enabled ? 512u : 1024u));
	}
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
}

/* Two visibility tests over this depth buffer, as visibility_slots_draw makes them: the count cleared and begun by two
   words in the push buffer, the slot's draw, the end with the index slot * 3 + set, and the result read later. No draw
   writes a color or a depth.

   The first uses lens_flare_draw_test_quad's depth test over 0, 0 to 320, 240 at w 3000. It passes everywhere but
   over the 160 x 100 pixels at w 2000: 76,800 - 16,000 = 60,800 pixels.
   The second also uses water_draw_visibility_quad's stencil test (always, replaced by 0) over 100, 60 to 200,
   120 at w 3500. It lies before the quad at w 4000, but behind the one at w 2000 in 120, 80 to 200, 120: 6,000 - 3,200
   = 2,800 pixels. Then test_clipped_alpha_count runs two more tests at index 0. */
static void test_visibility_tests(void)
{
	static depth_buffer depth_before;
	visibility_test const tests[] = {
		{ 4 * 3 + 1, 0, 0, 320, 240, 3000.0f, false, 60800 },
		{ 7 * 3 + 2, 100, 60, 200, 120, 3500.0f, true, 2800 } };
	unsigned long before[PORT_VISIBILITY_COUNTS];
	port_visibility_counts(before);
	bool const read_before = read_depth_words(depth_before);
	bool ended = true;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	for (visibility_test const &test : tests)
		if (!issue_visibility_test(test))
			ended = false;
	/* a draw after the end counts for no test */
	quad(0, 0, 320, 240, 3000.0f, 3000.0f, 0xffffffff);
	TEST_CHECK("pixel", "the visibility tests end with S_OK", ended);
	check_visibility_results(tests);
	bool const depth_kept = read_before && read_depth_words() &&
		memcmp(depth_before, g_depth_words, sizeof(depth_before)) == 0;
	TEST_CHECK("pixel", "the visibility tests' draws (no color, no depth write) leave every pixel and depth word "
		"as it was", depth_kept && drawn_as_expected());
	check_visibility_counts(before);
	test_clipped_alpha_count();
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
}

/* The w at a column of a floor from w 4000 at column 340 to 12000 at 620: 1/w runs evenly across the screen */
static float slanted_floor_w(float x)
{
	float const along = (x - 340.0f) / 280.0f;
	return 1.0f / (1.0f / 4000.0f + along * (1.0f / 12000.0f - 1.0f / 4000.0f));
}

/* Check the depth offset on w in three ways: with marks behind one floor, to the step over floors at five w, and with a
   mark in the plane of a slanted floor.
   A mark is drawn on a surface as decal_layer_set_render_state does it: the depth test on w, no depth written, and the depth
   offset on at -200.0 with the slope 0.0, so that the mark is tested 200 steps of the depth word nearer than it lies.
   Over a floor at w 6000 a mark 150 steps behind it is drawn and one 250 steps behind is not; with the offset off the
   first is not drawn either */
static void test_depth_offset(void)
{
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(340, 20, 620, 120, 6000, 6000, 0xff303030);
	expect_rectangle(340, 20, 620, 120, 0xffffffffu, 0xff303030);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	set_depth_offset(-200.0f, 0.0f);
	quad(350, 30, 430, 110, 6150, 6150, 0xffd0a020);
	expect_rectangle(350, 30, 430, 110, 0xffffffffu, 0xffd0a020);
	quad(440, 30, 520, 110, 6250, 6250, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	quad(530, 30, 610, 110, 6150, 6150, 0xffffffff);
	TEST_CHECK("pixel", "the depth offset with the depth test on w (decal_layer_set_render_state: -200.0, the slope "
		"0.0): what lies 150 steps behind a surface is drawn on it, but not once the offset is off, and what lies "
		"250 behind is not", drawn_as_expected("depth offset on w"));
	/* the offset is exact to the step, near and far, on both depth formats: over floors at five w a mark 200 steps
	   behind is drawn, as its word is then the floor's, and one 201 behind is not. (No floor lies past w 2^22, where a
	   float's reciprocal of a reciprocal is no longer exact to a step) */
	static float const floors[5] = { 300, 6000, 70000, 1000003, 4000000 };
	for (int i = 0; i < 5; i++)
	{
		float const w = floors[i];
		int const x = 340 + 56 * i;
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		quad(x, 20, x + 56, 120, w, w, 0xff505050);
		expect_rectangle(x, 20, x + 56, 120, 0xffffffffu, 0xff505050);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
		quad(x + 4, 24, x + 52, 64, w + 200, w + 200, 0xffd0a020);
		expect_rectangle(x + 4, 24, x + 52, 64, 0xffffffffu, 0xffd0a020);
		quad(x + 4, 70, x + 52, 110, w + 201, w + 201, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	}
	TEST_CHECK("pixel", "the depth offset of -200.0 on w is 200 steps of the depth word, to the step, over floors at "
		"five w: a mark 200 steps behind is drawn, one 201 behind is not", drawn_as_expected("200 steps"));
	/* a mark in the plane of a slanted floor, from other corners than the floor's: at some pixels the two depths are a
	   last bit apart, either way, and with the offset on every pixel of the mark is drawn all the same */
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(340, 140, 620, 250, 4000, 12000, 0xff404040);
	expect_rectangle(340, 140, 620, 250, 0xffffffffu, 0xff404040);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	quad(377, 150, 583, 240, slanted_floor_w(377.0f), slanted_floor_w(583.0f), 0xff20a0d0);
	expect_rectangle(377, 150, 583, 240, 0xffffffffu, 0xff20a0d0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	TEST_CHECK("pixel", "a mark in its surface's own plane, from other corners, is drawn at every pixel with the "
		"depth offset on w", drawn_as_expected("mark in the plane"));
}

/* Use the depth buffer's memory for the color target and put its header in stencil_target. The depth buffer stays
   in use for the depth test. Only blue is written, which is the stencil byte, and no depth. The game does this for its
   fog's coverage (_render_target_depth_as_color, k_color_write_blue). */
static void select_stencil_target(D3DSurface *stencil_target)
{
	memcpy(stencil_target, g_depth, sizeof(*stencil_target));
	stencil_target->Format = COLOR_SURFACE;
	D3DDevice_SetRenderTarget(stencil_target, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_BLUE);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
}

/* Restore the back buffer and enable all four color channels. */
static void select_color_target(void)
{
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
}

/* Check that blue drawn into the depth buffer's memory becomes its stencil byte and changes no depth.
   When the view has depth groups and the game draws the fog sheets late, it saves their coverage
   in the stencil byte.
   It first writes the coverage across the view (fog_sheets_depth_begin). For each part of a camouflaged
   figure, it multiplies the new coverage by the stored coverage where the stored depth equals the part's depth.
   Check that the stencil test reads the resulting bytes and that a partial clear between draws affects
   only the bytes inside the cleared rectangle. */
static void test_stencils_drawn_as_colors(void)
{
	static D3DSurface stencil_target;
	unsigned long before[PORT_BACKEND_COUNTS], after[PORT_BACKEND_COUNTS];
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 7);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(100, 100, 300, 200, 3000, 3000, 0xff305070);
	expect_rectangle(100, 100, 300, 200, 0xffffffffu, 0xff305070);
	port_backend_counts(before);
	/* behind the wall at w 3000: the coverage goes round it */
	select_stencil_target(&stencil_target);
	quad(50, 50, 400, 300, 5000, 5000, 0xffffff80);
	/* at the wall's own depth: over its right half as it is (0xc8), then over a part of that times what is there
	   (0xc8 * 0x33 / 0xff = 0x28) */
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
	quad(200, 100, 300, 200, 3000, 3000, 0xff0000c8);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, PORT_BLEND_DEST_COLOR);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, PORT_BLEND_ZERO);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	quad(250, 100, 300, 200, 3000, 3000, 0xffffff33);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	/* the stencil test on the picture, where those bytes are 0x80 and not 0 */
	select_color_target();
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 0x80);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xff);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xff);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
	quad(0, 0, 640, 80, 1000, 1000, 0xff60c060);
	expect_rectangle(50, 50, 400, 80, 0xffffffffu, 0xff60c060);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	/* a clear of some stencils, with the bytes drawn into before it and after */
	select_stencil_target(&stencil_target);
	quad(420, 50, 520, 150, 1000, 1000, 0xff000011);
	select_color_target();
	set_viewport(440, 70, 60, 60);
	D3DDevice_Clear(0, NULL, CLEAR_STENCIL, 0, 1.0f, 0x22);
	select_stencil_target(&stencil_target);
	quad(460, 90, 480, 110, 1000, 1000, 0xff000033);
	select_color_target();
	port_backend_counts(after);
	bool words = read_depth_words();
	DWORD const wall = 3000u << 8;
	words = words && words_are(0, 0, 640, 50, CLEARED_DEPTH | 7) && words_are(50, 50, 400, 100, CLEARED_DEPTH | 0x80) &&
		words_are(300, 100, 400, 200, CLEARED_DEPTH | 0x80) && words_are(100, 100, 200, 200, wall | 7) &&
		words_are(200, 100, 250, 200, wall | 0xc8) && words_are(250, 100, 300, 200, wall | 0x28);
	TEST_CHECK("pixel", "blue drawn into the depth buffer's own memory is its stencil byte: round what is nearer, where "
		"the depth is equal, and times what is there; no depth changes", words);
	TEST_CHECK("pixel", "a stencil test after it finds the bytes drawn", drawn_as_expected("stencils drawn as colors"));
	TEST_CHECK("pixel", "a clear of some of the stencils between two such draws leaves each its own",
		words && words_are(420, 50, 520, 70, CLEARED_DEPTH | 0x11) && words_are(440, 70, 500, 90, CLEARED_DEPTH | 0x22) &&
		words_are(460, 90, 480, 110, CLEARED_DEPTH | 0x33) && words_are(480, 90, 500, 130, CLEARED_DEPTH | 0x22));
	TEST_CHECK("pixel", g_drawing ? "the card does all of it, with no copy back to the memory" :
		"without the backend the memory has the bytes",
		!g_drawing || after[COPIES_BACK] == before[COPIES_BACK]);
}

/* Checks that HALO2_PORT_LAYERS_NEARER moves a surface's later layer nearer by the requested number of steps.
   The draw must test w for less than or equal or for equality, write no depth and have no depth offset.
   The setting uses the less-than-or-equal test in both cases. */
static void test_layers_nearer(void)
{
	static DWORD const functions[2] = { D3DCMP_LESSEQUAL, D3DCMP_EQUAL };
	float const before = port_pixel_layers_nearer_choose(200.0f);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(40, 40, 600, 240, 6000, 6000, 0xff303030);
	expect_rectangle(40, 40, 600, 240, 0xffffffffu, 0xff303030);
	quad(60, 60, 160, 220, 6150, 6150, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	for (int i = 0; i < 2; i++)
	{
		long const left = 180 + 200 * i;
		D3DDevice_SetRenderState(D3DRS_ZFUNC, functions[i]);
		quad((float)left, 60, (float)left + 60.0f, 220, 6200, 6200, 0xffd0a020);
		expect_rectangle(left, 60, left + 60, 220, 0xffffffffu, 0xffd0a020);
		quad((float)left + 80.0f, 60, (float)left + 140.0f, 220, 6201, 6201, 0xffffffff);
	}
	TEST_CHECK("pixel", "a surface's later layers laid 200 steps nearer: what lies 200 behind is drawn, 201 behind is not, "
		"and a draw that writes its depth stays where it is", drawn_as_expected("layers nearer"));
	port_pixel_layers_nearer_choose(0.0f);
	for (int i = 0; i < 2; i++)
	{
		D3DDevice_SetRenderState(D3DRS_ZFUNC, functions[i]);
		quad(200, 60, 220, 220, 6001, 6001, 0xffffffff);
	}
	TEST_CHECK("pixel", "and without that setting a layer one step behind its surface is not drawn",
		drawn_as_expected("layers where they are"));
	port_pixel_layers_nearer_choose(before);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
}

enum { LAYER_LEFT = 20, LAYER_TOP = 40, LAYER_RIGHT = 300, LAYER_BOTTOM = 120 };

/* Count pixels the equal pass failed to turn red. Even one miss matters
   here, though other light shader tests allow small color differences. */
static unsigned missed_layer_pixels(void)
{
	unsigned missed = 0;
	for (long y = LAYER_TOP; y < LAYER_BOTTOM; y++)
		for (long x = LAYER_LEFT; x < LAYER_RIGHT; x++)
			missed += (read_pixel(x, y) & 0x00ff0000) < 0x00800000;
	return missed;
}

/* Return true if the readback is complete and every pixel in the rectangle
   turned red. After a draw on z the lighter shader converts the interpolated
   reciprocal to a fraction for both w layers. Disable the offset so a difference
   between the two programs cannot hide behind a looser comparison. */
static bool converted_layer_matches(void)
{
	float const before = port_pixel_layers_nearer_choose(0.0f);
	D3DDevice_SetPixelShaderProgram(NULL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(LAYER_LEFT, LAYER_TOP, LAYER_RIGHT, LAYER_BOTTOM, 31003, 11000000, 0xff0000ff);
	plain_program(0, VERTEX_COLOR_REGISTER);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 16);
	quad(LAYER_LEFT, LAYER_TOP, LAYER_RIGHT, LAYER_BOTTOM, 31003, 11000000, 0xffff0000);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	port_pixel_layers_nearer_choose(before);
	if (port_backend_read_back_buffer(g_read, g_width * g_height * 4) != g_width * g_height * 4)
		return false;
	unsigned const missed = missed_layer_pixels();
	unsigned const area = (LAYER_RIGHT - LAYER_LEFT) * (LAYER_BOTTOM - LAYER_TOP);
	printf("equal layer after z: %u of %u pixels missed\n", missed, area);
	return missed == 0;
}

/* Checks that the sky fills both views of a split screen when each view clears its own part of the shared depth
   buffer. The left sky crosses the largest depth the buffer can store. The right sky lies entirely beyond it.
   D3DRS_DEPTHCLIPCONTROL 0x10 disables the far plane, as in render_model_draw_with_nodes. Pixels beyond the
   limit get the largest depth word. It equals the cleared depth, so they pass the test.
   The initial draw on z makes the lighter shading path store depth words as fractions of the maximum instead
   of storing their reciprocals (port_vk_depth_kind). */
static void test_sky_in_views(void)
{
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	quad(300, 200, 340, 240, 1000, 1000, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	TEST_CHECK("pixel", "after a draw on z every pixel of a sloping layer passes equal w", converted_layer_matches());
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
	for (long view = 0; view < 2; view++)
	{
		long const left = view * 320;
		DWORD const color = view ? 0xff4060a0 : 0xff80a0e0;
		set_viewport(left, 0, 320, g_height);
		D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
		quad((float)left, 0, (float)left + 320.0f, (float)g_height, view ? 30000000.0f : 9000000.0f,
			view ? 30000000.0f : 50000000.0f, color);
		expect_rectangle(left, 0, left + 320, g_height, 0xffffffffu, color);
	}
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
	TEST_CHECK("pixel", "two views cleared one by one: a sky that lies past the largest depth word fills both",
		drawn_as_expected("sky"));
}

/* Runs the depth tests and presents the frame. The tests through test_depth_offset share the earlier draws.
   test_stencils_drawn_as_colors, test_layers_nearer and test_sky_in_views each start with a clear. */
static void draw_depth_frame(void)
{
	set_depth_states();
	test_nearest_and_equal_pass();
	test_depth_across_quads();
	test_visibility_tests();
	test_depth_offset();
	test_stencils_drawn_as_colors();
	test_layers_nearer();
	test_sky_in_views();
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	present();
}

#endif
