/* port/graphics/water_test.cpp: the game's water: a texture of pairs of bytes (format
   0x28, its parts signed where the stage's colour sign says so) on stage 0, and texture
   mode 6 on stages 1 to 3, each of which reads its own texture at its own place moved by
   the pair an earlier stage read, turned by the stage's four numbers (graphics_pixel.c's
   port_pixel_push; graphics_shader_combine.c's case 6).

   Part one: rectangles with one pair all over and one place all over, the
   pixel worked out here by the rule alone: every way the four parts can be
   signed, on the same bytes, and each of the three stages; then the same
   with a compressed texture and with one of whole colours in the pair's
   place (the game draws its water so while a level is new). Part two:
   random draws (slanted, with a q of their own, three levels, any filter
   and address mode, a stage fed by stage 0 or by another of mode 6; every
   fourth with the compressed texture), a frame of them after another;
   test.py runs them on the backend with its check, which holds each frame
   against the software path's. Part three: the pair's texture is one that
   was drawn into the frame before (as some of the game's are), in rows and
   swizzled, with and without its alpha: the same picture as with the same
   words written into the memory, and no picture brought back from the
   drawing backend for it. Part four: such a swizzled target shares its
   memory with a target in rows (as the sky that water mirrors does with
   others of the frame), and each is drawn over in part by turns, so that every word of the
   one has to be in its place in the other: nothing comes back for that
   either. Part five: a picture drawn once for each of its levels, as the
   game draws the light that water throws on a wall, and read as one
   texture; two of them in one draw, and again after one level alone was
   drawn over. */

#include "test_drawing.h"

enum { WIDTH = 640, HEIGHT = 480, FRAMES = 6, DRAWS = 48, SIDE = 64, LEVELS = 3 };

#define VERTEX_COLOR 0xff0055aau   /* what a path without the mode draws: no texel here has its blue */

/* the pixel stage: stage 0 reads flat, each stage of `stages` (a bit each)
   by mode 6, stage 2 fed by stage `two` and stage 3 by stage `three`; the
   pixel is the texel of stage `shown` */
static void use_pixel_program(DWORD stages, DWORD two, DWORD three, DWORD shown)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	program.PSTextureModes = 1;
	for (DWORD stage = 1; stage < 4; stage++)
		if (stages & (1u << stage))
			program.PSTextureModes |= 6u << (5 * stage);
	program.PSInputTexture = (two << 16) | (three << 20);
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = 8 + shown;
	program.PSFinalCombinerInputsEFG = (0x18 + shown) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

static void sampler_states(DWORD stage, DWORD filter, DWORD mip, DWORD address_u, DWORD address_v)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address_u);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address_v);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, mip);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* the four numbers of a stage as the game sets them */
static void push_numbers(DWORD stage, float const m[4])
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT00, *(DWORD const *)&m[0]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT01, *(DWORD const *)&m[1]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT10, *(DWORD const *)&m[2]);
	D3DDevice_SetTextureStageState(stage, D3DTSS_BUMPENVMAT11, *(DWORD const *)&m[3]);
}

/* a corner at a window place with its w and its four texture coordinates */
struct corner_of { float x, y, w, sets[4][4]; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, VERTEX_COLOR);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (c.x - 320.5f) * c.w / 320.0f, (c.y - 240.5f) * c.w / -240.0f, 0.0f, c.w);
}

static void quad(corner_of const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		corner(corners[i]);
	D3DDevice_End();
}

static D3DTexture *pairs_flat, *pairs[2], *colors[3], *blocks_flat, *words_flat, *blocks;

/* the texel of a colour texture's level 0 at a column and a row, for each
   stage its own */
