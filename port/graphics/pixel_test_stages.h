/* port/graphics/pixel_test_stages.h tests the texture stages for pixel_test.cpp, all in one frame.
   Start with draw_stage_frame at the end. It calls the tests in order and says where in the window each draws.
   They cover textures and colors across a quad that goes into the depth, the stencil test, cube maps, the dot-product
   modes, volumes, the mip levels of each, border colors, shadow maps (pixel_test_shadow.h), targets read as textures
   (pixel_test_memory.h), triangles far outside the window and fog.
   Two phrases recur. A quad that goes into the depth has one w at its left edge and another at its right. A value
   weighed through 1/w is interpolated with perspective: value / w and 1 / w change evenly across the screen, and each
   pixel divides the first by the second. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_STAGES_H
#define PORT_GRAPHICS_PIXEL_TEST_STAGES_H

#include "pixel_test_depth.h"
#include "pixel_test_memory.h"
#include "pixel_test_shadow.h"

/* ---- what several of the tests use ---- */

/* One color per mip level, also used for the four-texel strip. Each successive mip level halves the sides.
   The sampling rates below select levels 0, 1, 2 and 4, stopping at the last available level. */
static DWORD const level_colors[4] = { 0xffc02020, 0xff20c020, 0xff2020c0, 0xffc0c020 };
static float const texels_a_pixel[4] = { 0.5f, 2.0f, 4.0f, 16.0f };

/* A swizzled texture, side x side, in one color */
static D3DTexture *make_plain_texture(DWORD side, DWORD color)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(side, side, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < side * side; i++)
		((DWORD *)locked.pBits)[i] = color;
	D3DTexture_UnlockRect(texture, 0);
	return texture;
}

/* The 16 texels of a face of the cube map's test (cube_texel) into a locked level */
static void fill_face(D3DLOCKED_RECT const *locked, DWORD face)
{
	for (DWORD y = 0; y < 4; y++)
		for (DWORD x = 0; x < 4; x++)
			((DWORD *)locked->pBits)[swizzled(x, y, 4, 4)] = cube_texel(face, x, y);
}

/* A flat texture, 4 x 4, with the texels of one face */
static D3DTexture *make_face_texture(DWORD face)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	fill_face(&locked, face);
	D3DTexture_UnlockRect(texture, 0);
	return texture;
}

/* A cube map, 4 x 4, as the game makes one (texture_build_cubemap: the cube type, one size), each face locked and
   filled; NULL where the device gave none */
static D3DCubeTexture *make_cube_map(void)
{
	D3DCubeTexture *cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8,
		D3DRTYPE_CUBETEXTURE);
	for (DWORD face = 0; cube && face < 6; face++)
	{
		D3DLOCKED_RECT locked;
		D3DCubeTexture_LockRect(cube, face, 0, &locked, NULL, 0);
		if (!locked.pBits)
		{
			D3DResource_Release(cube);
			return NULL;
		}
		fill_face(&locked, face);
		D3DCubeTexture_UnlockRect(cube, face, 0);
	}
	return cube;
}

/* A flat texture, 8 x 8, of four levels, each in its color of level_colors */
static D3DTexture *make_texture_of_levels(void)
{
	D3DTexture *levels = D3DDevice_CreateTexture2(8, 8, 1, 4, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	for (UINT level = 0; level < 4; level++)
	{
		D3DLOCKED_RECT locked;
		DWORD size = 8u >> level;
		D3DTexture_LockRect(levels, level, &locked, NULL, 0);
		for (DWORD i = 0; i < size * size; i++)
			((DWORD *)locked.pBits)[i] = level_colors[level];
		D3DTexture_UnlockRect(levels, level);
	}
	return levels;
}

/* Selects the program that reads stage 2's flat texture at two dot products and shows the texel.
   Stage 0's texel is a vector. Its dot product with stage 1's coordinates gives the first coordinate of the read, the
   one with stage 2's coordinates the second. These are fullscreen_passes.cpp's modes (0x2621, mappings 0x11). */
static void dot_product_program(void)
{
	show_register(&g_program, pack_texture_modes(MODE_FLAT, MODE_DOT, MODE_DOT_FLAT), T2, TWO_SIGNED_DOTS);
}

/* Selects the program of the two cube map reads by dot products. Output 0 shows stage 2's texel, output 1 stage 3's.
   The dot products of stages 1, 2 and 3 make a vector. Stage 2 (mode 11) reads its cube map at that vector. Stage 3
   (mode 12) reads its own at the eye's reflection about it. The eye is the three stages' fourth coordinates. */
static void reflection_program(int output)
{
	DWORD const modes = pack_texture_modes(MODE_FLAT, MODE_DOT, MODE_DOT_CUBE, MODE_REFLECTION);
	show_register(&g_program, modes, T2 + output, THREE_SIGNED_DOTS);
}

/* Stage address modes in the order used by the volume and random filter tests. */
enum { MIRROR_ADDRESS = 2 };
static DWORD const sample_address_modes[4] = {
	D3DTADDRESS_CLAMP, D3DTADDRESS_WRAP, MIRROR_ADDRESS, D3DTADDRESS_BORDER
};

/* Two directions for a stage that reads a cube map: 1, 0.25, -0.25 is the +x face at 0.625, 0.375 (texel 2, 1), and
   0.5, 0.25, -1 the -z face at 0.25, 0.375 (texel 1, 1) */
static float const plus_x[4][4] = { { 1.0f, 0.25f, -0.25f, 1.0f } };
static float const minus_z[4][4] = { { 0.5f, 0.25f, -1.0f, 1.0f } };

/* ---- the tests ---- */

/* The frame cleared, and its states: the vertex program sends registers 8, 10, 11 and 12 to the four texture
   coordinates (textures_program) */
static void set_stage_states(void)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
	set_text_registers(1.0f, 1.0f);
	load_own_program(textures_program, 4);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
}

/* Return true for an opaque pixel within one step of the gradient in each color channel.
   Keep the actual pixel for later frame checks so they do not report the same difference again. */
static inline __attribute__((always_inline)) bool check_gradient_pixel(long x, long y, DWORD wanted)
{
	DWORD const got = read_pixel(x, y);
	g_expected[y * g_width + x] = got;
	return (got >> 24) == 0xff && words_near(got, wanted);
}

/* Checks that texture coordinates and vertex colors are weighed through 1/w.
   First a texture of four texels lies across a quad from w 1000 at its left edge to 9000 at its right, then across a
   quad at one w. Then the vertex color goes from black to white across the first slant, through a pixel program and
   with none.
   A place a fraction t across the screen is t / (9 - 8 t) along the quad, so the texels change at 3/4, 9/10 and 27/28
   of the 280 pixels (at 1/4, 1/2 and 3/4 if the coordinate were weighed on the screen). */
static void test_weighing_through_w(void)
{
	unsigned bytes = g_width * g_height * 4;
	D3DTexture *strip = D3DDevice_CreateTexture2(4, 1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(strip, 0, &locked, NULL, 0);
	for (DWORD x = 0; x < 4; x++)
		((DWORD *)locked.pBits)[swizzled(x, 0, 4, 1)] = level_colors[x];
	D3DTexture_UnlockRect(strip, 0);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)strip);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	slanted_quad(40, 20, 320, 60, 1000, 9000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
	expect_rectangle(40, 20, 250, 60, 0xffffffffu, level_colors[0]);
	expect_rectangle(250, 20, 292, 60, 0xffffffffu, level_colors[1]);
	expect_rectangle(292, 20, 310, 60, 0xffffffffu, level_colors[2]);
	expect_rectangle(310, 20, 320, 60, 0xffffffffu, level_colors[3]);
	TEST_CHECK("pixel", "a texture across a quad that goes into the depth (w 1000 to 9000) is weighed through 1/w: "
		"its first quarter covers three quarters of the quad on the screen", drawn_as_expected("texture through 1/w"));
	/* the same quad flat (one w): the texels change at the quarters */
	slanted_quad(340, 20, 620, 60, 3000, 3000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
	for (int i = 0; i < 4; i++)
		expect_rectangle(340 + 70 * i, 20, 410 + 70 * i, 60, 0xffffffffu, level_colors[i]);
	TEST_CHECK("pixel", "the same quad at one w shows the four texels a quarter each",
		drawn_as_expected("texture, one w"));
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(strip);
	/* the vertex color from black to white across the same slant, through a pixel program (the color register) and
	   with none: at a pixel a fraction t across, t / (9 - 8 t) of white */
	bool weighed = true;
	for (int pass = 0; pass < 2; pass++)
	{
		long top = 70 + 40 * pass;
		if (pass == 0)
			plain_program(0, VERTEX_COLOR_REGISTER);
		else
			D3DDevice_SetPixelShaderProgram(NULL);
		slanted_quad(40, (float)top, 320, (float)top + 30, 1000, 9000, 0xff000000, 0xffffffff, 0.0f, 0.0f);
		port_backend_read_back_buffer(g_read, bytes);
		for (long y = top; y < top + 30; y++)
			for (long x = 40; x < 320; x++)
			{
				float t = ((float)(x - 40) + 0.5f) / 280.0f;
				DWORD const shade = (DWORD)(255.0f * t / (9.0f - 8.0f * t) + 0.5f);
				DWORD const wanted = 0xff000000u | shade * 0x010101u;
				if (!check_gradient_pixel(x, y, wanted))
					weighed = false;
			}
	}
	/* three quarters of the way across: a quarter of white, not three quarters */
	DWORD at = read_pixel(40 + 210, 80) & 0xff, raw = read_pixel(40 + 210, 120) & 0xff;
	TEST_CHECK("pixel", "a color across the same slant is weighed through 1/w, through a pixel program and with "
		"none: a quarter of white three quarters of the way across", weighed && at >= 62 && at <= 66 && raw >= 62 &&
		raw <= 66 && drawn_as_expected());
}

/* a pixel of the depth buffer, and the stencil its word must have */
struct stencil_at { long x, y; DWORD stencil; };

/* Return true if all sampled stencil bytes match. Report the first mismatch. */
static bool stencils_are(unsigned char const *words, stencil_at const *checks, unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		DWORD const stencil = depth_buffer_word(words, checks[i].x, checks[i].y) & 0xff;
		if (stencil != checks[i].stencil)
		{
			printf("stencil at %ld %ld: %02lx, not %02lx\n", checks[i].x, checks[i].y, (unsigned long)stencil,
				(unsigned long)checks[i].stencil);
			return false;
		}
	}
	return true;
}

