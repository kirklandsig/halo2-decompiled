/* port/graphics/water_test.cpp tests how the game draws water with texture mode 6.
   Stage 0 reads a pair of bytes. Each of stages 1 through 3 uses four numbers to turn
   a pair into an offset for its own texture coordinates. See "the water" in graphics_pixel.c.

   Start at main for the five tests in order. The first checks individual reads against
   the rule. The others draw random quads, read textures drawn in the same frame, alternate
   between targets that share memory, and update individual mip levels.

   Parts two through five print checksums. picture_tests.py runs the program on the software
   path, on the backend and on the backend with its comparison enabled. The sums must agree. */

#include "test_scenes.h"

/* the random frames and the draws in each; a texture's side and its levels */
enum { WIDTH = 640, HEIGHT = 480, FRAMES = 6, DRAWS = 48, SIDE = 64, LEVELS = 3 };

/* the textures' formats: pairs of bytes, swizzled and in rows; compressed blocks; four bytes a texel,
   swizzled and in rows, each with its alpha and without */
enum
{
	PAIRS_SWIZZLED = 0x28, PAIRS_IN_ROWS = 0x17, COMPRESSED = 0x0c,
	SWIZZLED = D3DFMT_A8R8G8B8, SWIZZLED_NO_ALPHA = 0x07, IN_ROWS = LINEAR_ARGB, IN_ROWS_NO_ALPHA = 0x1e
};

/* Copies back to memory in port_backend_counts. */
enum { BACKEND_DOWNLOADS = 4 };

/* Only stages after stage 0 can use mode 6. Each bit selects a stage by number. */
enum
{
	BUMP_STAGE_COUNT = PORT_TEXTURE_STAGES - 1,
	BUMP_STAGE_ONE = 1u << 1, BUMP_STAGE_TWO = 1u << 2, BUMP_STAGE_THREE = 1u << 3
};

/* D3DTSS_COLORSIGN uses the high four bits, one for each channel. */
enum
{
	COLOR_SIGN_SHIFT = 28, SIGNED_BLUE = 8, SIGNED_GREEN = 4,
	ALL_CHANNELS_SIGNED = 0xf, COLOR_SIGN_COUNT = ALL_CHANNELS_SIGNED + 1
};

static unsigned long g_quads;      /* the draws made so far, each of one quad */

/* Selects a pixel program that shows the texel of stage `shown`. Stage 0 reads its
   texture at its own coordinates. Each stage whose bit is set in `stages` reads by
   mode 6, moved by the texel of an earlier stage: stage 1 by stage 0's, stage 2 by
   that of stage `two` and stage 3 by that of stage `three`. */
static void use_pixel_program(DWORD stages, DWORD two, DWORD three, DWORD shown)
{
	static D3DPIXELSHADERDEF program;
	/* show_register submits the program immediately. Water also needs the input stages set before submission. */
	DWORD modes = MODE_FLAT;
	for (DWORD stage = 1; stage < PORT_TEXTURE_STAGES; stage++)
		if (stages & (1u << stage))
			modes |= MODE_BUMP << (TEXTURE_MODE_BITS * stage);
	memset(&program, 0, sizeof(program));
	program.PSTextureModes = modes;
	program.PSInputTexture = (two << 16) | (three << 20);
	program.PSCombinerCount = FINAL_COMBINER_ONLY;
	program.PSFinalCombinerInputsABCD = FIRST_TEXTURE_REGISTER + shown;
	program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | program.PSFinalCombinerInputsABCD) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* Sets the matrix by which a stage in mode 6 turns the pair (a, b) into an offset:
   m[0] * a + m[2] * b across and m[1] * a + m[3] * b down. The device takes each
   float as its 32-bit word, as the game sets it. */
static void set_displacement(DWORD stage, float const m[4])
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT00, *(DWORD const *)&m[0]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT01, *(DWORD const *)&m[1]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT10, *(DWORD const *)&m[2]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT11, *(DWORD const *)&m[3]);
}

/* Draws a textured quad and counts it, so that the test can check how many draws reached the backend. */
static inline __attribute__((always_inline)) void quad(texture_test_corner const corners[4])
{
	draw_textured_quad(corners);
	g_quads++;
}

/* ---- the textures of parts one and two ---- */

static D3DTexture *one_pair, *one_block, *one_word;     /* by_rule fills them */
static D3DTexture *pairs[2], *blocks;                   /* random: pairs swizzled and in rows, and compressed */
static D3DTexture *colors[BUMP_STAGE_COUNT];            /* what the stages 1 to 3 read */