static DWORD color_texel(DWORD stage, DWORD x, DWORD y)
{
	return 0xff000000u | (stage * 60 + 10) << 16 | (x * 4 + 1) << 8 | (y * 2 + 1);
}

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	pairs_flat = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)0x28, D3DRTYPE_TEXTURE);
	blocks_flat = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)0x0c, D3DRTYPE_TEXTURE);
	words_flat = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
	blocks = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)0x0c, D3DRTYPE_TEXTURE);
	for (int level = 0; level < LEVELS; level++)
	{
		D3DTexture_LockRect(blocks, level, &locked, NULL, 0);
		for (int i = 0; i < (SIDE >> level) * (SIDE >> level) / 8; i++)
			((DWORD *)locked.pBits)[i] = next();
		D3DTexture_UnlockRect(blocks, level);
	}
	for (int i = 0; i < 2; i++)
	{
		pairs[i] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, i ? 1 : LEVELS, 0, (D3DFORMAT)(i ? 0x17 : 0x28), D3DRTYPE_TEXTURE);
		for (int level = 0; level < (i ? 1 : LEVELS); level++)
		{
			D3DTexture_LockRect(pairs[i], level, &locked, NULL, 0);
			for (int y = 0; y < SIDE >> level; y++)
				for (int x = 0; x < SIDE >> level; x++)
					*(WORD *)((BYTE *)locked.pBits + y * (i ? locked.Pitch : (SIDE >> level) * 2) + x * 2) = (WORD)next();
			D3DTexture_UnlockRect(pairs[i], level);
		}
	}
	for (int stage = 1; stage < 4; stage++)
	{
		D3DTexture *t = colors[stage - 1] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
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

/* the pair's part as the rule has it: a byte over 255, or a signed one
   over 127.5, and the push it gives times 255 / 256 (a signed byte's push
   is the byte over 128) */
static double part_of(DWORD byte, bool is_signed)
{
	int value = byte > 127 ? (int)byte - 256 : (int)byte;
	return (!is_signed ? byte / 255.0 : value / 127.5) * 255.0 / 256.0;
}

static long wrapped(double place)
{
	double whole = place * SIDE;
	long texel = (long)whole;
	if (whole < 0 && (double)texel != whole)
		texel--;
	return texel & (SIDE - 1);
}

/* stage 0's texture in part one */
enum { PAIR, BLOCKS, WORDS };

/* part one, a rectangle on `stage`: 1 right, 0 wrong */
static int by_rule(D3DSurface *back, DWORD number, DWORD stage, DWORD is_signed, int kind)
{
	/* the pair's low byte (its blue, the first part) and its high one (its
	   green, the second) */
	static BYTE const lows[5] = { 200, 64, 127, 128, 3 }, highs[5] = { 33, 250, 129, 90, 255 };
	DWORD low = lows[number % 5], high = highs[number % 5];
	D3DTexture *texture = kind == BLOCKS ? blocks_flat : kind == WORDS ? words_flat : pairs_flat;
	float const s = 0.3f + 0.05f * number, t = 0.7f - 0.03f * number, m[4] = { 0.31f, -0.17f, 0.23f, 0.41f };
	corner_of corners[4];
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	if (kind == BLOCKS)
	{
		/* every block the one colour twice, 5 bits of blue and 6 of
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
			((WORD *)locked.pBits)[i] = (WORD)(high << 8 | low);
	D3DTexture_UnlockRect(texture, 0);
	double const a = part_of(low, (is_signed & 8) != 0), b = part_of(high, (is_signed & 4) != 0);
	D3DDevice_SetTexture(0, texture);
	D3DDevice_SetTexture(stage, colors[stage - 1]);
	for (DWORD i = 0; i < 4; i++)
		sampler_states(i, D3DTEXF_POINT, D3DTEXF_NONE, 1, 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, is_signed << 28);
	push_numbers(stage, m);
	use_pixel_program(1u << stage, 0, 0, stage);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = i == 1 || i == 2 ? 120.0f : 100.0f;
		c.y = i < 2 ? 100.0f : 120.0f;
		c.w = 1000.0f;
		for (DWORD set = 0; set < 4; set++)
		{
			c.sets[set][0] = set == stage ? s * 2.0f : 0.5f;
			c.sets[set][1] = set == stage ? t * 2.0f : 0.5f;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = set == stage ? 2.0f : 1.0f;
		}
	}
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
	quad(corners);
	D3DDevice_SetTexture(stage, NULL);
	D3DSurface_LockRect(back, &locked, NULL, 0);
	DWORD const pixel = ((DWORD const *)((BYTE const *)locked.pBits + 110 * locked.Pitch))[110];
	D3DSurface_UnlockRect(back);
	DWORD const wanted = color_texel(stage, wrapped(s + m[0] * a + m[2] * b), wrapped(t + m[1] * a + m[3] * b));
	if (((pixel ^ wanted) & 0xffffff) != 0)
		printf("rule %lu: stage %lu, texture %d, signed %lx: %08lx, not %08lx\n", (unsigned long)number,
			(unsigned long)stage, kind, (unsigned long)is_signed, (unsigned long)pixel, (unsigned long)wanted);
	return ((pixel ^ wanted) & 0xffffff) == 0;
}

/* part two: a random draw */
static void random_draw(void)
{
	DWORD const flat = next() % 2, stages = 2u | (next() & 12u), two = next() % 2, three = next() % 3;
	DWORD shown;
	corner_of corners[4];
	float const x0 = between(0.0f, 520.0f), y0 = between(0.0f, 400.0f), x1 = x0 + between(30.0f, 260.0f),
		y1 = y0 + between(20.0f, 200.0f);
	do
		shown = 1 + next() % 3;
	while (!(stages & (1u << shown)));
	D3DDevice_SetTexture(0, !flat && next() % 2 ? blocks : pairs[flat]);
	for (DWORD stage = 0; stage < 4; stage++)
	{
		DWORD const filter = next() % 2 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
		if (stage)
			D3DDevice_SetTexture(stage, stages & (1u << stage) ? colors[stage - 1] : NULL);
		sampler_states(stage, filter, next() % 3, stage || !flat ? 1 + next() % 4 : 3, stage || !flat ? 1 + next() % 4 : 3);
		if (stage)
		{
			float m[4];
			for (int i = 0; i < 4; i++)
				m[i] = between(-1.0f, 1.0f) * (next() % 3 ? 0.1f : 1.0f);
			push_numbers(stage, m);
		}
	}
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, (next() % 3 ? 15u : next() & 15u) << 28);
	use_pixel_program(stages, two, three, shown);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = (i == 1 || i == 2 ? x1 : x0) + between(-15.0f, 15.0f);
		c.y = (i < 2 ? y0 : y1) + between(-15.0f, 15.0f);
		c.w = between(100.0f, 2000.0f);
		for (int set = 0; set < 4; set++)
		{
			float const scale = set || !flat ? 2.0f : (float)SIDE;
			c.sets[set][0] = (i == 1 || i == 2 ? between(0.5f, 1.5f) : between(-1.0f, 0.2f)) * scale;
			c.sets[set][1] = (i < 2 ? between(-1.0f, 0.2f) : between(0.5f, 1.5f)) * scale;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = next() % 4 ? 1.0f : between(0.6f, 1.8f);
		}
	}
	quad(corners);
}

/* part three */
enum { KINDS = 4 };
static DWORD const drawn_formats[KINDS] = { 0x12, 0x1e, 0x06, 0x07 };
static D3DTexture *noise, *written[KINDS], *drawn_into[KINDS];

static void drawn_fill(void)
{
	D3DLOCKED_RECT locked;
	static DWORD words[SIDE][SIDE];
	seed = 0x6d2b79f5u;
	for (int y = 0; y < SIDE; y++)
		for (int x = 0; x < SIDE; x++)
			words[y][x] = next();
	for (int k = -1; k < KINDS; k++)
	{
		bool const rows = k < 0 || k < 2;
		D3DTexture *t = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)(k < 0 ? 0x12 : drawn_formats[k]), D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t, 0, &locked, NULL, 0);
		for (int y = 0; y < SIDE; y++)
			for (int x = 0; x < SIDE; x++)
				*(DWORD *)((BYTE *)locked.pBits + (rows ? y * locked.Pitch + 4 * x : 4 * swizzled(x, y, SIDE, SIDE))) = words[y][x];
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

/* a rectangle with one set of places on every stage: from, over the whole */
static void plain_quad(float x, float y, float side, float whole)
{
	corner_of corners[4];
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		bool const right = i == 1 || i == 2, low = i >= 2;
		c.x = x + (right ? side : 0.0f);
		c.y = y + (low ? side : 0.0f);
		c.w = 1.0f;
		for (int set = 0; set < 4; set++)
		{
			c.sets[set][0] = right ? (set ? 1.0f : whole) : 0.0f;
			c.sets[set][1] = low ? (set ? 1.0f : whole) : 0.0f;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	quad(corners);
}

/* the noise drawn into each of the four, texel for texel */
static void drawn_make(void)
{
	D3DVIEWPORT8 const small_view = { 0, 0, SIDE, SIDE, 0.0f, 1.0f };
	for (int k = 0; k < KINDS; k++)
	{
		D3DSurface *level = D3DTexture_GetSurfaceLevel2(drawn_into[k], 0);
		D3DDevice_SetTexture(0, NULL);
		D3DDevice_SetRenderTarget(level, NULL);
		D3DDevice_SetViewport(&small_view);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff112233, 1.0f, 0);
		D3DDevice_SetTexture(0, noise);
		sampler_states(0, D3DTEXF_POINT, D3DTEXF_NONE, 3, 3);
		use_pixel_program(0, 0, 0, 0);
		plain_quad(0.0f, 0.0f, (float)SIDE, (float)SIDE);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release(level);
	}
}

/* every way the four parts can be signed, each texture's own texel and what
   it pushes, near and between the texels */
static void drawn_read(D3DTexture *const textures[KINDS])
{
	float const m[4] = { 0.11f, -0.07f, 0.05f, 0.13f };
	for (int k = 0; k < KINDS; k++)
		for (DWORD is_signed = 0; is_signed < 16; is_signed++)
			for (int shown = 0; shown < 2; shown++)
			{
				DWORD const filter = (is_signed ^ k) & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT;
				D3DDevice_SetTexture(0, textures[k]);
				D3DDevice_SetTexture(1, shown ? colors[0] : NULL);
				sampler_states(0, filter, D3DTEXF_NONE, 3, 3);
				sampler_states(1, D3DTEXF_POINT, D3DTEXF_NONE, 1, 1);
				D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, is_signed << 28);
				push_numbers(1, m);
				use_pixel_program(shown ? 2 : 0, 0, 0, shown);
				plain_quad(is_signed * 40.0f, (k * 2 + shown) * 40.0f, 37.0f, k < 2 ? (float)SIDE : 1.0f);
			}
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetTexture(1, NULL);
}

