/* port/graphics/passed_test.cpp: tests the device's list of what the game asks
   for and the drawing code ignores or handles with a fallback.
   graphics_passed.c says how settings and draws are counted.
   HALO2_PORT_PASSED_OVER turns the list on. The program draws one small scene
   and checks the counts. test.py runs it with the setting and without, and
   reads the list it leaves.

   Start at main. The counts add up over the whole run, so a group of checks
   can rely on the groups before it. Keep their order. A draw, a clear or a
   setting added to one group can change the counts that later groups expect.

   The program's argument says which run it is:

   on      the scene's counts are checked, a function below for each part tested
   off     the setting is absent or "0", and nothing is counted
   stop    as on, but the program ends without its exit-time functions, as a
           run the port stops does. The list must be in its file if it is
           written as the run goes, and not if it is written at the end alone
   beside  as on, and another thread ends the program while this one goes on
           drawing, as a closed window does. The list written then is put
           aside, for test.py to look at (it is whole), and none comes after it
   full    as on, but after the checks a file cannot grow. This simulates a
           full disk. The list of an earlier run must stay as it was, with no
           half of a new one beside it

   Every run prints three pixels on the "note pixel" line. test.py checks
   that counting leaves those three pixels unchanged. */

#include "test_scenes.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	DRAW_AFTER_RENAME_US = 200000, DRAW_BEFORE_EXIT_US = 100000,
	WIREFRAME_FILL = 0x1b01, UNKNOWN_BLEND_FACTOR = 0x309, UNKNOWN_RENDER_STATE = 0x60
};

/* a corner at a place of the window, with its color and texture coordinates */
static void corner(float x, float y, DWORD color, float u, float v)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	D3DDevice_SetVertexData4f(texture_program[0].from, u, v, 0.0f, 1.0f);
	send_position(D3DVSDE_VERTEX, x, y);
}

/* one draw: a square 32 pixels on a side, one vertex color, coordinates from 0 to 16 */
static void sheet(float x, float y, DWORD color)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(x, y, color, 0, 0);
	corner(x + 32, y, color, 16, 0);
	corner(x + 32, y + 32, color, 16, 16);
	corner(x, y + 32, color, 0, 16);
	D3DDevice_End();
}

static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT];
static D3DPIXELSHADERDEF g_def;

/* Select a pixel program that shows the first stage's texel, or the vertex color
   if READS is 0. COMPARE is its compare word (PSCompareMode), for texture modes
   that compare the coordinates with 0. The device supports none of these modes
   and counts draws with a nonzero word separately. */
static void program(int reads, DWORD compare)
{
	show_register(&g_def, reads ? MODE_FLAT : 0, reads ? T0 : V0, 0, compare);
}

/* the first stage's texel under the fog: the final sum weighs it against
   the fog's color by the fog factor (A the fog register's alpha, B the
   texel, C the fog's color) */
static void fog_program(void)
{
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = MODE_FLAT;
	g_def.PSCombinerCount = FINAL_COMBINER_ONLY;
	g_def.PSFinalCombinerInputsABCD = combiner_inputs(ALPHA_INPUT | FOG_REGISTER, T0, FOG_REGISTER);
	g_def.PSFinalCombinerInputsEFG = (ALPHA_INPUT | T0) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

/* a pixel of the frame as the backend holds it; g_pixels has all of them then */
static DWORD pixel(int x, int y)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	return g_pixels[y * WIDTH + x];
}

/* the counts as graphics_passed.c gives them: a state's, the whole list's, and
   those of the three calls counted apart */
static unsigned long row[5], totals[6], others[3];

/* Return 1 if all five counts for this state match. A negative stage selects
   a render state. The first four counts cover values the device uses (done),
   values that match what it does anyway (same), unknown values of states it
   reads (value), and other settings it ignores (over). The last count covers
   draws to which a setting in the value or over group applies. */
static int row_is(int stage, DWORD state, unsigned long done, unsigned long same, unsigned long value,
	unsigned long over, unsigned long draws)
{
	port_passed_counts_of(stage, state, row);
	if (row[0] == done && row[1] == same && row[2] == value && row[3] == over && row[4] == draws)
		return 1;
	printf("note state 0x%lx of %d: done %lu, same %lu, value %lu, over %lu, draws %lu\n", (unsigned long)state, stage,
		row[0], row[1], row[2], row[3], row[4]);
	return 0;
}