/* the texel of a color texture's level 0 at a column and a row, for each
   stage its own */
static DWORD color_texel(DWORD stage, DWORD x, DWORD y)
{
	return 0xff000000u | (stage * 60 + 10) << 16 | (x * 4 + 1) << 8 | (y * 2 + 1);
}

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	one_pair = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)PAIRS_SWIZZLED, D3DRTYPE_TEXTURE);
	one_block = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)COMPRESSED, D3DRTYPE_TEXTURE);
	one_word = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)SWIZZLED, D3DRTYPE_TEXTURE);
	/* half a byte a texel, so eight texels a word */
	blocks = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)COMPRESSED, D3DRTYPE_TEXTURE);
	for (int level = 0; level < LEVELS; level++)
	{
		D3DTexture_LockRect(blocks, level, &locked, NULL, 0);
		for (int i = 0; i < (SIDE >> level) * (SIDE >> level) / 8; i++)
			((DWORD *)locked.pBits)[i] = next();
		D3DTexture_UnlockRect(blocks, level);
	}
	/* a texture in rows has one level */
	for (int in_rows = 0; in_rows < 2; in_rows++)
	{
		pairs[in_rows] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, in_rows ? 1 : LEVELS, 0,
			(D3DFORMAT)(in_rows ? PAIRS_IN_ROWS : PAIRS_SWIZZLED), D3DRTYPE_TEXTURE);
		for (int level = 0; level < (in_rows ? 1 : LEVELS); level++)
		{
			D3DTexture_LockRect(pairs[in_rows], level, &locked, NULL, 0);
			for (int y = 0; y < SIDE >> level; y++)
				for (int x = 0; x < SIDE >> level; x++)
					*(WORD *)((BYTE *)locked.pBits + y * (in_rows ? locked.Pitch : (SIDE >> level) * 2) + x * 2) = (WORD)next();
			D3DTexture_UnlockRect(pairs[in_rows], level);
		}
	}
	/* Level 0 tells its stage, column and row. The others are random. Every texel has an odd blue.
	   The fixed vertex color has an even one (test_scenes.h), so a pixel that shows it stands out. */
	for (int stage = 1; stage < PORT_TEXTURE_STAGES; stage++)
	{
		D3DTexture *t = colors[stage - 1] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)SWIZZLED,
			D3DRTYPE_TEXTURE);
		for (int level = 0; level < LEVELS; level++)
		{
			DWORD side = SIDE >> level;
			D3DTexture_LockRect(t, level, &locked, NULL, 0);
			for (DWORD y = 0; y < side; y++)
				for (DWORD x = 0; x < side; x++)
					((DWORD *)locked.pBits)[swizzled(x, y, side, side)] = level ? next() | 0xff000001u : color_texel(stage, x, y);
			D3DTexture_UnlockRect(t, level);
		}
	}
}

/* ---- part one: single reads against the rule ----

   All four corners of the rectangle have the same texture coordinates.
   Every texel of stage 0 supplies the same pair of bytes, except in the
   filter test where neighboring columns differ by the low byte's sign bit.
   It also tries a compressed texture, as when a level loads, and a
   texture of whole colors. */

/* Returns the a or b that one byte of the pair gives in the offset: the byte over 255,
   or the signed byte over 127.5 for a signed part, times 255 / 256. "The water" in
   graphics_pixel.c says where the last factor comes from. */
static double offset_from_byte(DWORD byte, bool is_signed)
{
	int value = byte > 127 ? (int)byte - 256 : (int)byte;
	return (!is_signed ? byte / 255.0 : value / 127.5) * 255.0 / 256.0;
}

/* the column or row that a place is in, the texture repeated */
static long wrapped(double place)
{
	double whole = place * SIDE;
	long texel = (long)whole;
	if (whole < 0 && (double)texel != whole)
		texel--;
	return texel & (SIDE - 1);
}

/* what stage 0 reads: one_pair, one_block or one_word */
enum { PAIR, BLOCKS, WORDS };

/* Draws a rectangle with stage in mode 6 and checks its center pixel against the rule.
   Returns 1 if red, green and blue match, or 0 otherwise. number chooses the pair
   and the texture coordinates. Each bit of signed_parts marks a signed channel.
   Blue uses 8, green 4, red 2 and alpha 1. */