/* part four */
enum { SHAPES = 4 };
static WORD const shared_sizes[SHAPES][2] = { { 128, 64 }, { 64, 128 }, { 64, 64 }, { 32, 16 } };
static D3DTexture *shared[SHAPES];
static D3DSurface *shared_level[SHAPES], shared_rows[SHAPES];

static void shared_make(void)
{
	for (int k = 0; k < SHAPES; k++)
	{
		DWORD const bytes = shared_sizes[k][0] * shared_sizes[k][1] * 4u;
		shared[k] = D3DDevice_CreateTexture2(shared_sizes[k][0], shared_sizes[k][1], 1, 1, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
		shared_level[k] = D3DTexture_GetSurfaceLevel2(shared[k], 0);
		/* 80 pixels a row */
		shared_rows[k].Common = 0x50001;
		shared_rows[k].Data = shared[k]->Data;
		shared_rows[k].Format = 0x11229;
		shared_rows[k].Size = ((320u / 64 - 1) << 24) | ((bytes / 320 - 1) << 12) | 79u;
	}
}

static void shared_target(D3DSurface *target, DWORD width, DWORD height)
{
	D3DVIEWPORT8 const view = { 0, 0, width, height, 0.0f, 1.0f };
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderTarget(target, NULL);
	D3DDevice_SetViewport(&view);
	D3DDevice_SetTexture(0, noise);
	sampler_states(0, D3DTEXF_POINT, D3DTEXF_NONE, 1, 1);
	use_pixel_program(0, 0, 0, 0);
}

/* the target in rows drawn over in part, then the swizzled one, FIRST the
   whole of that before */
static void shared_draw(int k, int first, int frame)
{
	DWORD const width = shared_sizes[k][0], height = shared_sizes[k][1], rows = width * height * 4 / 320;
	if (first)
	{
		shared_target(shared_level[k], width, height);
		plain_quad(0.0f, 0.0f, (float)(width > height ? width : height), 100.0f);
	}
	shared_target(&shared_rows[k], 80, rows);
	plain_quad(10.0f + frame, 1.0f, rows / 2.0f, 40.0f);
	shared_target(shared_level[k], width, height);
	plain_quad(width / 4.0f, height / 4.0f + frame, height / 4.0f, 30.0f + frame);
	D3DDevice_SetTexture(0, NULL);
}

/* part five */
enum { PICTURES = 2, STEPS = 3 };
static D3DTexture *leveled[2][PICTURES];   /* drawn into, and the same words written into the memory */

static void leveled_make(void)
{
	for (int way = 0; way < 2; way++)
		for (int k = 0; k < PICTURES; k++)
			leveled[way][k] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)(k ? 0x07 : 0x06), D3DRTYPE_TEXTURE);
}