/* Return true in the left half where mode 1 leaves the stencil written by mode 2. */
static inline __attribute__((always_inline)) bool stencil_is_255(long x, long y)
{
	return x >= 40 && x < 80 && y >= 160 && y < 220;
}

/* The stencil test in render_state_set_stencil_mode's modes, flat quads in the vertex color. Mode 2 writes 255
   wherever it draws, mode 1 writes 0: the left half of a rectangle stays 255. Mode 4 (not equal to 0 under mask 1)
   then draws only there, mode 3 (equal) everywhere else; mode 5 draws where bit 0 is clear and sets bit 1 (write mask
   2); mode 6 (equal to 0 under mask 3) draws where neither bit is set */
static void test_stencil_modes(void)
{
	plain_program(0, VERTEX_COLOR_REGISTER);
	stencil_mode(2);
	quad(40, 160, 120, 220, 1000, 1000, 0xff404040);
	stencil_mode(1);
	quad(80, 160, 120, 220, 1000, 1000, 0xff505050);
	expect_rectangle(40, 160, 80, 220, 0xffffffffu, 0xff404040);
	expect_rectangle(80, 160, 120, 220, 0xffffffffu, 0xff505050);
	stencil_mode(4);
	quad(20, 150, 200, 240, 1000, 1000, 0xffc02020);
	expect_rectangle(40, 160, 80, 220, 0xffffffffu, 0xffc02020);
	TEST_CHECK("pixel", "the stencil test, render_state_set_stencil_mode's modes 2, 1 and 4: a draw that replaces the "
		"stencil with 255, one that puts 0 back over half of it, then a larger draw kept to where the stencil is not 0",
		drawn_as_expected("stencil, not equal"));
	stencil_mode(3);
	quad(20, 150, 200, 240, 1000, 1000, 0xff20c020);
	for (long y = 150; y < 240; y++)
		for (long x = 20; x < 200; x++)
			if (!stencil_is_255(x, y))
				expect_pixel(x, y, 0xffffffffu, 0xff20c020);
	stencil_mode(5);
	quad(60, 155, 160, 230, 1000, 1000, 0xff2020c0);
	for (long y = 155; y < 230; y++)
		for (long x = 60; x < 160; x++)
			if (!stencil_is_255(x, y))
				expect_pixel(x, y, 0xffffffffu, 0xff2020c0);
	stencil_mode(6);
	quad(20, 150, 200, 240, 1000, 1000, 0xffc0c020);
	for (long y = 150; y < 240; y++)
		for (long x = 20; x < 200; x++)
			if (!stencil_is_255(x, y) && !(x >= 60 && x < 160 && y >= 155 && y < 230))
				expect_pixel(x, y, 0xffffffffu, 0xffc0c020);
	TEST_CHECK("pixel", "modes 3, 5 and 6: equal to 0 under mask 1 draws everywhere else; mode 5 draws where bit 0 "
		"is clear and sets bit 1 alone; equal to 0 under mask 3 then leaves both out",
		drawn_as_expected("stencil, equal"));
	/* with the depth test: a draw the depth test keeps out leaves the stencil (D3DRS_STENCILZFAIL keep), a nearer one
	   replaces it */
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetDepthClipPlanes(100.0f, DEPTH_STEPS, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	stencil_mode(0);
	quad(220, 160, 300, 220, 5000, 5000, 0xff808080);
	stencil_mode(2);
	quad(220, 160, 260, 220, 6000, 6000, 0xffffffff);
	quad(260, 160, 300, 220, 4000, 4000, 0xffe0e0e0);
	expect_rectangle(220, 160, 260, 220, 0xffffffffu, 0xff808080);
	expect_rectangle(260, 160, 300, 220, 0xffffffffu, 0xffe0e0e0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	stencil_mode(0);
	bool same = drawn_as_expected();
	unsigned char const *words = (unsigned char const *)g_depth_words;
	static stencil_at const checks[9] = {
		{ 10, 10, 0 }, { 50, 170, 255 }, { 100, 170, 2 }, { 150, 200, 2 }, { 30, 155, 0 }, { 190, 235, 0 },
		{ 70, 157, 2 }, { 240, 190, 0 }, { 280, 190, 255 } };
	/* the depth above the stencil: the nearer quad's w, the first quad's where the farther one was kept out */
	bool const stencils = read_depth_words() && stencils_are(words, checks, 9) &&
		depth_buffer_word(words, 280, 190) >> 8 == 4000 && depth_buffer_word(words, 240, 190) >> 8 == 5000;
	TEST_CHECK("pixel", "the stencil bytes: 255, 2 and 0 where the modes left them; a draw the depth test keeps out "
		"leaves the stencil, a nearer one replaces it; the depth above the stencil byte is kept", same && stencils);
}

/* Tests stencil replacement when the depth or stencil test fails.
   The farther quad fails the depth test and writes 7 to the stencil, leaving the nearer quad's color and depth intact.
   Neither of the next two quads matches stencil value 5 or writes color. Only the one that passes the alpha test
   writes 5 to the stencil. */
static void test_stencil_operations(void)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	quad(320, 160, 380, 220, 3000, 3000, 0xff606060);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, TRUE);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 7);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
	quad(320, 160, 380, 220, 8000, 8000, 0xffff0000);
	expect_rectangle(320, 160, 380, 220, 0xffffffffu, 0xff606060);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x7f);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 5);
	quad(390, 160, 440, 220, 1000, 1000, 0x40c02020);
	quad(450, 160, 500, 220, 1000, 1000, 0xffc02020);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	stencil_mode(0);
	bool same = drawn_as_expected("stencil operations");
	unsigned char const *words = (unsigned char const *)g_depth_words;
	static stencil_at const checks[4] = { { 350, 190, 7 }, { 415, 190, 0 }, { 475, 190, 5 }, { 385, 190, 0 } };
	bool const stencils = read_depth_words() && stencils_are(words, checks, 4) &&
		depth_buffer_word(words, 350, 190) >> 8 == 3000;
	TEST_CHECK("pixel", "the depth-fail operation replaces the stencil under a quad the depth test keeps out; with "
		"the alpha test on, a pixel it drops leaves the stencil and one it keeps takes the fail operation",
		same && stencils);
}

/* Tests reads of a flat texture at coordinates given by dot products, then reads of the cube map from test_cube_map
   at the resulting direction and the eye's reflection. The first texture supplies the vector for the dot products. */