static int by_rule(D3DSurface *back, DWORD number, DWORD stage, DWORD signed_parts, int kind, DWORD filter = D3DTEXF_POINT)
{
	/* the pair's low byte (its blue, the first part) and its high one (its
	   green, the second) */
	static BYTE const lows[5] = { 200, 64, 127, 128, 3 }, highs[5] = { 33, 250, 129, 90, 255 };
	DWORD low = lows[number % 5], high = highs[number % 5];
	D3DTexture *texture = kind == BLOCKS ? one_block : kind == WORDS ? one_word : one_pair;
	float const s = 0.3f + 0.05f * number, t = 0.7f - 0.03f * number, m[4] = { 0.31f, -0.17f, 0.23f, 0.41f };
	texture_test_corner corners[4];
	D3DLOCKED_RECT locked;

	/* In the swizzled pairs bit zero of the index is bit zero of the column.
	   At u = 0.5 the linear filter takes half of each of two columns. */
	DWORD const other = filter == D3DTEXF_LINEAR ? low ^ 128 : low;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	if (kind == BLOCKS)
	{
		/* every block the one color twice, 5 bits of blue and 6 of
		   green, and each part the byte those stand for */
		for (int i = 0; i < SIDE * SIDE / 16; i++)
		{
			((DWORD *)locked.pBits)[2 * i] = (high >> 2 << 5 | low >> 3) * 0x10001u;
			((DWORD *)locked.pBits)[2 * i + 1] = 0;
		}
		low = low >> 3 << 3 | low >> 5;
		high = high >> 2 << 2 | high >> 6;
	}
	for (int i = 0; i < SIDE * SIDE && kind != BLOCKS; i++)
		if (kind == WORDS)
			((DWORD *)locked.pBits)[i] = 0x80550000u | high << 8 | low;
		else
			((WORD *)locked.pBits)[i] = (WORD)(high << 8 | (i & 1 ? other : low));
	D3DTexture_UnlockRect(texture, 0);
	double a = offset_from_byte(low, (signed_parts & SIGNED_BLUE) != 0);
	if (filter == D3DTEXF_LINEAR)
		a = (a + offset_from_byte(other, (signed_parts & SIGNED_BLUE) != 0)) * 0.5;
	double const b = offset_from_byte(high, (signed_parts & SIGNED_GREEN) != 0);

	D3DDevice_SetTexture(0, texture);
	D3DDevice_SetTexture(stage, colors[stage - 1]);
	for (DWORD i = 0; i < PORT_TEXTURE_STAGES; i++)
		set_sampler_states(i, i ? D3DTEXF_POINT : filter, 0, D3DTEXF_NONE, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, signed_parts << COLOR_SIGN_SHIFT);
	set_displacement(stage, m);
	use_pixel_program(1u << stage, 0, 0, stage);

	/* the rectangle from (100, 100) to (120, 120), the stage's place with a q of 2 */
	for (int i = 0; i < 4; i++)
	{
		texture_test_corner &c = corners[i];
		c.x = i == 1 || i == 2 ? 120.0f : 100.0f;
		c.y = i < 2 ? 100.0f : 120.0f;
		c.w = 1000.0f;
		for (DWORD set = 0; set < PORT_TEXTURE_STAGES; set++)
		{
			c.sets[set][0] = set == stage ? s * 2.0f : 0.5f;
			c.sets[set][1] = set == stage ? t * 2.0f : 0.5f;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = set == stage ? 2.0f : 1.0f;
		}
	}
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000, 1.0f, 0);
	quad(corners);
	D3DDevice_SetTexture(stage, NULL);

	/* the pixel in its middle */
	DWORD const pixel = surface_word_at(back, 110, 110);
	DWORD const wanted = color_texel(stage, wrapped(s + m[0] * a + m[2] * b), wrapped(t + m[1] * a + m[3] * b));
	bool const rgb_matches = ((pixel ^ wanted) & 0xffffff) == 0;
	if (!rgb_matches)
		printf("rule %lu: stage %lu, texture %d, signed %lx: %08lx, not %08lx\n", (unsigned long)number,
			(unsigned long)stage, kind, (unsigned long)signed_parts, (unsigned long)pixel, (unsigned long)wanted);
	return rgb_matches;
}

/* ---- part two: random draws ----

   Slanted quads with a q at each corner, point or linear filtering, any mip
   filter (none, point or linear), any address mode, a stage fed by stage 0 or
   by an earlier stage that may be off.
   Stage 0 reads pairs in rows about half the time, swizzled pairs a quarter,
   a compressed texture the rest. */