/* a level gets the noise from a row and a column on, one of its own for each picture, level and step */
static void level_fill(int way, int k, int level, int step)
{
	int const side = SIDE >> level, from = 1 + 5 * k + 3 * level + 7 * step;
	D3DLOCKED_RECT source, locked;
	if (!way)
	{
		D3DSurface *const surface = D3DTexture_GetSurfaceLevel2(leveled[way][k], level);
		shared_target(surface, side, side);
		corner_of corners[4];
		for (int i = 0; i < 4; i++)
		{
			corner_of const at = { i == 1 || i == 2 ? (float)side : 0.0f, i >= 2 ? (float)side : 0.0f, 1.0f, { { 0 } } };
			corners[i] = at;
			corners[i].sets[0][0] = at.x + from;
			corners[i].sets[0][1] = at.y + from;
			corners[i].sets[0][3] = 1.0f;
		}
		quad(corners);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release(surface);
		return;
	}
	D3DTexture_LockRect(noise, 0, &source, NULL, 0);
	D3DTexture_LockRect(leveled[way][k], level, &locked, NULL, 0);
	for (int y = 0; y < side; y++)
		for (int x = 0; x < side; x++)
			((DWORD *)locked.pBits)[swizzled(x, y, side, side)] = ((DWORD const *)((BYTE const *)source.pBits +
				((y + from) % SIDE) * source.Pitch))[(x + from) % SIDE];
	D3DTexture_UnlockRect(leveled[way][k], level);
	D3DTexture_UnlockRect(noise, 0);
}