static void test_dot_product_modes(D3DCubeTexture *cube)
{
	/* Give the flat grid a color pattern distinct from cube faces 0 through 5. */
	enum { FLAT_GRID_PATTERN = 6 };
	static DWORD const normals[3] = { 0xffff8080, 0xff80ff80, 0xff8080ff };
	D3DTexture *vectors[3];
	for (int n = 0; n < 3; n++)
		vectors[n] = make_plain_texture(2, normals[n]);
	D3DTexture *grid = make_face_texture(FLAT_GRID_PATTERN);
	for (DWORD stage = 0; stage < 4; stage++)
		sampler_states(stage, D3DTEXF_POINT);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[2]);
	D3DDevice_SetTexture(2, (D3DBaseTexture *)grid);
	dot_product_program();
	/* The vector is 0, 0, 1, so the products are the third coordinates, 0.375 and 0.625: the texel in column 1, row 2.
	   Here and in the other tests of dot products, 9 fills the coordinates that the vector multiplies by 0. It must not
	   count. */
	float const sets[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 0.375f, 0 }, { 9, 9, 0.625f, 0 }, { 0, 0, 0, 0 } };
	coordinate_quad(40, 280, 50, 290, sets);
	expect_rectangle(40, 280, 50, 290, 0xffffffffu, cube_texel(FLAT_GRID_PATTERN, 1, 2));
	/* another vector (0, 1, 0): the second coordinates count */
	D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[1]);
	float const others[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 0.875f, 9, 0 }, { 9, 0.125f, 9, 0 }, { 0, 0, 0, 0 } };
	coordinate_quad(54, 280, 64, 290, others);
	expect_rectangle(54, 280, 64, 290, 0xffffffffu, cube_texel(FLAT_GRID_PATTERN, 3, 0));
	TEST_CHECK("pixel", "fullscreen_passes.cpp's texture modes (0x2621, mappings 0x11): stage 2's texture "
		"is read at the two dot products of stage 1's and stage 2's coordinates with stage 0's texel as a signed "
		"vector",
		drawn_as_expected("dot products, flat"));
	/* the reflection modes */
	D3DDevice_SetTexture(2, (D3DBaseTexture *)cube);
	D3DDevice_SetTexture(3, (D3DBaseTexture *)cube);
	struct reflection { int vector; float rows[3][4]; DWORD at[3], mirrored[3]; } const reflections[] = {
		/* the vector 0, 0, 1 and rows whose third parts are 1, 0.6, 0.3: the direction 1, 0.6, 0.3; the eye 0, 1, 0
		   reflects to 0.83, -0.50, 0.25 */
		{ 2, { { 9, 9, 1.0f, 0 }, { 9, 9, 0.6f, 1 }, { 9, 9, 0.3f, 0 } }, { 0, 1, 0 }, { 0, 1, 3 } },
		/* the vector 1, 0, 0 and rows whose first parts are 0.3, 1, 0.6: the direction 0.3, 1, 0.6; the eye 1, 0, 0
		   reflects to -0.88, 0.41, 0.25 */
		{ 0, { { 0.3f, 9, 9, 1 }, { 1.0f, 9, 9, 0 }, { 0.6f, 9, 9, 0 } }, { 2, 2, 3 }, { 1, 2, 1 } } };
	for (unsigned i = 0; i < sizeof(reflections) / sizeof(reflections[0]); i++)
	{
		float sets[4][4] = { { 0.5f, 0.5f, 0, 1 } };
		for (int row = 0; row < 3; row++)
			for (int c = 0; c < 4; c++)
				sets[1 + row][c] = reflections[i].rows[row][c];
		D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[reflections[i].vector]);
		for (int output = 0; output < 2; output++)
		{
			long x = 80 + 28 * (long)i + 14 * output;
			DWORD const *texel = output ? reflections[i].mirrored : reflections[i].at;
			reflection_program(output);
			coordinate_quad((float)x, 280, (float)x + 10, 290, sets);
			expect_rectangle(x, 280, x + 10, 290, 0xffffffffu, cube_texel(texel[0], texel[1], texel[2]));
		}
	}
	TEST_CHECK("pixel", "texture modes 17, 11 and 12: three dot products make a vector; stage 2 reads its cube map "
		"at the vector, stage 3 at the eye's reflection about it (the eye in the fourth coordinates)",
		drawn_as_expected("reflection modes"));
	for (DWORD stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, NULL);
	for (int n = 0; n < 3; n++)
		D3DResource_Release(vectors[n]);
	D3DResource_Release(grid);
}

/* Draw a row of eight quads that each sample the cube map on stage 0 in one direction.
   The table gives the expected texel for each direction. The component with the largest absolute value
   chooses the axis. Its sign chooses the face. Put the other two components in the order and signs
   the face uses. Divide them by the largest absolute value and map each result from [-1, 1] to [0, 1]
   to find the position on the face. */
static void draw_cube_lookups(long top)
{
	static struct { float x, y, z; DWORD face, column, row; } const lookups[8] = {
		{ 1.0f, 0.6f, 0.3f, 0, 1, 0 }, { -1.0f, 0.6f, 0.3f, 1, 2, 0 }, { 0.3f, 1.0f, 0.6f, 2, 2, 3 },
		{ 0.3f, -1.0f, 0.6f, 3, 2, 0 }, { 0.3f, 0.6f, 1.0f, 4, 2, 0 }, { 0.3f, 0.6f, -1.0f, 5, 1, 0 },
		{ 4.0f, 2.4f, 1.2f, 0, 1, 0 }, { -0.25f, -0.15f, 0.075f, 1, 2, 3 } };
	for (int i = 0; i < 8; i++)
	{
		float const sets[4][4] = { { lookups[i].x, lookups[i].y, lookups[i].z, 1.0f } };
		long x = 40 + 14 * (long)i;
		coordinate_quad((float)x, (float)top, (float)x + 10, (float)top + 10, sets);
		expect_rectangle(x, top, x + 10, top + 10, 0xffffffffu,
			cube_texel(lookups[i].face, lookups[i].column, lookups[i].row));
	}
}

/* A cube map read at stage 0's coordinates as a direction (mode 3), through the device's header and through one of the
   test's own, as the game's map bitmaps come: a header the device did not make, whose faces are found by their sizes,
   each rounded up to 128 bytes (a 4 x 4 face is 64). The dot-product modes read the same map */
static void test_cube_map(void)
{
	static D3DCubeTexture own_cube;
	D3DCubeTexture *cube = make_cube_map();
	TEST_CHECK("pixel", "a cube map (4 x 4, six faces) is made and its faces lock", cube != NULL);
	if (!cube)
		return;
	D3DDevice_SetTexture(0, (D3DBaseTexture *)cube);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(MODE_CUBE, FIRST_TEXTURE_REGISTER);
	draw_cube_lookups(260);
	memcpy(&own_cube, cube, sizeof(own_cube));
	D3DDevice_SetTexture(0, (D3DBaseTexture *)&own_cube);
	draw_cube_lookups(300);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)cube);
	TEST_CHECK("pixel", "texture mode 3 reads a cube map at a direction: the largest part chooses one of the six "
		"faces, the other two the texel on it, whatever the direction's length; through the device's header "
		"and through one of the test's own", drawn_as_expected("cube map"));
	test_dot_product_modes(cube);
	D3DResource_Release(cube);
}

/* Draw four samples of the 8 x 8 texture and mark their expected colors.
   Each quad spans 32 pixels, so its texture coordinate changes by four times the rate in texels per pixel. */
static void draw_mip_samples(long left, long top, float const rates[4], DWORD const colors[4])
{
	for (int i = 0; i < 4; i++)
	{
		long const x = left + 40 * i;
		slanted_quad((float)x, (float)top, (float)x + 32, (float)top + 20, 1000, 1000, 0xffffffff, 0xffffffff,
			0.0f, rates[i] * 4.0f);
		expect_rectangle(x, top, x + 32, top + 20, 0xffffffffu, colors[i]);
	}
}

/* The mip levels through the point and the linear filters */
static void test_level_filters(void)
{
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	draw_mip_samples(40, 330, texels_a_pixel, level_colors);
	TEST_CHECK("pixel", "the mip levels with texture_stage_set_sampler_flags's point filters: half a texel a pixel "
		"reads level 0, 2 texels a pixel level 1, 4 level 2, 16 the last level; each level where its lock gave it",
		drawn_as_expected("mip levels, the nearest"));
	/* the linear mip filter: 2 texels a pixel is level 1; two to the power 1.25 and 1.5 give level 2 a
	   quarter and a half of the weight, respectively, and level 1 the rest */
	sampler_states(0, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
	static float const rates[4] = { 0.5f, 2.0f, 2.37841423f, 2.82842712f };
	static DWORD const colors[4] = { 0xffc02020, 0xff20c020, 0xff209848, 0xff207070 };
	draw_mip_samples(220, 330, rates, colors);
	TEST_CHECK("pixel", "the linear mip filter weighs two levels: a quarter and a half of the way from level 1 "
		"to level 2 give those mixtures of their colors", drawn_as_expected("mip levels, weighed"));
}

/* Checks the three stage states that change which mip level is read.
   No mip filter (render_filter_depth_of_field's 0) gives level 0 however small the texture is drawn. The largest level
   (D3DTSS_MAXMIPLEVEL) at 2 gives level 2 even where the texture is magnified. A level bias (D3DTSS_MIPMAPLODBIAS, a
   float's bits) of 1 reads one level further, and of -1 one level nearer. */
static void test_level_choices(void)
{
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	slanted_quad(400, 330, 432, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 16.0f);
	expect_rectangle(400, 330, 432, 350, 0xffffffffu, level_colors[0]);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 2);
	slanted_quad(440, 330, 472, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 2.0f);
	expect_rectangle(440, 330, 472, 350, 0xffffffffu, level_colors[2]);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	static float const further = 1.0f, nearer = -1.0f;
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&further);
	slanted_quad(480, 330, 512, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 8.0f);
	expect_rectangle(480, 330, 512, 350, 0xffffffffu, level_colors[2]);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&nearer);
	slanted_quad(520, 330, 552, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 16.0f);
	expect_rectangle(520, 330, 552, 350, 0xffffffffu, level_colors[1]);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	TEST_CHECK("pixel", "no mip filter reads level 0 however small the texture is drawn; the largest level at 2 "
		"reads level 2 even where magnified; a level bias of 1 and of -1 moves one level",
		drawn_as_expected("mip filter none, largest level, level bias"));
}

