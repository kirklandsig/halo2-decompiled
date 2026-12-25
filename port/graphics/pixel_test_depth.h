/* port/graphics/pixel_test_depth.h: pixel_test.cpp's frame of the depth test: w in the depth buffer's units, visibility
   tests over it, and the depth offset. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_DEPTH_H
#define PORT_GRAPHICS_PIXEL_TEST_DEPTH_H

#include "pixel_test.h"

/* The states of the game's 3D draws set it (D3DRS_ZENABLE 2, w in the 24-bit units depth_range_apply_parameters's clip
   planes give, the far plane 16777215). A program of the test's own ends as the game's programs do: the place (v0)
   into the position, then the window transform with render_view_set_constants's registers -86 and -85 (constants 10
   and 11) and the reciprocal of w paired with the scale's multiply (so in temporary 1); v9 is the colour. Each corner
   is given before the division, with the w the test chooses */
static void set_depth_states(void)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, 0xf0 | 1 | 2, 0xff000000, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
	set_text_registers(1.0f, 1.0f);
	static DWORD own[1 + 4 * 4];
	own[0] = 4u << 16;
	own_program_tail(own + 1);
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	plain_program(0, 4);
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetDepthClipPlanes(100.0f, 16777215.0f, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
}

static void test_nearest_wins(void)
{
	/* far, nearer, then farther than both: the nearer wins wherever they meet, whatever the order */
	quad(40, 40, 200, 140, 4000, 4000, 0xffc02020);
	quad(120, 80, 280, 180, 2000, 2000, 0xff20c020);
	quad(20, 20, 300, 200, 6000, 6000, 0xff2020c0);
	expect_rectangle(20, 20, 300, 200, 0xffffffffu, 0xff2020c0);
	expect_rectangle(40, 40, 200, 140, 0xffffffffu, 0xffc02020);
	expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xff20c020);
	TEST_CHECK("pixel", "the depth test (w, less or equal, written): the nearest of three quads wins wherever they "
		"meet, drawn far, near, farther", backend_holds_expected());
	/* a second pass over the same corners, equal and not written (as the game's later passes over a surface) */
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	quad(120, 80, 280, 180, 2000, 2000, 0xffe0e020);
	quad(20, 20, 300, 200, 5999, 5999, 0xffffffff);
	expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xffe0e020);
	TEST_CHECK("pixel", "a second pass with the equal test over the same corners draws exactly the first pass's "
		"visible pixels; another depth draws none", backend_holds_expected());
}

/* W across a quad is weighed through one over w: a quad from w 1000 at its left edge to 9000 at its right crosses a
   flat one at 3000 three quarters of the way (one quarter if w itself were weighed on the screen) */
static void test_depth_across_quads(void)
{
	unsigned bytes = g_width * g_height * 4;
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(100, 300, 300, 360, 3000, 3000, 0xff20c0c0);
	quad(100, 300, 300, 360, 1000, 9000, 0xffc020c0);
	expect_rectangle(100, 300, 250, 360, 0xffffffffu, 0xffc020c0);
	expect_rectangle(250, 300, 300, 360, 0xffffffffu, 0xff20c0c0);
	/* beyond the far plane, wholly nearer than the near one: not drawn */
	quad(400, 300, 500, 360, 20000000.0f, 20000000.0f, 0xffffffff);
	quad(520, 300, 600, 360, 50, 50, 0xffffffff);
	/* a triangle across the near plane (100): its left edge at w 2000 from 300, 409.5 to 300, 430.5, its third corner
	   behind the eye (w -100), placed so its two edges reach w 100 at 340, 400 and 340, 440 in the window. Cut there
	   it is the trapezoid of those four points (no pixel centre lies on its edges) */
	float const along = (100.0f - 2000.0f) / (-100.0f - 2000.0f);
	float const ax = (300.0f - 320.5f) * 2000.0f / 320.0f, ay = (409.5f - 240.5f) * 2000.0f / -240.0f;
	float const by = (430.5f - 240.5f) * 2000.0f / -240.0f;
	float const px = (340.0f - 320.5f) * 100.0f / 320.0f, py = (400.0f - 240.5f) * 100.0f / -240.0f;
	float const cx = ax + (px - ax) / along, cy = ay + (py - ay) / along;
	DWORD const color = 0xff80c040;
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, ay, 0.0f, 2000.0f);
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, by, 0.0f, 2000.0f);
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, cx, cy, 0.0f, -100.0f);
	D3DDevice_End();
	for (long row = 395; row < 446; row++)
		for (long column = 295; column < 346; column++)
		{
			float x = (float)column + 0.5f, y = (float)row + 0.5f;
			float top = 409.5f - (x - 300.0f) * 9.5f / 40.0f, bottom = 430.5f + (x - 300.0f) * 9.5f / 40.0f;
			if (x > 300.0f && x < 340.0f && y > top && y < bottom)
				expect_pixel(column, row, 0xffffffffu, color);
		}
	TEST_CHECK("pixel", "w weighed through its reciprocal across a slanted quad; w beyond the depth clip planes draws "
		"nothing; a triangle across the near plane is cut where its w reaches it", backend_holds_expected());
	if (!backend_holds_expected())
		show_difference("depth");
	unsigned char *depth_words = (unsigned char *)malloc(bytes);
	bool depth_ok = port_backend_read_depth_buffer(depth_words, bytes) == bytes;
	struct check { long x, y; DWORD word; } const checks[] = {
		{ 10, 10, 0xffffff00u }, { 30, 30, 6000u << 8 }, { 60, 60, 4000u << 8 }, { 150, 100, 2000u << 8 },
		{ 260, 320, 3000u << 8 }, { 450, 330, 0xffffff00u }, { 560, 330, 0xffffff00u }, { 450, 430, 0xffffff00u },
		{ 20, 420, 0xffffff00u } };
	for (unsigned i = 0; depth_ok && i < sizeof(checks) / sizeof(checks[0]); i++)
	{
		DWORD word = *(DWORD *)(depth_words + ((size_t)checks[i].y * g_width + checks[i].x) * 4);
		if (word != checks[i].word)
		{
			printf("depth word at %ld %ld: %08lx, not %08lx\n", checks[i].x, checks[i].y, (unsigned long)word,
				(unsigned long)checks[i].word);
			depth_ok = false;
		}
	}
	/* in the cut triangle, w between the near plane and 2000 */
	if (depth_ok)
	{
		DWORD word = *(DWORD *)(depth_words + ((size_t)420 * g_width + 320) * 4) >> 8;
		depth_ok = word > 100 && word < 2000;
	}
	TEST_CHECK("pixel", "the depth words hold w (24 bits above the stencil byte) where the test wrote it, the clear "
		"elsewhere", depth_ok);
}