/* both pictures in rectangles that shrink them past their last level, by the nearest level and by two of them; the
   second is read where the first pushes it, in the same draw */
static void leveled_read(int way, int step)
{
	static float const sides[5] = { 64.0f, 45.0f, 27.0f, 16.0f, 9.0f }, m[4] = { 0.11f, -0.07f, 0.05f, 0.13f };
	D3DDevice_SetTexture(0, leveled[way][0]);
	D3DDevice_SetTexture(1, leveled[way][1]);
	for (int i = 0; i < 20; i++)
	{
		int const shown = i / 5 % 2;
		sampler_states(0, i & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT, i < 10 ? D3DTEXF_POINT : D3DTEXF_LINEAR, 1, 1);
		sampler_states(1, i & 1 ? D3DTEXF_POINT : D3DTEXF_LINEAR, i < 10 ? D3DTEXF_LINEAR : D3DTEXF_POINT, 1, 1);
		push_numbers(1, m);
		use_pixel_program(2, 0, 0, shown);
		plain_quad(i % 5 * 70.0f + i / 10 * 350.0f, step * 160.0f + shown * 70.0f, sides[i % 5], 1.0f);
	}
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetTexture(1, NULL);
}

static D3DSurface *g_back, *g_depth;
static D3DVIEWPORT8 const g_view = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
static unsigned long g_brought;   /* copies from the backend's images to the memory while targets were read as textures */

/* the frame's back buffer, black, as the target of the whole view */
static void begin_picture(void)
{
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetViewport(&g_view);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
}

/* each stage's read against the rule, under every way the four parts can be signed: of the pair, of a compressed
   texture and of one of whole colours */
static void reads_by_rule(void)
{
	int right[3] = { 0, 0, 0 }, others[2] = { 0, 0 };
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_SetViewport(&g_view);
	for (DWORD is_signed = 0; is_signed < 16; is_signed++)
		for (DWORD stage = 1; stage < 4; stage++)
		{
			right[stage - 1] += by_rule(g_back, is_signed, stage, is_signed, PAIR);
			others[0] += by_rule(g_back, is_signed, stage, is_signed, BLOCKS);
			others[1] += by_rule(g_back, is_signed, stage, is_signed, WORDS);
		}
	D3DDevice_Swap(0);
	D3DResource_Release(g_back);
	for (int stage = 0; stage < 3; stage++)
		TEST_CHECK("water", stage == 0 ? "stage 1 reads its texture at the place the rule gives, for each of the 16 ways the "
			"pair's four parts can be signed" : stage == 1 ? "stage 2 likewise" : "stage 3 likewise", right[stage] == 16);
	TEST_CHECK("water", "the same on the three stages with a compressed texture in the pair's place: the colour sign holds "
		"for it too", others[0] == 48);
	TEST_CHECK("water", "and with a texture of whole colours", others[1] == 48);
}