/* The level at each pixel where the quad goes into the depth: w from 1000 at the left edge to 4000 at the right, 320
   pixels, the first coordinate from 0 to 80 (the texture 8 texels across): the texels a pixel at a fraction t across
   are 8e6 / (4000 - 3000 t)^2, from a half to 8, and the nearest level changes where that passes 2^0.5, 2^1.5 and
   2^2.5 (t at 0.5405, 0.7727 and 0.9369; the pixels' middles past 412.97, 487.28 and 539.82). Worked out once for the
   triangle, the level would be one level for each of the quad's halves */
static void test_levels_into_the_depth(void)
{
	slanted_quad(240, 360, 560, 380, 1000, 4000, 0xffffffff, 0xffffffff, 0.0f, 80.0f);
	expect_rectangle(240, 360, 413, 380, 0xffffffffu, level_colors[0]);
	expect_rectangle(413, 360, 487, 380, 0xffffffffu, level_colors[1]);
	expect_rectangle(487, 360, 540, 380, 0xffffffffu, level_colors[2]);
	expect_rectangle(540, 360, 560, 380, 0xffffffffu, level_colors[3]);
	TEST_CHECK("pixel", "where the texture coordinate is weighed through 1/w the mip level is worked out at "
		"each pixel: four levels across one quad, each changing where the texels a pixel pass its bound",
		drawn_as_expected("mip levels at each pixel"));
}

/* A texture the game makes itself over its map's pixel data (texture_cache_bitmap_build_texture's header words): the
   levels one after the other with nothing between (bitmap_locate_pixel) */
static void test_levels_of_the_games_own(void)
{
	static DWORD const PHYSICAL_ADDRESS_MASK = 0x0fffffffu;
	static DWORD const own_colors[4] = { 0xff804020, 0xff208040, 0xff402080, 0xff808020 };
	DWORD *texels = (DWORD *)port_video_alloc((64 + 16 + 4 + 1) * sizeof(DWORD), PORT_VIDEO_PAGE);
	D3DTexture made;
	DWORD at = 0;
	for (int level = 0; texels && level < 4; level++)
		for (DWORD i = 0; i < (64u >> (2 * level)); i++)
			texels[at++] = own_colors[level];
	memset(&made, 0, sizeof(made));
	made.Common = TEXTURE_ONE_REFERENCE;
	/* two dimensions, the format, four levels, two to the power 3 texels each way */
	made.Format = FORMAT_2D | (D3DFMT_A8R8G8B8 << 8) | (4 << 16) | (3 << 20) | (3 << 24);
	made.Data = texels ? port_video_physical(texels) & PHYSICAL_ADDRESS_MASK : 0;
	D3DDevice_SetTexture(0, (D3DBaseTexture *)&made);
	draw_mip_samples(40, 360, texels_a_pixel, own_colors);
	TEST_CHECK("pixel", "a texture header built as texture_cache_bitmap_build_texture builds it: its levels "
		"are read one after the other in the pixel data, as bitmap_locate_pixel finds them",
		texels != NULL && drawn_as_expected("mip levels of a texture the game made"));
	D3DDevice_SetTexture(0, NULL);
}

/* Checks how the point and linear filters use the texture stage's border color.
   The game sets material border colors in render_filters_and_visibility.cpp. It uses transparent white in the
   first level and 0x46000000 for the pulse over the radar blips (radar_blip_rendering.cpp).
   As u runs from -1 to 1, the point filter reads the border on the left half of each quad.
   At u = -0.0625, a quarter of a texel outside the 4 x 4 texture, the linear filter gives three quarters border
   color and one quarter texture color. */
static void test_border_colors(void)
{
	static DWORD const borders[3] = { 0xff40c080, 0x00ffffff, 0x46000000 };
	D3DTexture *flat = make_plain_texture(4, 0xffc02020);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_BORDER);
	for (int i = 0; i < 3; i++)
	{
		long x = 40 + 40 * (long)i;
		D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, borders[i]);
		slanted_quad((float)x, 450, (float)x + 32, 470, 1000, 1000, 0xffffffff, 0xffffffff, -1.0f, 1.0f);
		/* The lighter path uses the card's opaque white border even for transparent white. */
		DWORD opaque_alpha = light_asked_for() && borders[i] == 0x00ffffff ? 0xff000000 : 0;
		expect_rectangle(x, 450, x + 16, 470, 0xffffffffu, borders[i] | opaque_alpha);
		expect_rectangle(x + 16, 450, x + 32, 470, 0xffffffffu, 0xffc02020);
	}
	sampler_states(0, D3DTEXF_LINEAR, D3DTADDRESS_BORDER);
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff404040);
	slanted_quad(160, 450, 192, 470, 1000, 1000, 0xffffffff, 0xffffffff, -0.0625f, -0.0625f);
	expect_rectangle(160, 450, 192, 470, 0xffffffffu, 0xff603838);
	TEST_CHECK("pixel", "a border color of the stage's own (opaque, transparent white, radar_blip_rendering.cpp's "
		"0x46000000): outside the texture the border color, inside the texel, and under the linear filter "
		"the two weighed", drawn_as_expected("border colors"));
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(flat);
}

/* Checks the mip levels of flat textures and, with its last call, the border colors.
   Most tests draw an 8 x 8 texture of four levels, each level in one color, across quads 32 pixels wide at one w. The
   texture coordinate's change gives half a texel a pixel (magnified: level 0), 2 (one level down), 4 (two) or 16 (past
   the last: the last). texture_stage_set_sampler_flags's filters are 1, 1, 1 (the nearest level) or 2, 2, 2 (two levels
   weighed). */
static void test_mip_levels(void)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	stencil_mode(0);
	D3DTexture *levels = make_texture_of_levels();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)levels);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	test_level_filters();
	test_level_choices();
	test_levels_into_the_depth();
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(levels);
	test_levels_of_the_games_own();
	test_border_colors();
}

/* A flat texture on a stage whose mode reads a cube map is every face of it: two directions with the point filter, one
   over each quad */
static void test_flat_texture_on_a_cube_stage(void)
{
	D3DTexture *flat = make_face_texture(0);
	plain_program(MODE_CUBE, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
	sampler_states(0, D3DTEXF_POINT);
	unsigned long kinds[PIXEL_KINDS], kinds_after[PIXEL_KINDS];
	port_pixel_kind_counts(kinds);
	coordinate_quad(20, 110, 28, 118, plus_x);
	expect_rectangle(20, 110, 28, 118, 0xffffffffu, cube_texel(0, 2, 1));
	coordinate_quad(30, 110, 38, 118, minus_z);
	expect_rectangle(30, 110, 38, 118, 0xffffffffu, cube_texel(0, 1, 1));
	bool same = drawn_as_expected("flat texture on a cube stage");
	port_pixel_kind_counts(kinds_after);
	TEST_CHECK("pixel", "a flat texture on a stage whose mode reads a cube map is read as every face of it: "
		"the +x face's and the -z face's places read its texels (each draw counted)",
		same && kinds_after[FLAT_AS_CUBE] == kinds[FLAT_AS_CUBE] + 2);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(flat);
}

/* A volume through the point filter */
static void test_volume_at_its_texels(D3DVolumeTexture *volume)
{
	plain_program(MODE_VOLUME, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)volume);
	sampler_states(0, D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	unsigned long kinds[PIXEL_KINDS], kinds_after[PIXEL_KINDS];
	port_pixel_kind_counts(kinds);
	/* the point filter at texel centers, over q = 2 too */
	static DWORD const at[5][3] = { { 0, 0, 0 }, { 3, 1, 2 }, { 1, 2, 3 }, { 2, 3, 1 }, { 3, 3, 3 } };
	for (int i = 0; i < 5; i++)
	{
		float q = i == 4 ? 2.0f : 1.0f;
		float const place[4][4] = { { ((float)at[i][0] + 0.5f) / 4.0f * q, ((float)at[i][1] + 0.5f) / 4.0f * q,
			((float)at[i][2] + 0.5f) / 4.0f * q, q } };
		coordinate_quad(40.0f + 10.0f * (float)i, 110, 48.0f + 10.0f * (float)i, 118, place);
		expect_rectangle(40 + 10 * i, 110, 48 + 10 * i, 118, 0xffffffffu,
			volume_texel(at[i][0], at[i][1], at[i][2]));
	}
	bool same = drawn_as_expected("volume texels");
	port_pixel_kind_counts(kinds_after);
	TEST_CHECK("pixel", "a volume under mode 2 through the point filter: the texel at the three coordinates "
		"over q, in the swizzled volume's order (read in memory unless the backend draws alone)",
		same && (g_drawing && !g_checking ? kinds_after[VOLUME_PIXELS] == kinds[VOLUME_PIXELS] :
			kinds_after[VOLUME_PIXELS] >= kinds[VOLUME_PIXELS] + 5 * 64));
}

/* Draw one 8 x 8 sample in the row starting at (100, 110) and mark its expected color. */
static inline __attribute__((always_inline)) void draw_sample(int i, float const coordinates[4][4], DWORD color)
{
	int const left = 100 + 10 * i;
	coordinate_quad((float)left, 110, (float)(left + 8), 118, coordinates);
	expect_rectangle(left, 110, left + 8, 118, 0xffffffffu, color);
}

/* Checks a volume read between two slices by the linear filter, then the address mode of the third coordinate.
   At texel centers across and down and halfway between slices 1 and 2, the eight texels weighed give the two slices'
   mean. The address modes come in sample_address_modes' order: 1.5 clamped reads slice 3, 1.375 wrapped slice 1, 1.125
   mirrored slice 3, and 1.5 in the border mode gives the stage's border color. */
static void test_volume_between_texels(void)
{
	sampler_states(0, D3DTEXF_LINEAR);
	float const middle[4][4] = { { 0.375f, 0.625f, 0.5f, 1.0f } };
	coordinate_quad(90, 110, 98, 118, middle);
	expect_rectangle(90, 110, 98, 118, 0xffffffffu, 0xff000000u | (70u << 16) | (130u << 8) | 100u);
	sampler_states(0, D3DTEXF_POINT);
	static float const ws[4] = { 1.5f, 1.375f, 1.125f, 1.5f };
	static DWORD const slices[4] = { 3, 1, 3, 0 };
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff336699u);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, sample_address_modes[i]);
		float const place[4][4] = { { 0.125f, 0.875f, ws[i], 1.0f } };
		draw_sample(i, place, sample_address_modes[i] == D3DTADDRESS_BORDER ? 0xff336699u : volume_texel(0, 3, slices[i]));
	}
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
	TEST_CHECK("pixel", "a volume through the linear filter weighs two slices, and the third address mode "
		"clamps, wraps, mirrors and gives the border color", drawn_as_expected("volume filter and address modes"));
}