/* whether the whole list has these counts: the draws, the clears, the draws
   with no pixel program (BARE) and those of them with a texture on the first
   stage, the draws with a compare word, the clears with a bit not known */
static int totals_are(unsigned long draws, unsigned long clears, unsigned long bare, unsigned long bare_textured,
	unsigned long compare, unsigned long bits)
{
	port_passed_totals(totals);
	if (totals[0] == draws && totals[1] == clears && totals[2] == bare && totals[3] == bare_textured &&
		totals[4] == compare && totals[5] == bits)
		return 1;
	printf("note totals: draws %lu, clears %lu, no program %lu, of them textured %lu, compare word %lu, clear bits %lu\n",
		totals[0], totals[1], totals[2], totals[3], totals[4], totals[5]);
	return 0;
}

static D3DTexture *g_texture;

/* the targets, the program and the states of the scene, and a texture of one
   color on the first stage */
static void set_scene(void)
{
	D3DLOCKED_RECT r;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	g_texture = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(g_texture, 0, &r, NULL, 0);
	for (int y = 0; y < 16; y++)
		for (int x = 0; x < 16; x++)
			((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = 0xff40c080u;
	D3DTexture_UnlockRect(g_texture, 0);
	/* (the third address mode is left as it is: a flat read does not use it) */
	set_sampler_filters(0, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTexture(0, g_texture);
	program(1, 0);
}

/* Clear the scene and draw its first textured square with three unsupported states or values. */
static void start_sample_scene(void)
{
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_FILLMODE, WIREFRAME_FILL);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, UNKNOWN_BLEND_FACTOR);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 1);
	sheet(100, 100, 0xffffffff);
}

enum { SAMPLE_TEXEL = 116 * WIDTH + 116, SAMPLE_COLOR = 116 * WIDTH + 216, SAMPLE_CLEAR = 116 * WIDTH + 300 };

/* Report the textured square, the bare square and the background from one readback. */
static void report_samples(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	printf("note pixel %08lx %08lx %08lx\n", (unsigned long)g_pixels[SAMPLE_TEXEL],
		(unsigned long)g_pixels[SAMPLE_COLOR], (unsigned long)g_pixels[SAMPLE_CLEAR]);
}

/* without the setting: the same scene, and nothing counted */
static void nothing_counted(void)
{
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	start_sample_scene();
	D3DDevice_SetPixelShader(0);
	sheet(200, 100, 0xff0000ff);
	report_samples();
	TEST_CHECK("passed", "without the setting no draw or clear is counted", totals_are(0, 0, 0, 0, 0, 0) &&
		port_passed_unset_of(-1, D3DRS_ZFUNC) == 0 && port_passed_unset_of(0, D3DTSS_MAXANISOTROPY) == 0);
	TEST_CHECK("passed", "without the setting no set is counted", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 0, 0) &&
		row_is(-1, D3DRS_SRCBLEND, 0, 0, 0, 0, 0) && row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 0, 0));
}

/* three of the four kinds a state's set is counted as: done, same and over */
static void three_kinds(void)
{
	TEST_CHECK("passed", "a read state with a value its reader knows: done", row_is(-1, D3DRS_CULLMODE, 1, 0, 0, 0, 0));
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 0);
	TEST_CHECK("passed", "a clear is counted", totals_are(0, 1, 0, 0, 0, 0));
	/* lighting off is what a device of vertex programs does anyway */
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
	TEST_CHECK("passed", "a state not read, with the value the device does anyway: same",
		row_is(-1, D3DRS_LIGHTING, 0, 1, 0, 0, 0));
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 1);
	TEST_CHECK("passed", "the same state with another value: over", row_is(-1, D3DRS_LIGHTING, 0, 1, 0, 1, 0));
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
	/* triangles as lines (0x1b01) where the device fills them */
	D3DDevice_SetRenderState(D3DRS_FILLMODE, WIREFRAME_FILL);
	TEST_CHECK("passed", "a state not read, with another value: over", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 1, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw under it is counted for it", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 1, 1) &&
		totals_are(1, 1, 0, 0, 0, 0));
	TEST_CHECK("passed", "and for no state that is carried out", row_is(-1, D3DRS_LIGHTING, 0, 2, 0, 1, 0) &&
		row_is(-1, D3DRS_CULLMODE, 1, 0, 0, 0, 0));
	D3DDevice_SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "set right again, a draw is counted for it no longer",
		row_is(-1, D3DRS_FILLMODE, 0, 1, 0, 1, 1));
}