/* frames of random draws, whose sums test.py compares across the runs */
static void random_frames(void)
{
	for (int frame = 0; frame < FRAMES; frame++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		seed = 0x9e3779b9u + frame * 7919u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(g_back, WIDTH, HEIGHT);
		printf("water %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
}

/* textures drawn into, then read, against the same words written into the memory */
static void reads_what_was_drawn(void)
{
	DWORD sums[2] = { 0, 0 };
	unsigned long before[8], after[8];
	bool same = true;
	drawn_fill();
	/* (twice: the second time each is drawn into again after it was
	   read) */
	for (int frame = 0; frame < 4; frame++)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		port_backend_counts(before);
		if (!(frame & 1))
			drawn_make();
		begin_picture();
		drawn_read(frame & 1 ? written : drawn_into);
		port_backend_counts(after);
		g_brought += after[4] - before[4];
		sums[frame & 1] = checksum(g_back, WIDTH, HEIGHT);
		if (frame & 1)
			same = same && sums[0] == sums[1];
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
	printf("water %d %08lx\n", FRAMES, (unsigned long)sums[0]);
	TEST_CHECK("water", "a texture that was drawn into gives, under each of the 16 colour signs, in rows and "
		"swizzled, with and without its alpha, what the same words in the memory give", same);
}

/* the same where the texture shares its memory with a target in rows */
static void reads_in_shared_memory(void)
{
	DWORD sum = 2166136261u, words = 2166136261u;
	unsigned long before[8], after[8];
	shared_make();
	for (int frame = 0; frame < 3; frame++)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		port_backend_counts(before);
		for (int k = 0; k < SHAPES; k++)
			shared_draw(k, frame == 0, frame);
		begin_picture();
		for (int k = 0; k < SHAPES; k++)
		{
			D3DDevice_SetTexture(0, shared[k]);
			sampler_states(0, D3DTEXF_POINT, D3DTEXF_NONE, 3, 3);
			use_pixel_program(0, 0, 0, 0);
			plain_quad(k * 140.0f, 0.0f, 128.0f, 1.0f);
		}
		D3DDevice_SetTexture(0, NULL);
		port_backend_counts(after);
		g_brought += after[4] - before[4];
		sum = (sum ^ checksum(g_back, WIDTH, HEIGHT)) * 16777619u;
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
	for (int k = 0; k < SHAPES; k++)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(shared[k], 0, &locked, NULL, 0);
		for (int i = 0; i < shared_sizes[k][0] * shared_sizes[k][1]; i++)
			words = (words ^ ((DWORD const *)locked.pBits)[i]) * 16777619u;
		D3DTexture_UnlockRect(shared[k], 0);
	}
	printf("water %d %08lx\nwater %d %08lx\n", FRAMES + 1, (unsigned long)sum, FRAMES + 2, (unsigned long)words);
}

/* pictures drawn a level at a time, read with their levels, against the same words written into the memory. A step
   draws all levels, or one of one picture alone, and reads both */
static void reads_levels_that_were_drawn(void)
{
	DWORD sums[2] = { 0, 0 };
	unsigned long before[8], after[8];
	bool same = true;
	leveled_make();
	for (int frame = 0; frame < 4; frame++)
	{
		int const way = frame & 1;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
		port_backend_counts(before);
		begin_picture();
		for (int step = 0; step < STEPS; step++)
		{
			for (int k = 0; k < PICTURES; k++)
				for (int level = 0; level < LEVELS; level++)
					if (!step || (k == step - 1 && level == step))
						level_fill(way, k, level, step + frame / 2);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			D3DDevice_SetViewport(&g_view);
			leveled_read(way, step);
		}
		port_backend_counts(after);
		g_brought += after[4] - before[4];
		sums[way] = checksum(g_back, WIDTH, HEIGHT);
		same = same && (!way || sums[0] == sums[1]);
		D3DDevice_Swap(0);
		D3DResource_Release(g_back);
	}
	printf("water %d %08lx\nbrought back %lu\n", FRAMES + 3, (unsigned long)sums[0], g_brought);
	TEST_CHECK("water", "a picture drawn a level at a time and read with its levels gives what the same words in the memory "
		"give, two of them in one draw, and after one level was drawn over", same);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	unsigned long counts[8];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL water no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&g_depth);
	fill_textures();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	load_own_program(textures_program, 4);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	reads_by_rule();
	random_frames();
	reads_what_was_drawn();
	reads_in_shared_memory();
	reads_levels_that_were_drawn();
	port_backend_counts(counts);
	printf("frames checked %lu, different %lu, draws on the backend %lu\n", counts[6], counts[7], counts[0]);
	D3DResource_Release(g_depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