/* Checks how a volume wraps and mirrors negative texture coordinates. Each draw puts one coordinate below zero
   and keeps the other two positive. A graphics card can give different remainders for signed division. */
static void test_volume_below_nought(void)
{
	for (int i = 0; i < 24; i++)
	{
		int const axis = i % 3, texel = -1 - i % 8;
		DWORD const mode = i < 12 ? D3DTADDRESS_WRAP : MIRROR_ADDRESS;
		float place[4][4] = { { 0.375f, 0.375f, 0.375f, 1.0f } };
		DWORD at_place[3] = { 1, 1, 1 };
		place[0][axis] = ((float)texel + 0.5f) / 4.0f;
		at_place[axis] = place_below_nought(mode, texel, 4);
		sampler_states(0, D3DTEXF_POINT, mode);
		D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, mode);
		draw_sample(i, place, volume_texel(at_place[0], at_place[1], at_place[2]));
	}
	sampler_states(0, D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	TEST_CHECK("pixel", "a volume at places below 0 on each axis is wrapped and mirrored as above 0",
		drawn_as_expected("volume places below 0"));
}

/* Check how a 5 x 3 flat texture wraps and mirrors negative coordinates on each axis.
   Neither side is a power of two. The coordinates are in texels. */
static void test_odd_sides_below_nought(void)
{
	D3DTexture *odd = D3DDevice_CreateTexture2(5, 3, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT rows;
	D3DTexture_LockRect(odd, 0, &rows, NULL, 0);
	for (DWORD y = 0; y < 3; y++)
		for (DWORD x = 0; x < 5; x++)
			writable_row(rows, y)[x] = volume_texel(x, y, 0);
	D3DTexture_UnlockRect(odd, 0);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)odd);
	for (int i = 0; i < 24; i++)
	{
		int const axis = i % 2, texel = -1 - i / 2 % 6;
		DWORD const mode = i < 12 ? D3DTADDRESS_WRAP : MIRROR_ADDRESS;
		float place[4][4] = { { 1.5f, 1.5f, 0.0f, 1.0f } };
		DWORD at_place[2] = { 1, 1 };
		place[0][axis] = (float)texel + 0.5f;
		at_place[axis] = place_below_nought(mode, texel, axis ? 3 : 5);
		sampler_states(0, D3DTEXF_POINT, mode);
		draw_sample(i, place, volume_texel(at_place[0], at_place[1], 0));
	}
	sampler_states(0, D3DTEXF_POINT);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(odd);
	TEST_CHECK("pixel", "a flat texture of 5 x 3 texels at places below 0 is wrapped and mirrored as above 0",
		drawn_as_expected("odd places below 0"));
}

/* Checks that a texture coordinate that is NaN, of either sign, counts as 0 where the program shows it as a color.
   This is texture mode 4 with no texture set. The first two draws have the NaN in the first coordinate, the other two in
   the second. */
static void test_coordinate_of_no_number(void)
{
	static DWORD const none[2] = { 0x7fc00000, 0xffc00000 };
	D3DDevice_SetTexture(0, NULL);
	plain_program(MODE_COORDINATES, FIRST_TEXTURE_REGISTER);
	for (int i = 0; i < 4; i++)
	{
		float coordinates[4][4] = { { 1.5f, 0.2f, 1.0f, 1.0f } };
		coordinates[0][i / 2] = *(float const *)&none[i % 2];
		draw_sample(i, coordinates, i < 2 ? 0xff0033ff : 0xffff00ff);
	}
	TEST_CHECK("pixel", "a coordinate that is no number is 0 where the program shows it as a color",
		drawn_as_expected("coordinates of no number as a color"));
}

/* A volume on a stage whose mode reads a flat texture: its first slice. A flat texture on a stage whose mode reads a
   volume: one slice (clamped, any third coordinate) */
static void test_volume_and_flat_stages(D3DVolumeTexture *volume)
{
	unsigned long kinds[PIXEL_KINDS], kinds_after[PIXEL_KINDS];
	port_pixel_kind_counts(kinds);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)volume);
	float const first[4][4] = { { 0.625f, 0.375f, 0.9f, 1.0f } };
	draw_sample(4, first, volume_texel(2, 1, 0));
	D3DTexture *flat = make_face_texture(1);
	plain_program(MODE_VOLUME, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
	draw_sample(5, first, cube_texel(1, 2, 1));
	bool const same = drawn_as_expected("volume and flat stages");
	port_pixel_kind_counts(kinds_after);
	TEST_CHECK("pixel", "a volume on a stage whose mode reads a flat texture is read as its first slice, and a "
		"flat texture on a stage whose mode reads a volume as one slice (each draw counted)",
		same && kinds_after[VOLUME_AS_FLAT] == kinds[VOLUME_AS_FLAT] + 1 &&
			kinds_after[FLAT_AS_VOLUME] == kinds[FLAT_AS_VOLUME] + 1);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(flat);
}

/* A volume on a stage whose mode reads a cube map is its first slice on every face */
static void test_volume_on_a_cube_stage(D3DVolumeTexture *volume)
{
	unsigned long kinds[PIXEL_KINDS], kinds_after[PIXEL_KINDS];
	port_pixel_kind_counts(kinds);
	plain_program(MODE_CUBE, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)volume);
	draw_sample(14, plus_x, volume_texel(2, 1, 0));
	draw_sample(15, minus_z, volume_texel(1, 1, 0));
	bool same = drawn_as_expected("volume on a cube stage");
	port_pixel_kind_counts(kinds_after);
	TEST_CHECK("pixel", "a volume on a stage whose mode reads a cube map is read as its first slice on every "
		"face: the +x face's and the -z face's places read slice 0's texels (each draw counted)",
		same && kinds_after[VOLUME_AS_CUBE] == kinds[VOLUME_AS_CUBE] + 2 &&
			kinds_after[FLAT_AS_CUBE] == kinds[FLAT_AS_CUBE]);
}

/* Checks which mip level of a volume is read at half a texel, 2 texels and 4 texels per pixel.
   For a change of r texels per pixel, the point mip filter takes the nearest available level to log2(r).
   Half a texel per pixel therefore selects level 0. Each level halves the volume's depth as well as its sides. */
static void test_volume_levels(D3DVolumeTexture *levels)
{
	plain_program(MODE_VOLUME, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)levels);
	sampler_states(0, D3DTEXF_POINT);
	for (int i = 0; i < 3; i++)
	{
		float span = texels_a_pixel[i] * 16.0f / 8.0f;
		float const left[4][4] = { { 0.0f, 0.5f, 0.3f, 1.0f } }, right[4][4] = { { span, 0.5f, 0.3f, 1.0f } };
		edge_quad(170.0f + 20.0f * (float)i, 110, 186.0f + 20.0f * (float)i, 118, 1000, 1000, left, right);
		expect_rectangle(170 + 20 * i, 110, 186 + 20 * i, 118, 0xffffffffu, level_texel(0, i));
	}
	TEST_CHECK("pixel", "a volume's mip levels: half a texel a pixel reads level 0, 2 level 1, 4 level 2",
		drawn_as_expected("volume levels"));
	D3DDevice_SetTexture(0, NULL);
}

/* Makes two volumes and runs the tests that read them, most of them under mode 2 (the stage's three coordinates over q).
   The 4 x 4 x 4 volume matches the size and level count in placeholder_textures_create but uses A8R8G8B8.
   It holds the test's texels in swizzled order. The 8 x 8 x 8 volume has four levels, each level in one color.
   Two of the tests use no volume: test_odd_sides_below_nought and test_coordinate_of_no_number. */