/* draws a slanted quad with random texture stages, sampling settings and coordinates */
static void random_draw(void)
{
	DWORD const in_rows = next() % 2;
	DWORD const stages = BUMP_STAGE_ONE | (next() & (BUMP_STAGE_TWO | BUMP_STAGE_THREE));
	DWORD const two = next() % 2, three = next() % 3;
	DWORD shown;
	texture_test_corner corners[4];
	float const x0 = between(0.0f, 520.0f), y0 = between(0.0f, 400.0f), x1 = x0 + between(30.0f, 260.0f),
		y1 = y0 + between(20.0f, 200.0f);
	do
		shown = 1 + next() % BUMP_STAGE_COUNT;
	while (!(stages & (1u << shown)));

	/* the stages: a texture in rows is read without wrapping */
	D3DDevice_SetTexture(0, !in_rows && next() % 2 ? blocks : pairs[in_rows]);
	for (DWORD stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD const filter = next() % 2 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
		if (stage)
			D3DDevice_SetTexture(stage, stages & (1u << stage) ? colors[stage - 1] : NULL);
		set_sampler_states(stage, filter, 0, next() % 3, stage || !in_rows ? 1 + next() % 4 : D3DTADDRESS_CLAMP,
			stage || !in_rows ? 1 + next() % 4 : D3DTADDRESS_CLAMP);
		if (stage)
		{
			float m[4];
			for (int i = 0; i < 4; i++)
				m[i] = between(-1.0f, 1.0f) * (next() % 3 ? 0.1f : 1.0f);
			set_displacement(stage, m);
		}
	}
	DWORD const signed_parts = next() % 3 ? ALL_CHANNELS_SIGNED : next() & ALL_CHANNELS_SIGNED;
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, signed_parts << COLOR_SIGN_SHIFT);
	use_pixel_program(stages, two, three, shown);

	/* the corners: a texture in rows has its places in texels */
	for (int i = 0; i < 4; i++)
	{
		texture_test_corner &c = corners[i];
		c.x = (i == 1 || i == 2 ? x1 : x0) + between(-15.0f, 15.0f);
		c.y = (i < 2 ? y0 : y1) + between(-15.0f, 15.0f);
		c.w = between(100.0f, 2000.0f);
		for (int set = 0; set < PORT_TEXTURE_STAGES; set++)
		{
			float const scale = set || !in_rows ? 2.0f : (float)SIDE;
			c.sets[set][0] = (i == 1 || i == 2 ? between(0.5f, 1.5f) : between(-1.0f, 0.2f)) * scale;
			c.sets[set][1] = (i < 2 ? between(-1.0f, 0.2f) : between(0.5f, 1.5f)) * scale;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = next() % 4 ? 1.0f : between(0.6f, 1.8f);
		}
	}
	quad(corners);
}

/* ---- part three: stage 0 reads what the frame has just drawn ----

   The game draws some pairs into their texture in the same frame. For each format,
   the test draws the words into one texture and writes them directly into another.
   Both must give the same picture. Reading a drawn texture must require no copy
   back to the processor. The Vulkan comparison run may copy images back to check them. */

enum fill_method { DRAWN, WRITTEN, FILL_METHODS };
enum { FORMATS = 4, FORMATS_IN_ROWS = 2 };      /* the first two are in rows */
static DWORD const drawn_formats[FORMATS] = { IN_ROWS, IN_ROWS_NO_ALPHA, SWIZZLED, SWIZZLED_NO_ALPHA };
static D3DTexture *noise;                   /* random words, in rows */
static D3DTexture *written[FORMATS], *drawn_into[FORMATS];

/* Create the noise texture and two textures for each format.
   Write the same random words into the noise texture (k == -1) and each
   written texture. Leave the other textures for draw_noise to fill. */
static void make_noise_textures(void)
{
	D3DLOCKED_RECT locked;
	static DWORD words[SIDE][SIDE];
	seed = 0x6d2b79f5u;
	for (int y = 0; y < SIDE; y++)
		for (int x = 0; x < SIDE; x++)
			words[y][x] = next();
	for (int k = -1; k < FORMATS; k++)
	{
		bool const in_rows = k < FORMATS_IN_ROWS;
		D3DTexture *t = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)(k < 0 ? IN_ROWS : drawn_formats[k]),
			D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t, 0, &locked, NULL, 0);
		for (int y = 0; y < SIDE; y++)
			for (int x = 0; x < SIDE; x++)
				*(DWORD *)((BYTE *)locked.pBits + (in_rows ? y * locked.Pitch + 4 * x : 4 * swizzled(x, y, SIDE, SIDE))) = words[y][x];
		D3DTexture_UnlockRect(t, 0);
		if (k < 0)
			noise = t;
		else
		{
			written[k] = t;
			drawn_into[k] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)drawn_formats[k], D3DRTYPE_TEXTURE);
		}
	}
}