/* Check which draws are counted for a state that they read before the game has set it.
   At the end, check a state that graphics_passed.c has no rule for. */
static void states_never_set(void)
{
	/* Both draws in three_kinds read the unset depth clip control and the
	   cull mode set by set_scene. Neither uses the depth test, points or stage 1. */
	TEST_CHECK("passed", "a read state never set: each draw is counted for it",
		port_passed_unset_of(-1, D3DRS_DEPTHCLIPCONTROL) == 2);
	TEST_CHECK("passed", "a state that was set: none", port_passed_unset_of(-1, D3DRS_CULLMODE) == 0 &&
		port_passed_unset_of(-1, D3DRS_COLORWRITEENABLE) == 0 && port_passed_unset_of(-1, D3DRS_LINEWIDTH) == 0 &&
		port_passed_unset_of(0, D3DTSS_ADDRESSU) == 0);
	TEST_CHECK("passed", "a state read under a switch that is off, or by another kind of draw: none",
		port_passed_unset_of(-1, D3DRS_ZFUNC) == 0 && port_passed_unset_of(-1, D3DRS_POINTSPRITEENABLE) == 0 &&
		port_passed_unset_of(-1, D3DRS_SHADOWFUNC) == 0);
	TEST_CHECK("passed", "a state not read: none", port_passed_unset_of(-1, D3DRS_SPECULARENABLE) == 0);
	TEST_CHECK("passed", "a stage state never set, on the stage the draws read",
		port_passed_unset_of(0, D3DTSS_MAXANISOTROPY) == 2);
	TEST_CHECK("passed", "and on a stage they do not read: none", port_passed_unset_of(1, D3DTSS_MAXANISOTROPY) == 0);
	TEST_CHECK("passed", "a stage state read by another kind of read (the border's color, the pushing mode's "
		"matrix): none",
		port_passed_unset_of(0, D3DTSS_BORDERCOLOR) == 0 && port_passed_unset_of(0, D3DTSS_BUMPENVMAT00) == 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	TEST_CHECK("passed", "once set, no draw more", port_passed_unset_of(-1, D3DRS_DEPTHCLIPCONTROL) == 2);
	TEST_CHECK("passed", "with the depth test on, its function is read", port_passed_unset_of(-1, D3DRS_ZFUNC) == 1);
	/* a state the game's source does not name */
	D3DDevice_SetRenderState((D3DRENDERSTATETYPE)UNKNOWN_RENDER_STATE, 7);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a state with no rule: over, and its draws counted", row_is(-1, UNKNOWN_RENDER_STATE, 0, 0, 0, 1, 1));
	D3DDevice_SetRenderState((D3DRENDERSTATETYPE)UNKNOWN_RENDER_STATE, 0);
}

/* Check that the device counts an unknown blend factor when it is set
   and counts draws under that factor only while blending is on.
   Check that a draw reads the blend color only with a constant factor. */
static void values_and_switches(void)
{
	/* 0x309 is just past the recognized range 0x300 to 0x308.
	   The blend uses its default factor of 1. */
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, UNKNOWN_BLEND_FACTOR);
	TEST_CHECK("passed", "a read state with a value its reader does not know: value",
		row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the blend off no draw is counted for a blend factor",
		row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 0));
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	sheet(100, 100, 0xffffffff);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the blend on each draw is", row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 2));
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	TEST_CHECK("passed", "a factor the reader knows: done, and no draw more", row_is(-1, D3DRS_SRCBLEND, 1, 0, 1, 0, 2));
	/* the blend's constant color, never set: three draws were blended, none by it */
	TEST_CHECK("passed", "the blend's color, not set: not read by a blend with no constant factor",
		port_passed_unset_of(-1, D3DRS_BLENDCOLOR) == 0);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	TEST_CHECK("passed", "and read by one with a constant factor", port_passed_unset_of(-1, D3DRS_BLENDCOLOR) == 1);
}

/* Check that an ignored color key counts against a draw only when
   the draw reads that stage's texture. Also check how the device
   counts coordinate choices, unknown address modes and reads of
   unset stage states. */