static void test_volumes(void)
{
	D3DVolumeTexture *volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(4, 4, 4, 1, 0, D3DFMT_A8R8G8B8,
		D3DRTYPE_VOLUMETEXTURE);
	D3DVolumeTexture *levels = (D3DVolumeTexture *)D3DDevice_CreateTexture2(8, 8, 8, 4, 0, D3DFMT_A8R8G8B8,
		D3DRTYPE_VOLUMETEXTURE);
	D3DLOCKED_BOX box;
	TEST_CHECK("pixel", "volumes of 4 x 4 x 4 (one level) and 8 x 8 x 8 (four levels) are made",
		volume != NULL && levels != NULL);
	if (!volume || !levels)
		goto release;
	D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0);
	if (!box.pBits)
		goto failed;
	for (DWORD z = 0; z < 4; z++)
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 4; x++)
				((DWORD *)box.pBits)[swizzled(x, y, z, 4, 4, 4)] = volume_texel(x, y, z);
	D3DVolumeTexture_UnlockBox(volume, 0);
	for (UINT level = 0; level < 4; level++)
	{
		DWORD size = 8u >> level;
		D3DVolumeTexture_LockBox(levels, level, &box, NULL, 0);
		if (!box.pBits)
			goto failed;
		for (DWORD i = 0; i < size * size * size; i++)
			((DWORD *)box.pBits)[i] = level_texel(0, level);
		D3DVolumeTexture_UnlockBox(levels, level);
	}
	test_volume_at_its_texels(volume);
	test_volume_between_texels();
	test_volume_below_nought();
	test_odd_sides_below_nought();
	test_coordinate_of_no_number();
	test_volume_and_flat_stages(volume);
	test_volume_on_a_cube_stage(volume);
	test_volume_levels(levels);
	goto release;
failed:
	TEST_CHECK("pixel", "each volume level locks", false);
release:
	if (volume)
		D3DResource_Release(volume);
	if (levels)
		D3DResource_Release(levels);
}

/* Makes a 64 x 64 cube map of seven levels, each level of each face in one color. Returns NULL where the device gave
   none.
   The tests of a cube map's mip levels read it at a direction (mode 3), at three dot products (mode 11) and at the eye's
   reflection (mode 12), as the game's map programs read theirs. The place on a face is a part of the direction over its
   largest, from -1 to 1 across 64 texels, so a change of r / 32 a pixel is r texels a pixel. */
static D3DCubeTexture *make_cube_map_of_levels(void)
{
	D3DCubeTexture *faces = (D3DCubeTexture *)D3DDevice_CreateTexture2(64, 64, 1, 7, 0, D3DFMT_A8R8G8B8,
		D3DRTYPE_CUBETEXTURE);
	/* This check covers creation alone. The loop below locks and fills each face and level for the read tests. */
	TEST_CHECK("pixel", "a cube map with mip levels (64 x 64, seven levels, six faces) is made and every level of "
		"every face locks", faces != NULL);
	for (DWORD face = 0; faces && face < 6; face++)
		for (UINT level = 0; level < 7; level++)
		{
			D3DLOCKED_RECT locked;
			DWORD size = 64u >> level;
			D3DCubeTexture_LockRect(faces, face, level, &locked, NULL, 0);
			if (!locked.pBits)
			{
				TEST_CHECK("pixel", "each cube map level locks", false);
				D3DResource_Release(faces);
				return NULL;
			}
			for (DWORD i = 0; i < size * size; i++)
				((DWORD *)locked.pBits)[i] = level_texel(face, level);
			D3DCubeTexture_UnlockRect(faces, face, level);
		}
	return faces;
}

/* Modes 3 and 11 both change direction from (1, -0.7, 0.3) to (4, 2.8, 1.2) across 20 pixels.
   At a fraction t across, y/x = (3.5 t - 0.7) / (1 + 3 t). Its derivative is 5.6 / (1 + 3 t)^2.
   Multiplying by 32 texels and dividing by 20 pixels gives 8.96 / (1 + 3 t)^2 texels per pixel.
   The first two pixels read level 3, the next three level 2, the next five level 1 and the rest level 0. */
static level_run const changing_direction_runs[] = {
	{ 2, level_texel(0, 3) }, { 3, level_texel(0, 2) }, { 5, level_texel(0, 1) }, { 10, level_texel(0, 0) }
};

/* The cube map's levels under mode 3: the same at every pixel of a quad, then changing along it */
static void test_levels_of_a_cube_map(D3DCubeTexture *faces)
{
	D3DDevice_SetTexture(0, (D3DBaseTexture *)faces);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(MODE_CUBE, FIRST_TEXTURE_REGISTER);
	/* the direction 1, a, 0.3 (the +x face) with a from one edge of the quad to the other at one w: half a texel
	   a pixel reads level 0, 2 texels level 1, 4 level 2, 16 level 4 */
	static long const widths[4] = { 32, 16, 16, 4 }, lefts[4] = { 330, 370, 394, 418 };
	static DWORD const found[4] = { 0, 1, 2, 4 };
	for (int i = 0; i < 4; i++)
	{
		float half = texels_a_pixel[i] * (float)widths[i] / 64.0f;
		float left[4][4] = { { 1.0f, -half, 0.3f, 1.0f } }, right[4][4] = { { 1.0f, half, 0.3f, 1.0f } };
		edge_quad((float)lefts[i], 70, (float)(lefts[i] + widths[i]), 80, 1000, 1000, left, right);
		expect_rectangle(lefts[i], 70, lefts[i] + widths[i], 80, 0xffffffffu, level_texel(0, found[i]));
	}
	TEST_CHECK("pixel", "a cube map's mip levels under mode 3: the direction's change across a pixel gives the "
		"texels a pixel on the face; half a texel reads level 0, 2 level 1, 4 level 2, 16 level 4",
		drawn_as_expected("cube map levels"));
	{
		float left[4][4] = { { 1.0f, -0.7f, 0.3f, 1.0f } }, right[4][4] = { { 4.0f, 2.8f, 1.2f, 1.0f } };
		edge_quad(430, 70, 450, 80, 1000, 1000, left, right);
		expect_runs(430, 70, 80, changing_direction_runs, 4);
		/* and through 1/w: 1, -0.6, 0.3 at w 1000 to 1, 0.6, 0.3 at w 6000 across 48 pixels: a fraction t across is t
		   / (6 - 5 t) along, so the place changes by 38.4 * 6 / (6 - 5 t)^2 / 48 texels a pixel: level 0 for 40
		   pixels, level 1 for five, level 2 for three */
		static struct level_run const deep[3] = { { 40, level_texel(0, 0) }, { 5, level_texel(0, 1) },
			{ 3, level_texel(0, 2) } };
		float near_edge[4][4] = { { 1.0f, -0.6f, 0.3f, 1.0f } }, far_edge[4][4] = { { 1.0f, 0.6f, 0.3f, 1.0f } };
		edge_quad(460, 70, 508, 80, 1000, 6000, near_edge, far_edge);
		expect_runs(460, 70, 80, deep, 3);
	}
	TEST_CHECK("pixel", "a cube map's level is worked out at each pixel: where the direction's largest part "
		"changes across the quad, and where the quad goes into the depth, the levels change along it where the "
		"texels a pixel pass each bound", drawn_as_expected("cube map levels at each pixel"));
}

/* Tests linear filtering between mip levels of the large cube map and between texels of the 4 x 4 cube map.
   With point filtering, a stage that reads a flat texture must read texels and mip levels from the first face. */