/* Draws a square with its corner at (x, y) in the window. Across it stage 0's texture
   coordinates run from `from` to `from + whole` on both axes. Other sets run from 0 to 1.
   A mip fill supplies just the first set and leaves the unused sets zero. */
static inline __attribute__((always_inline)) void plain_quad(float x, float y, float side, float whole,
	float from = 0.0f, int coordinate_sets = PORT_TEXTURE_STAGES)
{
	texture_test_corner corners[4];
	for (int i = 0; i < 4; i++)
	{
		texture_test_corner &c = corners[i];
		bool const right = i == 1 || i == 2, low = i >= 2;
		c.x = x + (right ? side : 0.0f);
		c.y = y + (low ? side : 0.0f);
		c.w = 1.0f;
		for (int set = 0; set < coordinate_sets; set++)
		{
			float const start = set ? 0.0f : from, end = set ? 1.0f : from + whole;
			c.sets[set][0] = right ? end : start;
			c.sets[set][1] = low ? end : start;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
		for (int set = coordinate_sets; set < PORT_TEXTURE_STAGES; set++)
			for (float &component : c.sets[set])
				component = 0.0f;
	}
	quad(corners);
}

/* Makes `target` the render target, with a viewport of width by height, and has the
   draws that follow show the noise texture. Its address mode defaults to wrap. */
static inline __attribute__((always_inline)) void begin_noise_target(D3DSurface *target, DWORD width, DWORD height,
	DWORD address = D3DTADDRESS_WRAP)
{
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderTarget(target, NULL);
	set_viewport(0, 0, width, height);
	D3DDevice_SetTexture(0, noise);
	stage_states(D3DTEXF_POINT, address);
	use_pixel_program(0, 0, 0, 0);
}

/* the noise drawn into each of the four, texel for texel */
static void draw_noise(void)
{
	for (int k = 0; k < FORMATS; k++)
	{
		D3DSurface *level = D3DTexture_GetSurfaceLevel2(drawn_into[k], 0);
		begin_noise_target(level, SIDE, SIDE, D3DTADDRESS_CLAMP);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff112233, 1.0f, 0);
		plain_quad(0.0f, 0.0f, (float)SIDE, (float)SIDE);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release(level);
	}
}

/* Stage 1 uses the same displacement matrix for noise and for pictures with mip levels. */
static float const noise_displacement[4] = { 0.11f, -0.07f, 0.05f, 0.13f };

/* two rows of 16 squares for each texture, a square for each way the four
   parts can be signed: the first row shows its own texels, the second what
   stage 1 reads, pushed by them. Stage 0 alternates point and linear filtering
   across each row. Stage 1 uses point filtering. */
static void read_noise(D3DTexture *const textures[FORMATS])
{
	for (int k = 0; k < FORMATS; k++)
		for (DWORD signed_parts = 0; signed_parts < COLOR_SIGN_COUNT; signed_parts++)
			for (int shown = 0; shown < 2; shown++)
			{
				DWORD const filter = (signed_parts ^ k) & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
				D3DDevice_SetTexture(0, textures[k]);
				D3DDevice_SetTexture(1, shown ? colors[0] : NULL);
				stage_states(filter, D3DTADDRESS_CLAMP);
				set_sampler_states(1, D3DTEXF_POINT, 0, D3DTEXF_NONE, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
				D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, signed_parts << COLOR_SIGN_SHIFT);
				set_displacement(1, noise_displacement);
				use_pixel_program(shown ? BUMP_STAGE_ONE : 0, 0, 0, shown);
				plain_quad(signed_parts * 40.0f, (k * 2 + shown) * 40.0f, 37.0f,
					k < FORMATS_IN_ROWS ? (float)SIDE : 1.0f);
			}
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetTexture(1, NULL);
}

/* ---- part four: two targets in the same memory ----

   The sky reflected in the water is a swizzled target. Other targets in the frame
   use the same memory in rows. The test alternates partial draws into two such targets.
   Each word must appear in the right place in both. As in part three, only the Vulkan
   comparison run may copy images back to the processor during drawing. Copies for
   the checksums do not count. */

enum { SHAPES = 4, ROW = 80, ROW_BYTES = ROW * 4 };     /* ROW is the width in pixels of the target in rows, ROW_BYTES the bytes of one row */
static WORD const shared_sizes[SHAPES][2] = { { 128, 64 }, { 64, 128 }, { 64, 64 }, { 32, 16 } };
static D3DTexture *shared[SHAPES];                      /* the swizzled ones */
static D3DSurface *shared_level[SHAPES], shared_rows[SHAPES];