static void stage_states(void)
{
	/* a color key: the texel's own color is drawn, not the key's answer */
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 1);
	D3DDevice_SetTextureStageState(1, D3DTSS_COLORKEYOP, 1);
	TEST_CHECK("passed", "a stage state not read, with another value: over",
		row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0) &&
		row_is(1, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw that reads a texel on the stage is counted for it",
		row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 1));
	TEST_CHECK("passed", "and not for a stage with no texture", row_is(1, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0));
	program(0, 0);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw whose program reads no texel there is not",
		row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 1));
	program(1, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_COLORKEYOP, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	TEST_CHECK("passed", "a stage's own coordinates: same", row_is(1, D3DTSS_TEXCOORDINDEX, 0, 1, 0, 0, 0));
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
	TEST_CHECK("passed", "another stage's: over", row_is(1, D3DTSS_TEXCOORDINDEX, 0, 1, 0, 1, 0));
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	/* an address mode past the four the reader knows */
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 7);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a stage state's value its reader does not know: value, its draw counted",
		row_is(0, D3DTSS_ADDRESSU, 1, 0, 1, 0, 1));
	/* the border's address mode reads the border's color, which was never set */
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the border's address mode the border's color is read",
		port_passed_unset_of(0, D3DTSS_BORDERCOLOR) == 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	TEST_CHECK("passed", "the third address mode, not set: not read by a flat texture's read",
		port_passed_unset_of(0, D3DTSS_ADDRESSW) == 0);
}

/* Check the count of draws with fog on whose pixel program reads the fog register,
   and the count of those among them whose vertex program writes no fog output. */
static void fog_factor(void)
{
	unsigned long fog[2];
	port_passed_fog(fog);
	TEST_CHECK("passed", "control: no draw has read the fog register", fog[0] == 0 && fog[1] == 0);
	/* the fog's color, not set yet: read with fog on by a program that
	   reads the fog register, and by no other */
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
	sheet(400, 100, 0xffffffff);
	TEST_CHECK("passed", "the fog's color, not set: not read by a program that does not read the fog register",
		port_passed_unset_of(-1, D3DRS_FOGCOLOR) == 0);
	fog_program();
	sheet(400, 100, 0xffffffff);
	TEST_CHECK("passed", "and read by one that does", port_passed_unset_of(-1, D3DRS_FOGCOLOR) == 1);
	port_passed_fog(fog);
	/* this test's vertex program writes a place, a color and one
	   stage's coordinates, and no fog output */
	TEST_CHECK("passed", "with fog on such a draw is counted, and as one whose vertex program wrote no fog output",
		fog[0] == 1 && fog[1] == 1);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_FOGCOLOR, 0xff00ff);
	sheet(400, 100, 0xffffffff);
	port_passed_fog(fog);
	TEST_CHECK("passed", "with fog off a program that names the fog register is not counted",
		fog[0] == 1 && fog[1] == 1);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
	sheet(400, 100, 0xffffffff);
	port_passed_fog(fog);
	TEST_CHECK("passed", "with fog on it is again", fog[0] == 2 && fog[1] == 2);
	TEST_CHECK("passed", "the factor is then 1: the pixel is the texel, with nothing of the fog's color",
		pixel(416, 116) == 0xff40c080);
	program(1, 0);
	sheet(400, 100, 0xffffffff);
	port_passed_fog(fog);
	TEST_CHECK("passed", "a program that does not read the register is not counted", fog[0] == 2 && fog[1] == 2);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
}

/* Checks the draw and clear totals and reproduces the sample pixels from nothing_counted. */
static void picture_and_totals(void)
{
	start_sample_scene();
	port_passed_totals(totals);
	unsigned long draws = totals[0];
	TEST_CHECK("passed", "control: every draw so far had a pixel program", totals_are(draws, 2, 0, 0, 0, 0));
	D3DDevice_SetPixelShader(0);
	sheet(200, 100, 0xff0000ff);
	TEST_CHECK("passed", "a draw with no pixel program, a texture on its first stage",
		totals_are(draws + 1, 2, 1, 1, 0, 0));
	D3DDevice_SetTexture(0, NULL);
	sheet(200, 100, 0xff0000ff);
	TEST_CHECK("passed", "and one with no texture there", totals_are(draws + 2, 2, 2, 1, 0, 0));
	D3DDevice_SetTexture(0, g_texture);
	program(1, 1);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw whose program has a compare word", totals_are(draws + 3, 2, 2, 1, 1, 0));
	program(1, 0);
	report_samples();
	TEST_CHECK("passed", "the scene is drawn as the device draws it: the texel, the bare color, the clear",
		g_pixels[SAMPLE_TEXEL] == 0xff40c080 && g_pixels[SAMPLE_COLOR] == 0xff0000ff &&
		g_pixels[SAMPLE_CLEAR] == 0xff102030);
	/* a clear of the depth alone, then one with a bit past the six known */
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH, 0, 1.0f, 0);
	TEST_CHECK("passed", "a clear of known bits has no unknown one", totals_are(draws + 3, 3, 2, 1, 1, 0));
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | 0x100, 0, 1.0f, 0);
	TEST_CHECK("passed", "a clear with a bit the clear does not know", totals_are(draws + 3, 4, 2, 1, 1, 1));
}