static void test_filters_of_a_cube_map(D3DCubeTexture *faces)
{
	D3DCubeTexture *small = make_cube_map();
	/* the linear mip filter: two to the power 1.5 texels a pixel weighs levels 1 and 2 by a half each */
	float half = 2.82842712f * 16.0f / 64.0f;
	float left[4][4] = { { 1.0f, -half, 0.3f, 1.0f } }, right[4][4] = { { 1.0f, half, 0.3f, 1.0f } };
	sampler_states(0, D3DTEXF_LINEAR);
	edge_quad(520, 70, 536, 80, 1000, 1000, left, right);
	expect_rectangle(520, 70, 536, 80, 0xffffffffu, 0xff149050);
	/* the two filters on a face. The 4 x 4 cube map with the magnifying filter 1 (point) and the minifying one 2
	   (linear): the direction 1, a, 0.25 with a from -1 to 1 across two pixels is 2 texels a pixel, read at the
	   middle of column 1 and between rows 2 and 3, then rows 0 and 1: the two rows weighed by a half each. One
	   direction over a whole quad is magnified: the one texel */
	D3DDevice_SetTexture(0, (D3DBaseTexture *)small);
	sampler_states(0, D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	float left_edge[4][4] = { { 1.0f, -1.0f, 0.25f, 1.0f } }, right_edge[4][4] = { { 1.0f, 1.0f, 0.25f, 1.0f } };
	edge_quad(546, 70, 548, 80, 1000, 1000, left_edge, right_edge);
	expect_rectangle(546, 70, 547, 80, 0xffffffffu, 0xff1446a0);
	expect_rectangle(547, 70, 548, 80, 0xffffffffu, 0xff144628);
	float const still[4][4] = { { 1.0f, 0.6f, 0.3f, 1.0f } };
	coordinate_quad(556, 70, 566, 80, still);
	expect_rectangle(556, 70, 566, 80, 0xffffffffu, cube_texel(0, 1, 0));
	sampler_states(0, D3DTEXF_POINT);
	TEST_CHECK("pixel", "on a cube map the linear mip filter weighs two levels, and a face is read through the "
		"minifying filter where it is drawn small and through the magnifying filter where not",
		drawn_as_expected("cube map filters"));
	{
		/* a cube map on a stage whose mode reads a flat texture (the game draws so, and its program takes the stage's
		   texel): the first face is read as a flat texture, with its levels */
		float const places[2][4][4] = { { { 0.375f, 0.625f, 0, 1 } },
			{ { 0.875f, 0.125f, 0, 1 } } };
		plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)small);
		coordinate_quad(330, 130, 340, 140, places[0]);
		expect_rectangle(330, 130, 340, 140, 0xffffffffu, cube_texel(0, 1, 2));
		coordinate_quad(344, 130, 354, 140, places[1]);
		expect_rectangle(344, 130, 354, 140, 0xffffffffu, cube_texel(0, 3, 0));
		D3DDevice_SetTexture(0, (D3DBaseTexture *)faces);
		slanted_quad(360, 130, 392, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 0.25f);
		expect_rectangle(360, 130, 392, 140, 0xffffffffu, level_texel(0, 0));
		slanted_quad(400, 130, 432, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
		expect_rectangle(400, 130, 432, 140, 0xffffffffu, level_texel(0, 1));
		slanted_quad(440, 130, 472, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 2.0f);
		expect_rectangle(440, 130, 472, 140, 0xffffffffu, level_texel(0, 2));
	}
	TEST_CHECK("pixel", "a cube map on a stage whose mode reads a flat texture is read as its first face: the "
		"texel at the two coordinates, and the face's levels where it is drawn small",
		drawn_as_expected("cube map on a flat stage"));
	if (small)
		D3DResource_Release(small);
}

/* Checks that modes 11 and 12 choose a mip level from how far the sample moves across a cube face per pixel.
   Stage 2 reads the seven-level cube map in the direction given by three dot products. Stage 3 reads it in
   the reflected eye direction. With the vector (0, 0, 1), the third coordinates give the three dot products.
   The fourth coordinates give the eye vector. */
static void test_levels_of_reflections(D3DCubeTexture *faces)
{
	D3DDevice_SetTexture(2, (D3DBaseTexture *)faces);
	D3DDevice_SetTexture(3, (D3DBaseTexture *)faces);
	static level_run const level_one[] = { { 16, level_texel(0, 1) } };
	static level_run const reflected_eye[] = {
		{ 6, level_texel(5, 2) }, { 3, level_texel(5, 1) }, { 7, level_texel(5, 0) }
	};
	struct reflected
	{
		long x, width;
		int output;
		float from[3], to[3], eye_from[3], eye_to[3];
		int count;
		level_run const *runs;
	} const draws[4] = {
		/* mode 11 at 1, a, 0.3, a from -0.5 to 0.5 across 16 pixels: 2 texels a pixel, level 1 of the +x face */
		{ 330, 16, 0, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, { 0, 0, 1 }, { 0, 0, 1 }, 1, level_one },
		/* mode 11 with the largest part changing, as the mode 3 quad above */
		{ 354, 20, 0, { 1, -0.7f, 0.3f }, { 4, 2.8f, 1.2f }, { 0, 0, 1 }, { 0, 0, 1 }, 4,
			changing_direction_runs },
		/* mode 12: the eye 0, 0, 1 reflected about 1, a, 0.3 with a from -0.5 to 3 across 16 pixels is 0.6 n / (n
		   . n) less the eye, on the -z face, read at about 4 texels a pixel at the left and half a texel at the
		   right: level 2 for six pixels, level 1 for three, then level 0 */
		{ 382, 16, 1, { 1, -0.5f, 0.3f }, { 1, 3.0f, 0.3f }, { 0, 0, 1 }, { 0, 0, 1 }, 3, reflected_eye },
		/* mode 12 with the eye the vector itself: its reflection is the vector, read as mode 11 reads it */
		{ 406, 16, 1, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, 1, level_one } };
	for (unsigned i = 0; i < sizeof(draws) / sizeof(draws[0]); i++)
	{
		float left[4][4] = { { 0.5f, 0.5f, 0, 1 } }, right[4][4] = { { 0.5f, 0.5f, 0, 1 } };
		for (int row = 0; row < 3; row++)
		{
			left[1 + row][0] = left[1 + row][1] = right[1 + row][0] = right[1 + row][1] = 9;
			left[1 + row][2] = draws[i].from[row];
			left[1 + row][3] = draws[i].eye_from[row];
			right[1 + row][2] = draws[i].to[row];
			right[1 + row][3] = draws[i].eye_to[row];
		}
		reflection_program(draws[i].output);
		edge_quad((float)draws[i].x, 110, (float)(draws[i].x + draws[i].width), 120, 1000, 1000, left, right);
		expect_runs(draws[i].x, 110, 120, draws[i].runs, draws[i].count);
	}
	TEST_CHECK("pixel", "a cube map read at three dot products (mode 11) and at the eye's reflection (mode 12) "
		"takes its level from the change of the place on the face across a pixel, as mode 3 does",
		drawn_as_expected("reflection mode levels"));
}

struct dot_product_edge { float stage[4][4]; };

/* Set the four stages' coordinates at one edge. Only stage 1's third component varies across the quad. */
static inline __attribute__((always_inline)) constexpr dot_product_edge make_dot_product_edge(float z)
{
	return { { { 0.5f, 0.5f, 0, 1 }, { 9, 9, z, 0 }, { 9, 9, 0.5f, 0 } } };
}

/* Checks that a flat texture read at two dot products takes its mip level from how much the products change across
   a pixel, even where the quad goes into the depth. Then checks mip levels in the cube map's reflection modes. */
static void test_levels_of_dot_products(D3DCubeTexture *faces)
{
	static DWORD const vector_texels[2] = { 0xff8080ff, 0xff8080c0 };
	D3DTexture *vectors[2];
	for (int n = 0; n < 2; n++)
		vectors[n] = make_plain_texture(2, vector_texels[n]);
	D3DTexture *levels = make_texture_of_levels();
	for (DWORD stage = 0; stage < 4; stage++)
		sampler_states(stage, D3DTEXF_POINT);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[0]);
	D3DDevice_SetTexture(2, (D3DBaseTexture *)levels);
	dot_product_program();
	static dot_product_edge const left = make_dot_product_edge(0);
	for (int i = 0; i < 4; i++)
	{
		long x = 330 + 40 * (long)i;
		dot_product_edge const right = make_dot_product_edge(texels_a_pixel[i] * 4.0f);
		edge_quad((float)x, 90, (float)x + 32, 100, 1000, 1000, left.stage, right.stage);
		expect_rectangle(x, 90, x + 32, 100, 0xffffffffu, level_colors[i]);
	}
	/* With blue 0xc0 the vector's length is 64 / 127. The dot product changes by about 2 texels per pixel
	   instead of 4, so the point filter reads level 1. */
	D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[1]);
	static dot_product_edge const right = make_dot_product_edge(16.0f);
	edge_quad(490, 90, 522, 100, 1000, 1000, left.stage, right.stage);
	expect_rectangle(490, 90, 522, 100, 0xffffffffu, level_colors[1]);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[0]);
	/* through 1/w: the third coordinate from 0 at w 1000 to 6 at w 6000 across 40 pixels: 48 * 6 / (6 - 5 t)^2 /
	   40 texels a pixel at a fraction t across: level 0 for 30 pixels, level 1 for five, level 2 for four, level
	   3 in the last */
	level_run const deep[4] = { { 30, level_colors[0] }, { 5, level_colors[1] }, { 4, level_colors[2] },
		{ 1, level_colors[3] } };
	static dot_product_edge const far_edge = make_dot_product_edge(6.0f);
	edge_quad(530, 90, 570, 100, 1000, 6000, left.stage, far_edge.stage);
	expect_runs(530, 90, 100, deep, 4);
	TEST_CHECK("pixel", "a flat texture read at two dot products (mode 9) takes its level from the products' "
		"change across a pixel: the coordinates' change times the vector, at each pixel where the quad goes "
		"into the depth", drawn_as_expected("dot-product read levels"));
	test_levels_of_reflections(faces);
	for (DWORD stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, NULL);
	D3DResource_Release(vectors[0]);
	D3DResource_Release(vectors[1]);
	D3DResource_Release(levels);
}

/* Triangles with corners far outside the window (cut at the guard lines, 2,047 pixels out, for both paths alike). The
   game's 3D draws have them: the ground under the eye, cut at the near plane. Within a viewport of 290 x 35: a
   triangle in one color whose top edge lies on row 262, from two million pixels left of the window to three million
   right of it, and whose third corner is four million below: every pixel from row 262 down, none above */