static void shared_make(void)
{
	for (int k = 0; k < SHAPES; k++)
	{
		DWORD const bytes = shared_sizes[k][0] * shared_sizes[k][1] * 4u;
		shared[k] = D3DDevice_CreateTexture2(shared_sizes[k][0], shared_sizes[k][1], 1, 1, 0,
			(D3DFORMAT)SWIZZLED, D3DRTYPE_TEXTURE);
		shared_level[k] = D3DTexture_GetSurfaceLevel2(shared[k], 0);
		/* a surface of the same memory, its header made here as the game makes some: in rows, four bytes a
		   pixel, and as many whole rows as fit */
		surface_at(&shared_rows[k], shared[k]->Data, COLOR_SURFACE, ROW, bytes / ROW_BYTES);
	}
}

/* Draws noise over a part of the target in rows, then over a part of the swizzled
   target that shares its memory. If `first` is set, noise covers the whole swizzled
   target before that. */
static void shared_draw(int k, int first, int frame)
{
	DWORD const width = shared_sizes[k][0], height = shared_sizes[k][1], rows = width * height * 4 / ROW_BYTES;
	if (first)
	{
		begin_noise_target(shared_level[k], width, height);
		plain_quad(0.0f, 0.0f, (float)(width > height ? width : height), 100.0f);
	}
	begin_noise_target(&shared_rows[k], ROW, rows);
	plain_quad(10.0f + frame, 1.0f, rows / 2.0f, 40.0f);
	begin_noise_target(shared_level[k], width, height);
	plain_quad(width / 4.0f, height / 4.0f + frame, height / 4.0f, 30.0f + frame);
	D3DDevice_SetTexture(0, NULL);
}

/* ---- part five: pictures drawn a level at a time ----

   The light that water throws on a wall is a picture the game draws once for each of its levels and reads as one texture.
   Two such pictures are read in one draw, and again after one level alone was drawn over. */
enum { PICTURES = 2, STEPS = 3 };
static D3DTexture *leveled[FILL_METHODS][PICTURES];   /* drawn into, and the same words written into the memory */

static void leveled_make(void)
{
	for (int method = DRAWN; method < FILL_METHODS; method++)
		for (int k = 0; k < PICTURES; k++)
			leveled[method][k] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0,
				(D3DFORMAT)(k ? SWIZZLED_NO_ALPHA : SWIZZLED), D3DRTYPE_TEXTURE);
}

/* Fill one mip level from the noise texture, starting at (from, from)
   and wrapping at its edges. The offset depends on the picture, level
   and step. DRAWN renders the texels and WRITTEN copies them directly. */
static void level_fill(fill_method method, int k, int level, int step)
{
	int const side = SIDE >> level, from = 1 + 5 * k + 3 * level + 7 * step;
	D3DLOCKED_RECT source, locked;
	if (method == DRAWN)
	{
		D3DSurface *const surface = D3DTexture_GetSurfaceLevel2(leveled[DRAWN][k], level);
		begin_noise_target(surface, side, side);
		plain_quad(0.0f, 0.0f, (float)side, (float)side, (float)from, 1);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release(surface);
		return;
	}
	D3DTexture_LockRect(noise, 0, &source, NULL, 0);
	D3DTexture_LockRect(leveled[WRITTEN][k], level, &locked, NULL, 0);
	for (int y = 0; y < side; y++)
		for (int x = 0; x < side; x++)
			((DWORD *)locked.pBits)[swizzled(x, y, side, side)] = ((DWORD const *)((BYTE const *)source.pBits +
				((y + from) % SIDE) * source.Pitch))[(x + from) % SIDE];
	D3DTexture_UnlockRect(leveled[WRITTEN][k], level);
	D3DTexture_UnlockRect(noise, 0);
}

/* Draw both textures at five sizes, down to a square smaller than their last mip level.
   Each draw shows one stage. The first stage shifts the second stage's texture coordinates.
   One stage uses the nearest mip level and the other blends two levels. After ten draws
   they exchange mip filters. */