/* Check that calls for scissors, the back buffer's scale and the constant mode are
   counted only when their arguments differ from the game's own. */
static void calls_counted_apart(void)
{
	port_passed_others(others);
	TEST_CHECK("passed", "control: no scissors, scale or constant mode yet", !others[0] && !others[1] && !others[2]);
	static LONG rectangle[4] = { 10, 10, 20, 20 };
	D3DDevice_SetScissors(0, FALSE, NULL);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_SetShaderConstantMode(D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS);
	port_passed_others(others);
	TEST_CHECK("passed", "the game's own three calls are not counted", !others[0] && !others[1] && !others[2]);
	D3DDevice_SetScissors(1, FALSE, rectangle);
	D3DDevice_SetScissors(0, FALSE, NULL);
	D3DDevice_SetBackBufferScale(0.5f, 1.0f);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_SetShaderConstantMode(0);
	D3DDevice_SetShaderConstantMode(D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS);
	port_passed_others(others);
	TEST_CHECK("passed", "a scissor rectangle, a smaller back buffer and another constant mode are, once each",
		others[0] == 1 && others[1] == 1 && others[2] == 1);
}

/* In "beside" mode, rename the final report at exit, then give the drawing
   thread time to expose any further write at the original path.
   Register put_aside before the report registers its own exit handler, so
   that put_aside runs after it. */
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" int __cdecl rename(const char *from, const char *to);
static void __cdecl put_aside(void)
{
	char const *path = getenv("HALO2_PORT_PASSED_OVER");
	char aside[1100];
	sprintf(aside, "%s.last", path);
	rename(path, aside);
	usleep(DRAW_AFTER_RENAME_US);
}

extern "C" int __cdecl pthread_create(unsigned long *thread, void const *attributes,
	void *(__cdecl *start)(void *), void *argument);

/* Simulate a full disk by setting the file size limit to zero.
   Writes that would grow a file fail. */
struct file_limit { unsigned long now, most; };
extern "C" int __cdecl setrlimit(int which, file_limit const *limit);
typedef void (__cdecl *signal_answer)(int);
extern "C" signal_answer __cdecl signal(int number, signal_answer answer);
static void fill_the_disk()
{
	enum { LARGEST_FILE = 1, FILE_TOO_LARGE = 25 }; /* RLIMIT_FSIZE, SIGXFSZ */
	file_limit const none = {0, 0};
	signal(FILE_TOO_LARGE, (signal_answer)1); /* SIG_IGN: the write fails instead */
	setrlimit(LARGEST_FILE, &none);
}

/* In "beside" mode, exit from this thread while the main thread draws. */
static void *__cdecl end_program(void *)
{
	usleep(DRAW_BEFORE_EXIT_US);
	port_vulkan_end();
	exit(test_failures != 0);
	return NULL;
}

int main(int count, char **words)
{
	int stop = count > 1 && !strcmp(words[1], "stop"), beside = count > 1 && !strcmp(words[1], "beside");
	int full = count > 1 && !strcmp(words[1], "full");
	int on = stop || beside || full || (count > 1 && !strcmp(words[1], "on"));
	if (beside)
		atexit(put_aside);
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = 0;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL passed no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	set_scene();
	if (on)
	{
		three_kinds();
		states_never_set();
		values_and_switches();
		stage_states();
		fog_factor();
		picture_and_totals();
		calls_counted_apart();
	}
	else
		nothing_counted();
	printf("done %d\n", test_failures);
	if (stop)
	{
		fflush(NULL);
		_exit(test_failures != 0);
	}
	if (beside)
	{
		unsigned long thread;
		if (pthread_create(&thread, NULL, end_program, NULL) != 0)
			return 1;
		for (;;)
			sheet(300, 300, 0xff00ff00);
	}
	if (full)
		fill_the_disk();
	return test_end();
}