/* The visibility tests over this depth buffer, as visibility_slots_draw makes them: its two push words (0x17c8: 1
   clears the pixel count, 0x17cc: 1 counts), the slot's draw, the end call with index slot * 3 + set, the result read
   later. The first draw is lens_flare_draw_test_quad's (no colour or depth write, w less or equal, no cull, no blend,
   no alpha test): a square at w 3000 over 0, 0 to 320, 240, which every depth there passes but the w 2000 quad's (160
   x 100): 76,800 - 16,000 = 60,800 pixels. The second as water_draw_visibility_quad adds the stencil (always, replace
   with 0): 100, 60 to 200, 120 at w 3500 lies on the w 4000 quad but where the w 2000 one covers 120, 80 to 200, 120:
   6,000 - 3,200 = 2,800. Neither changes a pixel or a depth word. */
static void test_visibility_tests(void)
{
	unsigned bytes = g_width * g_height * 4;
	struct visibility_test { DWORD index; long x0, y0, x1, y1; float w; bool stencil; UINT expected; };
	visibility_test const tests[] = {
		{ 4 * 3 + 1, 0, 0, 320, 240, 3000.0f, false, 60800 },
		{ 7 * 3 + 2, 100, 60, 200, 120, 3500.0f, true, 2800 } };
	unsigned long before[PORT_VISIBILITY_COUNTS];
	port_visibility_counts(before);
	unsigned char *depth_before = (unsigned char *)malloc(bytes);
	bool depth_kept = port_backend_read_depth_buffer(depth_before, bytes) == bytes;
	bool ended = true;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	for (unsigned t = 0; t < 2; t++)
	{
		if (tests[t].stencil)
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
		DWORD **device = (DWORD **)D3D__pDevice;
		DWORD volatile *push = device[0];
		if (push >= device[1])
		{
			DWORD full_size = D3D::CDevice::m_PushSegmentSize;
			push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
		}
		push[0] = 0x817c8;
		push[1] = 1;
		push[2] = 1;
		device[0] = (DWORD *)(push + 3);
		quad((float)tests[t].x0, (float)tests[t].y0, (float)tests[t].x1, (float)tests[t].y1, tests[t].w,
			tests[t].w, 0xffffffff);
		ended = D3DDevice_EndVisibilityTest(tests[t].index) == S_OK && ended;
		if (tests[t].stencil)
			D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	}
	/* a draw after the end counts for no test */
	quad(0, 0, 320, 240, 3000.0f, 3000.0f, 0xffffffff);
	TEST_CHECK("pixel", "the visibility tests end with S_OK", ended);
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
		"and, with the stencil on, 2,800), read in either order; a draw after the end adds none", counted);
	unsigned char *depth_after = (unsigned char *)malloc(bytes);
	depth_kept = depth_kept && port_backend_read_depth_buffer(depth_after, bytes) == bytes &&
		memcmp(depth_before, depth_after, bytes) == 0;
	TEST_CHECK("pixel", "the visibility tests' draws (no colour, no depth write) leave every pixel and depth word "
		"as it was", depth_kept && backend_holds_expected());
	unsigned long after[PORT_VISIBILITY_COUNTS];
	port_visibility_counts(after);
	/* the backend counted the tests' draws itself (one query a pass, each read); with the check, the software path's
	   counts the same */
	bool backend_counted = g_counting ? after[4] - before[4] >= 2 && after[5] - before[5] == after[4] - before[4] &&
		after[6] == before[6] : after[4] == before[4];
	TEST_CHECK("pixel", g_counting ? "the backend counted the tests' pixels with host queries, every one read and none "
		"lost; with the check the two paths' counts are the same" : "without the backend, or a card that counts "
		"exactly, no query is made",
		backend_counted && after[2] == before[2] && after[0] - before[0] == 2 && after[1] - before[1] == 2);
	printf("visibility tests: %lu ended, %lu read, %lu different (largest %lu), queries %lu made %lu read %lu "
		"lost\n", after[0], after[1], after[2], after[3], after[4], after[5], after[6]);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
}