static void leveled_read(fill_method method, int step)
{
	static float const sides[5] = { 64.0f, 45.0f, 27.0f, 16.0f, 9.0f };
	D3DDevice_SetTexture(0, leveled[method][0]);
	D3DDevice_SetTexture(1, leveled[method][1]);
	for (int i = 0; i < 20; i++)
	{
		int const shown = i / 5 % 2;
		set_sampler_states(0, i & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT, 0, i < 10 ? D3DTEXF_POINT : D3DTEXF_LINEAR,
			D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
		set_sampler_states(1, i & 1 ? D3DTEXF_POINT : D3DTEXF_LINEAR, 0, i < 10 ? D3DTEXF_LINEAR : D3DTEXF_POINT,
			D3DTADDRESS_WRAP, D3DTADDRESS_WRAP);
		set_displacement(1, noise_displacement);
		use_pixel_program(BUMP_STAGE_ONE, 0, 0, shown);
		plain_quad(i % 5 * 70.0f + i / 10 * 350.0f, step * 160.0f + shown * 70.0f, sides[i % 5], 1.0f);
	}
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetTexture(1, NULL);
}

/* ---- the parts in turn ---- */

static D3DSurface *g_back, *g_depth;
static D3DVIEWPORT8 const g_view = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
static unsigned long g_brought;   /* copies from the backend's images to the memory in parts three to five */

/* Selects the frame's back buffer and the depth buffer as the targets, sets the viewport
   to the whole window and clears the color to black. */
static void begin_picture(void)
{
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetViewport(&g_view);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000, 1.0f, 0);
}

/* part one checks the texture reads of stages 1 through 3 against the rule for every way the four parts
   of stage 0's texture can be signed. It tries pairs of bytes, compressed textures and textures of whole colors. */
static void reads_by_rule(DWORD filter)
{
	int right[BUMP_STAGE_COUNT] = {}, others[2] = {};
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetViewport(&g_view);
	for (DWORD signed_parts = 0; signed_parts < COLOR_SIGN_COUNT; signed_parts++)
		for (DWORD stage = 1; stage < PORT_TEXTURE_STAGES; stage++)
		{
			right[stage - 1] += by_rule(g_back, signed_parts, stage, signed_parts, PAIR, filter);
			others[0] += by_rule(g_back, signed_parts, stage, signed_parts, BLOCKS);
			others[1] += by_rule(g_back, signed_parts, stage, signed_parts, WORDS);
		}
	D3DDevice_Swap(0);
	D3DResource_Release(g_back);
	for (int stage = 0; stage < BUMP_STAGE_COUNT; stage++)
		TEST_CHECK("water", stage == 0 ? "stage 1 reads its texture at the place the rule gives, for each of the 16 ways the "
			"pair's four parts can be signed" : stage == 1 ? "stage 2 likewise" : "stage 3 likewise",
			right[stage] == COLOR_SIGN_COUNT);
	TEST_CHECK("water", "the same on the three stages with a compressed texture in the pair's place: the color sign holds "
		"for it too", others[0] == BUMP_STAGE_COUNT * COLOR_SIGN_COUNT);
	TEST_CHECK("water", "and with a texture of whole colors", others[1] == BUMP_STAGE_COUNT * COLOR_SIGN_COUNT);
}