static void test_triangles_far_outside(void)
{
	set_viewport(330, 250, 290, 35);
	plain_program(0, VERTEX_COLOR_REGISTER);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	corner(-2000000.0f, 262, 1000, 0xff3060c0);
	corner(3000000.0f, 262, 3000, 0xff3060c0);
	corner(320, 4000000.0f, 2000, 0xff3060c0);
	D3DDevice_End();
	expect_rectangle(330, 262, 620, 285, 0xffffffffu, 0xff3060c0);
	/* two triangles that share an edge across the viewport, every corner thousands of pixels out and at its own w,
	   added to the target (the blend factors one and one): each pixel is drawn once, by one triangle or the other,
	   none on the shared edge left out or drawn twice */
	set_viewport(330, 285, 290, 35);
	enable_additive_blend();
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(-5000, -2000, 1000, 0x00404040);
	corner(6000, -4000, 2000, 0x00404040);
	corner(5900, 2600, 3000, 0x00404040);
	corner(-5200, 4500, 1500, 0x00404040);
	D3DDevice_End();
	expect_rectangle(330, 285, 620, 320, 0xffffffffu, 0xff404040);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	set_viewport(0, 0, g_width, g_height);
	TEST_CHECK("pixel", "triangles with corners far outside the window (millions of pixels, and thousands with "
		"a shared edge across the viewport) cover their pixels once each, the same from both paths",
		drawn_as_expected("triangles far outside the window"));
}

/* Send vertex register 13 to fog output 5 and mix vertex and fog colors by the fog register's alpha.
   The final combiner takes that alpha as A, the vertex color as B and the fog color as C. */
static void load_fog_programs(void)
{
	static own_move const fog_program[5] = { { 8, 9 }, { 10, 10 }, { 11, 11 }, { 12, 12 }, { 13, 5 } };
	load_own_program(fog_program, 5);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_FOGCOLOR, 0x002040c0);
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS;
	g_program.PSFinalCombinerInputsABCD = combiner_inputs(ALPHA_INPUT | FOG_REGISTER, V0, FOG_REGISTER);
	g_program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | V0) << 8;
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* Check the endpoints, a quarter of the vertex color and clamping on either side of the range. */
static void test_fog_factors(void)
{
	static float const factors[5] = { 1.0f, 0.0f, 0.25f, 2.0f, -1.0f };
	static DWORD const colors[5] = { 0xffffffff, 0xff2040c0, 0xff5870d0, 0xffffffff, 0xff2040c0 };
	for (int i = 0; i < 5; i++)
	{
		long x = 40 + 40 * (long)i;
		D3DDevice_SetVertexData4f(13, factors[i], 0.0f, 0.0f, 1.0f);
		quad((float)x, 390, (float)x + 32, 410, 1000, 1000, 0xffffffff);
		expect_rectangle(x, 390, x + 32, 410, 0xffffffffu, colors[i]);
	}
	TEST_CHECK("pixel", "fog: the vertex program's fog output is the fog register's alpha; a final combiner that "
		"mixes by it gives the pixel at 1, the fog color at 0, a quarter of the pixel at 0.25, and keeps the "
		"factor within 0 to 1", drawn_as_expected("fog factors"));
}

/* Check that infinities clamp to their respective endpoints, either sign of NaN gives zero
   and the largest finite factor gives one. */
static void test_extreme_fog_factors(void)
{
	static DWORD const ends[5] = { 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00000, 0x7f7fffff };
	for (int i = 0; i < 5; i++)
	{
		long x = 280 + 40 * (long)i;
		D3DDevice_SetVertexData4f(13, *(float const *)&ends[i], 0.0f, 0.0f, 1.0f);
		quad((float)x, 420, (float)x + 32, 440, 1000, 1000, 0xffffffff);
		expect_rectangle(x, 420, x + 32, 440, 0xffffffffu, i == 0 || i == 4 ? 0xffffffff : 0xff2040c0);
	}
	TEST_CHECK("pixel", "fog: an infinite factor is the end of 0 to 1 it lies past, and one that is no number is 0",
		drawn_as_expected("fog factors that are no finite number"));
}

/* Check perspective interpolation from factor 0 at w 1000 to 1 at w 9000.
   At fraction t across the screen the factor is t / (9 - 8 t), or a quarter at three quarters across. */
static void test_fog_through_w(void)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
	corner(280, 390, 1000, 0xffffffff);
	D3DDevice_SetVertexData4f(13, 1.0f, 0.0f, 0.0f, 1.0f);
	corner(600, 390, 9000, 0xffffffff);
	corner(600, 410, 9000, 0xffffffff);
	D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
	corner(280, 410, 1000, 0xffffffff);
	D3DDevice_End();
	bool weighed = true;
	unsigned bytes = g_width * g_height * 4;
	port_backend_read_back_buffer(g_read, bytes);
	for (long y = 390; y < 410; y++)
		for (long x = 280; x < 600; x++)
		{
			float t = ((float)(x - 280) + 0.5f) / 320.0f, factor = t / (9.0f - 8.0f * t);
			DWORD const red = (DWORD)(factor * 255.0f + (1.0f - factor) * 32.0f + 0.5f);
			DWORD const green = (DWORD)(factor * 255.0f + (1.0f - factor) * 64.0f + 0.5f);
			DWORD const blue = (DWORD)(factor * 255.0f + (1.0f - factor) * 192.0f + 0.5f);
			DWORD const wanted = 0xff000000u | (red << 16) | (green << 8) | blue;
			if (!check_gradient_pixel(x, y, wanted))
				weighed = false;
		}
	TEST_CHECK("pixel", "the fog factor across a quad that goes into the depth is weighed through 1/w, as "
		"the colors are: a quarter of the way to the pixel's own color three quarters of the way across",
		weighed);
}

/* Check that the factor defaults to one with fog disabled or the fog output unwritten. */
static void test_default_fog_factor(void)
{
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
	D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
	quad(40, 420, 72, 440, 1000, 1000, 0xffffffff);
	expect_rectangle(40, 420, 72, 440, 0xffffffffu, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
	/* the same program without the instruction that writes the fog output */
	load_own_program(textures_program, 4);
	quad(80, 420, 112, 440, 1000, 1000, 0xffffffff);
	expect_rectangle(80, 420, 112, 440, 0xffffffffu, 0xffffffff);
	TEST_CHECK("pixel", "with fog off, or under a vertex program that writes no fog output, the factor is 1: the "
		"pixel as it is", drawn_as_expected("fog off, no fog output"));
}

/* Check how fog mixes with the vertex color across a quad. The game enables fog at startup
   (render_device.cpp) and sets its color in render_queue.cpp. */
static void test_fog(void)
{
	load_fog_programs();
	test_fog_factors();
	test_extreme_fog_factors();
	test_fog_through_w();
	test_default_fog_factor();
}

/* The frame of the texture stages. Where its draws lie in the window, for whoever adds one (a draw that blends with
   what is there must have a place of its own):

       rows 20 to 60      the texture through 1/w
       rows 70 to 140     columns 40 to 320 hold the color gradients, which the test reads back directly.
                          Rows 110 to 118, columns 20 to 350, also hold the volume and shadow map reads,
                          textures read as another type, negative coordinates on flat and volume textures,
                          and NaN coordinates shown as colors.
                          Columns 330 to 570 hold the mip levels of cube maps and dot-product reads.
       rows 150 to 240    the stencil tests
       rows 250 to 320    columns 40 to 160 the cube map and dot-product reads, 170 to 313 a swizzled target read as a
                          texture twice, 330 to 620 the triangles far outside the window
       rows 330 to 380    the mip levels
       rows 390 to 440    fog
       rows 450 to 470    the border colors */
static void draw_stage_frame(void)
{
	set_stage_states();
	test_weighing_through_w();
	test_stencil_modes();
	test_stencil_operations();
	test_cube_map();
	test_mip_levels();
	D3DCubeTexture *faces = make_cube_map_of_levels();
	test_levels_of_a_cube_map(faces);
	test_filters_of_a_cube_map(faces);
	test_flat_texture_on_a_cube_stage();
	test_volumes();
	test_shadow_map();
	test_light_pass_depth();
	test_fans_into_a_swizzled_target();
	test_picture_averaged_often();
	test_swizzled_target_read();
	test_targets_that_share_memory();
	test_levels_of_dot_products(faces);
	if (faces)
		D3DResource_Release(faces);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	test_triangles_far_outside();
	test_fog();
	/* with the check, the backend's image of test_swizzled_target_read's target (still held) is compared with the
	   memory at the frame's present, and agrees */
	unsigned long before[SWIZZLED_COUNTS], after[SWIZZLED_COUNTS];
	port_swizzled_counts(before);
	present();
	port_swizzled_counts(after);
	TEST_CHECK("pixel", "with the check, the backend's image of a swizzled target is compared with the memory at a "
		"presented frame and agrees (none compared without the check)",
		g_swizzled_read != NULL && after[SWIZZLED_DIFFERENT] == before[SWIZZLED_DIFFERENT] &&
			after[SWIZZLED_COMPARED] == before[SWIZZLED_COMPARED] + (g_checking ? 1u : 0u));
	if (g_swizzled_read)
		D3DResource_Release(g_swizzled_read);
	g_swizzled_read = NULL;
}

#endif