/* What is laid on a surface (decal_layer_set_render_state: the depth test on w, less or equal, not written, the depth
   offset on at -200.0 with the slope 0.0). A floor at w 6000, written; then with the offset on, a mark 150 steps of
   the depth word behind the floor is drawn (tested 200 steps nearer, so 50 before the floor) and one 250 steps behind
   it is not; with the offset off again the first is not drawn either */
static void test_depth_offset(void)
{
	float const offset = -200.0f, slope = 0.0f;
	DWORD offset_word, slope_word;
	memcpy(&offset_word, &offset, sizeof(offset_word));
	memcpy(&slope_word, &slope, sizeof(slope_word));
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(340, 20, 620, 120, 6000, 6000, 0xff303030);
	expect_rectangle(340, 20, 620, 120, 0xffffffffu, 0xff303030);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, offset_word);
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, slope_word);
	quad(350, 30, 430, 110, 6150, 6150, 0xffd0a020);
	expect_rectangle(350, 30, 430, 110, 0xffffffffu, 0xffd0a020);
	quad(440, 30, 520, 110, 6250, 6250, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	quad(530, 30, 610, 110, 6150, 6150, 0xffffffff);
	TEST_CHECK("pixel", "the depth offset with the depth test on w (decal_layer_set_render_state: -200.0, the slope 0.0): what "
		"lies 150 steps behind a surface is drawn on it, what lies 250 behind is not, and neither once the offset "
		"is off", backend_holds_expected());
	if (!backend_holds_expected())
		show_difference("depth offset on w");
	/* the offset is 200 of the depth word's own steps, to the step, on both depth formats and near as far: behind
	   floors at five w a mark 200 steps behind is drawn (at an equal word), one 201 behind is not. (From w 2^22 on a
	   float over its reciprocal is no longer sure to a step) */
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
		"five w: a mark 200 steps behind is drawn, one 201 behind is not", backend_holds_expected());
	if (!backend_holds_expected())
		show_difference("200 steps");
	/* a mark in its surface's own plane, from other corners than the surface's: a floor from w 4000 at its left edge
	   to 12000 at its right, and over its middle a mark whose corners' w are the floor's at their columns (one over w
	   runs evenly across the screen). The two depths are a last bit apart at some pixels either way; with the offset
	   on every pixel of the mark is drawn */
	struct floor
	{
		static float w(float x)
		{
			float const along = (x - 340.0f) / 280.0f;
			return 1.0f / (1.0f / 4000.0f + along * (1.0f / 12000.0f - 1.0f / 4000.0f));
		}
	};
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	quad(340, 140, 620, 250, 4000, 12000, 0xff404040);
	expect_rectangle(340, 140, 620, 250, 0xffffffffu, 0xff404040);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	quad(377, 150, 583, 240, floor::w(377.0f), floor::w(583.0f), 0xff20a0d0);
	expect_rectangle(377, 150, 583, 240, 0xffffffffu, 0xff20a0d0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	TEST_CHECK("pixel", "a mark in its surface's own plane, from other corners, is drawn at every pixel with the "
		"depth offset on w", backend_holds_expected());
	if (!backend_holds_expected())
		show_difference("mark in the plane");
}

static void draw_depth_frame(void)
{
	set_depth_states();
	test_nearest_wins();
	test_depth_across_quads();
	test_visibility_tests();
	test_depth_offset();
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	present();
}

#endif