/* part two draws random quads and prints each frame's checksum for picture_tests.py to compare across runs. */
static void random_frames(void)
{
	for (int frame = 0; frame < FRAMES; frame++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		begin_picture();
		seed = 0x9e3779b9u + frame * 7919u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(g_back, WIDTH, HEIGHT);
		printf("water %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
}

/* Read the number of images copied back to memory after the queued draws finish. */
static unsigned long download_count(void)
{
	unsigned long counts[PORT_BACKEND_COUNTS];
	port_backend_counts(counts);
	return counts[BACKEND_DOWNLOADS];
}

/* Ends a frame: keeps its checksum, presents it and lets the back buffer go. The frame with the DRAWN texture comes first. The one
   with the WRITTEN texture has to give the same checksum, or the function returns false.
   The downloads are counted before the checksum reads the pixels back. */
static inline __attribute__((always_inline)) bool finish_texture_frame(fill_method method, unsigned long before,
	DWORD sums[FILL_METHODS])
{
	g_brought += download_count() - before;
	sums[method] = checksum(g_back, WIDTH, HEIGHT);
	D3DDevice_Swap(0);
	D3DResource_Release(g_back);
	return method == DRAWN || sums[DRAWN] == sums[WRITTEN];
}

/* part three checks that drawing into a texture gives the same picture as writing the same words into its memory.
   The second comparison draws into the textures again after they have been read. */
static void reads_what_was_drawn(void)
{
	DWORD sums[FILL_METHODS] = { 0, 0 };
	bool same = true;
	make_noise_textures();
	for (int frame = 0; frame < 4; frame++)
	{
		fill_method const method = frame & 1 ? WRITTEN : DRAWN;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		unsigned long const before = download_count();
		if (method == DRAWN)
			draw_noise();
		begin_picture();
		read_noise(method == WRITTEN ? written : drawn_into);
		same &= finish_texture_frame(method, before, sums);
	}
	printf("water %d %08lx\n", FRAMES, (unsigned long)sums[DRAWN]);
	TEST_CHECK("water", "a texture that was drawn into gives, under each of the 16 color signs, in rows and "
		"swizzled, with and without its alpha, what the same words in the memory give", same);
}

/* part four reads swizzled textures after drawing by turns into them and into targets in rows that share their memory.
   It prints a checksum of the frames and another of the words left in memory. */
static void reads_in_shared_memory(void)
{
	DWORD sum = PORT_HASH32, words = PORT_HASH32;
	shared_make();
	for (int frame = 0; frame < 3; frame++)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		unsigned long const before = download_count();
		for (int k = 0; k < SHAPES; k++)
			shared_draw(k, frame == 0, frame);
		begin_picture();
		for (int k = 0; k < SHAPES; k++)
		{
			D3DDevice_SetTexture(0, shared[k]);
			stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
			use_pixel_program(0, 0, 0, 0);
			plain_quad(k * 140.0f, 0.0f, 128.0f, 1.0f);
		}
		D3DDevice_SetTexture(0, NULL);
		g_brought += download_count() - before;
		sum = checksum_step(sum, checksum(g_back, WIDTH, HEIGHT));
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
	for (int k = 0; k < SHAPES; k++)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(shared[k], 0, &locked, NULL, 0);
		for (int i = 0; i < shared_sizes[k][0] * shared_sizes[k][1]; i++)
			words = checksum_step(words, ((DWORD const *)locked.pBits)[i]);
		D3DTexture_UnlockRect(shared[k], 0);
	}
	printf("water %d %08lx\nwater %d %08lx\n", FRAMES + 1, (unsigned long)sum, FRAMES + 2, (unsigned long)words);
}

/* part five: pictures drawn a level at a time, read with their levels, against the same words written into the memory. A step
   draws all levels, or one of one picture alone, and reads both */
static void reads_levels_that_were_drawn(void)
{
	DWORD sums[FILL_METHODS] = { 0, 0 };
	bool same = true;
	leveled_make();
	for (int frame = 0; frame < 4; frame++)
	{
		fill_method const method = frame & 1 ? WRITTEN : DRAWN;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		unsigned long const before = download_count();
		begin_picture();
		for (int step = 0; step < STEPS; step++)
		{
			for (int k = 0; k < PICTURES; k++)
				for (int level = 0; level < LEVELS; level++)
					if (!step || (k == step - 1 && level == step))
						level_fill(method, k, level, step + frame / 2);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			D3DDevice_SetViewport(&g_view);
			leveled_read(method, step);
		}
		same &= finish_texture_frame(method, before, sums);
	}
	printf("water %d %08lx\nbrought back %lu\n", FRAMES + 3, (unsigned long)sums[DRAWN], g_brought);
	TEST_CHECK("water", "a picture drawn a level at a time and read with its levels gives what the same words in the memory "
		"give, two of them in one draw, and after one level was drawn over", same);
}

/* Checks that the backend drew every quad, or none when the program runs without it. The pictures do not tell:
   what the backend cannot draw the software path draws in its place, just the same. */
static void drawn_by_the_path_asked_for(bool on_backend)
{
	unsigned long frames[PORT_BACKEND_COUNTS], draws[PORT_VULKAN_PIXEL_COUNTS];
	port_backend_counts(frames);            /* (this one waits for the queued draws) */
	port_vulkan_pixel_counts(draws);
	printf("frames checked %lu, different %lu, draws %lu, on the backend %lu\n",
		frames[PORT_BACKEND_FRAMES_CHECKED], frames[PORT_BACKEND_FRAMES_DIFFERENT], g_quads, draws[PORT_VKP_DRAWN]);
	TEST_CHECK("water", on_backend ? "every draw was the backend's, none left to the software path" :
		"without the backend every draw was the software path's", draws[PORT_VKP_DRAWN] == (on_backend ? g_quads : 0));
}

int main(int argc, char **argv)
{
	bool const ripples = argc == 2 && !strcmp(argv[1], "ripples");
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL water no device\n");
		return 1;
	}
	bool const on_backend = port_vulkan_on() != 0;
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&g_depth);
	fill_textures();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	load_own_program(textures_program, PORT_TEXTURE_STAGES);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	reads_by_rule(ripples ? D3DTEXF_LINEAR : D3DTEXF_POINT);
	random_frames();
	if (!ripples)
	{
		reads_what_was_drawn();
		reads_in_shared_memory();
		reads_levels_that_were_drawn();
	}
	drawn_by_the_path_asked_for(on_backend);
	D3DResource_Release(g_depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
