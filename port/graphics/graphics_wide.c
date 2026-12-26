/* port/graphics/graphics_wide.c: a span's pixels side by side from end to end, the
   way nearly every draw goes. graphics_raster.c hands over the span's inputs a part
   a vector, a pixel a lane, and every step until the colour keeps that shape: four
   pixels at once or, on a processor with AVX2 and FMA, eight (port_form). Whether a
   draw may go so, and how each stage's texels are read, is worked out here once a
   draw. The pixels' steps are written once, in graphics_pixel_lanes.h, and built at
   the end of this file in each form that graphics_lanes.h lists:

   - each stage's level, place and weights for the span's pixels at once,
     the clamp, the border and the wrap on a power of two among them (the
     other address modes: port_wide_edges);
   - each texel as one 32-bit word (alpha, red, green, blue from the top
     byte), whatever the format: every format read here has parts of whole
     255ths (four-bit parts are n * 17 255ths, the same fraction as n
     15ths; a compressed block's colours and alphas are made as bytes by
     the public rules), so a compressed block is sixteen words, kept in a
     small tile of blocks a stage (struct port_wide_tile);
   - the parts of the pixels' texels side by side: a part's byte to its
     value (port_wide_part), then the same two weighings along the row and
     one between the rows as port_plan_bilinear_of's (two slices of them
     for a volume), for the parts the combiners read;
   - the combiners for eight pixels from their values, not register by
     register (graphics_combiners_eight.c).

   Each lane takes its pixel's own steps on its own numbers in the same
   order, so each part is the same bits. Three steps are written another
   way:

   - a byte's value, the division by 255: n times (1/256 + 1/65536), which
     a float holds whole, plus n times the rest of 1/255, whose own
     rounding is far below the sum's; port_wide_exact checks all 256
     against port_over_255 at the start, in the rounding the draws need
     (plan->nearest), and without it nothing here is used. Eight at a time
     the first product and the sum are one fused step: the product has at
     most 16 bits, so it had no rounding of its own to lose. No other step
     is fused;
   - a weight of 0 is weighed like any other (port_plan_bilinear_of leaves
     the other texels unread): t + (other - t) * 0 is t, for finite texels
     never -0;
   - a level of detail is not worked out where every level gives the same
     texels (any_level).

   A stage the words do not cover (the water's, texture mode 6; a depth map the
   lanes cannot compare; 5-5-5 and 5-6-5 texels) or a level of detail that is not a number sends the
   span pixel by pixel through graphics_plan_levels.c, graphics_plan_reads.c and
   graphics_plan_colour.c, from the same inputs (port_wide_alone). The checks of
   those files' steps turn this way off.
   HALO2_PORT_PIXEL_WIDE: unset or 1 this; 0, never; 4, four pixels at
   once on any processor; halves, eight as two fours; check: graphics_raster.c
   draws every band both ways, pixel by pixel and side by side, and compares the
   bytes and the counts; check4 and checkhalves, the same with those two. */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>   /* which steps the processor has */
#endif

#include "graphics_plan.h"

#pragma STDC FP_CONTRACT OFF

static struct port_wide_register port_wide_registers[PORT_PLAN_BANDS];

typedef unsigned port_uvec __attribute__((vector_size(16)));

static int port_wide_exact;
#define PORT_WIDE_MOST (1.0f / 256.0f + 1.0f / 65536.0f)
static float const port_wide_rest = (float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0));

int port_pixel_wide_mode(void)
{
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strncmp(asked, "check", 5) == 0 ? 2 : 1;
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

/* the best form this processor can take, or, WITHOUT_AVX2, the best it could
   take if it had none */
static enum port_form port_form_best(int without_avx2)
{
#if PORT_WIDE_AVX2
	unsigned a, b, c, d, low, high;
	unsigned const wide = 1u << 12 | 1u << 23 | 1u << 27 | 1u << 28;   /* FMA, POPCNT, XGETBV, AVX */
	int steps;
	if (!__get_cpuid(1, &a, &b, &c, &d))
		return PORT_FORM_FOUR;
	steps = (c & (1u << 19)) != 0;   /* SSE4.1 */
	if (!without_avx2 && (c & wide) == wide)
	{
		/* (and the system keeps the wide registers) */
		__asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
		if ((low & 6) == 6 && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 5)))
			return PORT_FORM_EIGHT;
	}
	return steps ? PORT_FORM_HALVES : PORT_FORM_FOUR;
#elif PORT_WIDE_EIGHT
	(void)without_avx2;
	return PORT_FORM_HALVES;
#else
	(void)without_avx2;
	return PORT_FORM_FOUR;
#endif
}

/* the form in use. HALO2_PORT_PIXEL_WIDE=4 holds it at four pixels and halves
   at the halves; check4 and checkhalves are the checks of those */
enum port_form port_form(void)
{
	static int kept = -1;
	int form = __atomic_load_n(&kept, __ATOMIC_RELAXED);
	if (form < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		if (asked && strncmp(asked, "check", 5) == 0)
			asked += 5;
		form = asked && strcmp(asked, "4") == 0 ? PORT_FORM_FOUR : port_form_best(asked && strcmp(asked, "halves") == 0);
		__atomic_store_n(&kept, form, __ATOMIC_RELAXED);
	}
	return form;
}

/* 2^-24, and each part's byte of a word three times over, in the low 24
   bits (port_wide8_weigh_large) */
#define PORT_WIDE_SMALL (1.0f / 16777216.0f)
#define PORT_WIDE_THRICE(b) { (b) * 0x010101 | (int)0x80000000, ((b) + 4) * 0x010101 | (int)0x80000000, \
	((b) + 8) * 0x010101 | (int)0x80000000, ((b) + 12) * 0x010101 | (int)0x80000000 }
static port_ivec const port_wide_thrice_of[4] = { PORT_WIDE_THRICE(2), PORT_WIDE_THRICE(1), PORT_WIDE_THRICE(0),
	PORT_WIDE_THRICE(3) };
#define port_wide_thrice ((__m128i const *)(void const *)port_wide_thrice_of)

/* four bytes (a lane each, 0 to 255) as their parts' values */
static inline __attribute__((always_inline)) port_vec port_wide_part(port_ivec bytes)
{
	port_vec n = (port_vec)_mm_cvtepi32_ps((__m128i)bytes);
	return n * port_vsplat(PORT_WIDE_MOST) + n * port_vsplat(port_wide_rest);
}

/* a swizzled coordinate's low bits (12 at most) spread to the even ones */
static uint32_t port_wide_spread[4096];

__attribute__((constructor)) static void port_wide_begin(void)
{
	int i, ok = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 4096; i++)
		port_wide_spread[i] = (uint32_t)port_spread_bits((DWORD)i);
	for (i = 0; i < 256; i += 4)
	{
		port_vec v = port_wide_part((port_ivec){ i, i + 1, i + 2, i + 3 });
		int k;
		for (k = 0; k < 4; k++)
		{
			float a = v[k], b = (float)(i + k) / 255.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
			/* the same, 2^24 times over, from the byte three times over (the
			   sum has at most 48 bits: a double's) */
			a = (float)((double)((i + k) * 0x010101) * (1.0 + 1.0 / 16777216.0));
			b *= 16777216.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
		}
	}
	port_wide_exact = ok;
}

/* a band's compressed blocks as words, for a stage's even levels or its
   odd ones: 32 blocks across and four down, each in its place by the low
   bits of its column and row, the texels in rows as the level has them, so
   two side by side are side by side here too: the first column again after
   the last. With each block its own bytes (eight for DXT1, the rest 0;
   sixteen for the others) and its kind (0: a place never filled): what a
   place holds depends on those alone, and a read compares them all, so it
   needs no clearing between draws, and a block the game writes over is
   worked out again. The eight-pixel reads compare a block's bytes once a
   draw and band. The tile's window says which: the level it is on (none at
   a band's start), the 32 columns and four rows of the level's blocks from
   LEFT and TOP, and a bit (a word a row of places) for each place that
   holds its block of the window, compared or worked out since. A place
   given another block loses its bit. */
#define PORT_WIDE_TILE_COLUMNS 32
#define PORT_WIDE_TILE_ROWS 4
#define PORT_WIDE_TILE_ROW (4 * PORT_WIDE_TILE_COLUMNS + 4)
#define PORT_WIDE_TILE_PLACES (PORT_WIDE_TILE_COLUMNS * PORT_WIDE_TILE_ROWS)
struct port_plan_level;
struct __attribute__((aligned(64))) port_wide_tile
{
	uint32_t valid[PORT_WIDE_TILE_ROWS];
	struct port_plan_level const *level;
	int left, top;
	/* (a load that starts two texels before a row's first stays inside) */
	uint32_t before[9];
	uint32_t texels[4 * PORT_WIDE_TILE_ROWS][PORT_WIDE_TILE_ROW];
	uint32_t bytes[PORT_WIDE_TILE_PLACES][4];
	unsigned char kinds[PORT_WIDE_TILE_PLACES];
};

static struct port_wide_tile port_wide_tiles[PORT_PLAN_BANDS][PORT_TEXTURE_STAGES][2];

/* a block's sixteen texels put in their place of the tile */
static inline __attribute__((always_inline)) void port_wide_tile_put(struct port_wide_tile *p, unsigned place,
	uint32_t const texels[16])
{
	unsigned column = place % PORT_WIDE_TILE_COLUMNS, k;
	uint32_t *to = &p->texels[place / PORT_WIDE_TILE_COLUMNS * 4][column * 4];
	p->valid[place / PORT_WIDE_TILE_COLUMNS] &= ~(1u << column);
	for (k = 0; k < 4; k++, to += PORT_WIDE_TILE_ROW)
	{
		__m128i row = _mm_load_si128((__m128i const *)(void const *)(texels + 4 * k));
		_mm_store_si128((__m128i *)(void *)to, row);
		if (!column)
			_mm_store_si128((__m128i *)(void *)(to + 4 * PORT_WIDE_TILE_COLUMNS), row);
	}
}

/* a place filled from the block at BLOCK */
static __attribute__((noinline)) void port_wide_block_fill(struct port_wide_tile *p, unsigned place, BYTE const *block,
	int kind)
{
	uint32_t __attribute__((aligned(16))) texels[16];
	uint32_t *bytes = p->bytes[place];
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_block_texels(texels, block, kind, 0);
	port_wide_tile_put(p, place, texels);
}

#if PORT_WIDE_AVX2
/* the same eight texels at a time */
__attribute__((noinline, target("avx2"))) static void port_wide_block_fill_eight(struct port_wide_tile *p,
	unsigned place, BYTE const *block, int kind)
{
	struct port_wide_parts parts;
	uint32_t __attribute__((aligned(32))) texels[16];
	uint32_t *bytes = p->bytes[place];
	__m256i two = _mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14), first, second;
	__m256 colors;
	uint32_t bits;
	if (kind == PORT_TEXEL_DXT3)
	{
		port_wide_block_fill(p, place, block, kind);
		return;
	}
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_colors_of(&parts, bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2], kind == PORT_TEXEL_DXT1 ? 1 : 2);
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	colors = _mm256_broadcast_ps((__m128 const *)(void const *)parts.colors);
	first = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)bits), two)));
	second = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)(bits >> 16)), two)));
	if (kind == PORT_TEXEL_DXT5)
	{
		__m256i three = _mm256_setr_epi32(0, 3, 6, 9, 12, 15, 18, 21), alphas;
		port_wide_alphas_of(&parts, bytes[0] & 0xffff);
		alphas = _mm256_load_si256((__m256i const *)(void const *)parts.alphas);
		first = _mm256_or_si256(first, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)((bytes[0] >> 16) | (bytes[1] << 16))), three)));
		second = _mm256_or_si256(second, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)(bytes[1] >> 8)), three)));
	}
	_mm256_store_si256((__m256i *)(void *)texels, first);
	_mm256_store_si256((__m256i *)(void *)(texels + 8), second);
	port_wide_tile_put(p, place, texels);
}
#endif

/* the block at BLOCK in its PLACE of the tile, worked out again where the
   place holds another's */
static inline __attribute__((always_inline)) void port_wide_block_at(BYTE const *block, int kind, unsigned place,
	struct port_wide_tile *p)
{
	__m128i own = kind == PORT_TEXEL_DXT1 ? _mm_loadl_epi64((__m128i const *)(void const *)block) :
		_mm_loadu_si128((__m128i const *)(void const *)block);
	if (__builtin_expect(_mm_movemask_epi8(_mm_cmpeq_epi32(own, _mm_load_si128((__m128i const *)(void const *)
			p->bytes[place]))) != 0xffff || p->kinds[place] != kind, 0))
	{
#if PORT_WIDE_AVX2
		if (port_form() == PORT_FORM_EIGHT)
			port_wide_block_fill_eight(p, place, block, kind);
		else
#endif
			port_wide_block_fill(p, place, block, kind);
	}
}

/* the same, by the block's column and row (X and Y over 4): its first
   texel, a row PORT_WIDE_TILE_ROW words after the last */
static inline __attribute__((always_inline)) uint32_t const *port_wide_block_of(BYTE const *block, int kind, DWORD x,
	DWORD y, struct port_wide_tile *p)
{
	port_wide_block_at(block, kind, ((x >> 2) % PORT_WIDE_TILE_COLUMNS) | ((y >> 2) % PORT_WIDE_TILE_ROWS) *
		PORT_WIDE_TILE_COLUMNS, p);
	return &p->texels[y & (4 * PORT_WIDE_TILE_ROWS - 4)][x & (4 * PORT_WIDE_TILE_COLUMNS - 4)];
}

/* the places a span's lanes read of their levels: columns x0 and x1, rows
   y0 and y1 and (a volume's) slices z0 and z1, inside the level (before
   port_wide_edges they may lie past it, on either side) */
struct __attribute__((aligned(32))) port_wide_places
{
	DWORD x0[PORT_WIDE_MOST_LANES], x1[PORT_WIDE_MOST_LANES], y0[PORT_WIDE_MOST_LANES], y1[PORT_WIDE_MOST_LANES];
	DWORD z0[PORT_WIDE_MOST_LANES], z1[PORT_WIDE_MOST_LANES];
};

/* the lanes of OUT_OF, whose texels are not all inside their levels, each
   coordinate through the address mode; the lanes of ODD (read by
   themselves later) are given place 0. The answer: a bit for each texel
   the border mode leaves out, eight a lane */
static __attribute__((noinline)) unsigned long long port_wide_edges(struct port_plan_level const *const levels[],
	struct port_wide_places *at, unsigned out_of, unsigned odd, int volume)
{
	unsigned long long border = 0;
	for (; out_of; out_of &= out_of - 1)
	{
		unsigned lane = (unsigned)__builtin_ctz(out_of), k;
		struct port_sampler const *s = &levels[lane]->s;
		/* (a place before the first texel is below 0, whatever a long's size) */
		long x = (int32_t)at->x0[lane], y = (int32_t)at->y0[lane], z = volume ? (int32_t)at->z0[lane] : 0;
		int in_x[2], in_y[2], in_z[2] = { 1, 1 };
		at->x0[lane] = at->x1[lane] = at->y0[lane] = at->y1[lane] = at->z0[lane] = at->z1[lane] = 0;
		if (odd & (1u << lane))
			continue;
		in_x[0] = port_address(s->address_u, x, s->width, &at->x0[lane]);
		in_x[1] = port_address(s->address_u, x + 1, s->width, &at->x1[lane]);
		in_y[0] = port_address(s->address_v, y, s->height, &at->y0[lane]);
		in_y[1] = port_address(s->address_v, y + 1, s->height, &at->y1[lane]);
		if (volume)
		{
			in_z[0] = port_address(s->address_w, z, s->depth, &at->z0[lane]);
			in_z[1] = port_address(s->address_w, z + 1, s->depth, &at->z1[lane]);
		}
		if (!(in_x[0] & in_x[1] & in_y[0] & in_y[1] & in_z[0] & in_z[1]))
			for (k = 0; k < 8; k++)
				if (!(in_x[k & 1] & in_y[(k >> 1) & 1] & in_z[k >> 2]))
					border |= 1ull << (8 * lane + k);
	}
	return border;
}

/* a pixel's four texels (x0 y0, x1 y0, x0 y1, x1 y1) in its place of T */
static inline __attribute__((always_inline)) void port_wide_quad(uint32_t *t, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	_mm_store_si128((__m128i *)(void *)t, _mm_setr_epi32((int)a, (int)b, (int)c, (int)d));
}

/* a lane's texels from a kept level */
static inline __attribute__((always_inline)) void port_wide_quad_kept(struct port_kept_level const *kept,
	struct port_wide_places const *at, int point, uint32_t *t, unsigned lane)
{
	uint32_t const *above = kept->texels + (size_t)at->y0[lane] * kept->row, *below;
	if (point)
	{
		t[0] = above[at->x0[lane]];
		return;
	}
	below = kept->texels + (size_t)at->y1[lane] * kept->row;
	port_wide_quad(t, above[at->x0[lane]], above[at->x1[lane]], below[at->x0[lane]], below[at->x1[lane]]);
}

static inline __attribute__((always_inline)) void port_wide_fetch_blocks(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD x0 = at->x0[lane], x1 = at->x1[lane], y0 = at->y0[lane], y1 = at->y1[lane];
		struct port_wide_tile *own = tiles + (l->slots >> 2);
		BYTE const *row = l->s.bits + (y0 >> 2) * l->s.pitch, *block = row + (x0 >> 2) * block_bytes;
		uint32_t const *p;
		unsigned k = PORT_WIDE_TILE_ROW * (y0 & 3) + (x0 & 3);
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		p = port_wide_block_of(block, kind, x0, y0, own);
		if (point)
		{
			t[lane][0] = p[k];
			continue;
		}
		if (x1 == x0 + 1 && y1 == y0 + 1 && (x0 & 3) != 3 && (y0 & 3) != 3)
		{
			/* the four in one block */
			_mm_store_si128((__m128i *)(void *)t[lane], _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(p + k))), (__m64 const *)(void const *)(p + k + PORT_WIDE_TILE_ROW))));
			continue;
		}
		/* across blocks: each texel's word taken before the next block is
		   looked up (two blocks may share a place) */
		{
			unsigned k1 = PORT_WIDE_TILE_ROW * (y0 & 3) + (x1 & 3);
			BYTE const *across = row + (x1 >> 2) * block_bytes;
			uint32_t a = p[k], b, c;
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y0, own);
			b = p[k1];
			row = l->s.bits + (y1 >> 2) * l->s.pitch;
			block = row + (x0 >> 2) * block_bytes;
			across = row + (x1 >> 2) * block_bytes;
			p = port_wide_block_of(block, kind, x0, y1, own);
			k = PORT_WIDE_TILE_ROW * (y1 & 3) + (x0 & 3);
			k1 = PORT_WIDE_TILE_ROW * (y1 & 3) + (x1 & 3);
			c = p[k];
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y1, own);
			port_wide_quad(t[lane], a, b, c, p[k1]);
		}
	}
}

static inline __attribute__((always_inline)) void port_wide_fetch_rows(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_sampler const *s = &levels[lane]->s;
		BYTE const *row = s->bits + at->y0[lane] * s->pitch;
		DWORD x0 = at->x0[lane] * bytes, x1 = at->x1[lane] * bytes;
		BYTE const *below;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, row + x0);
			continue;
		}
		below = s->bits + at->y1[lane] * s->pitch;
		if (bytes == 4 && x1 == x0 + 4)
		{
			/* two words side by side, twice */
			__m128i four = _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(row + x0))), (__m64 const *)(void const *)(below + x0)));
			if (kind == PORT_TEXEL_XRGB8888)
				four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u));
			_mm_store_si128((__m128i *)(void *)t[lane], four);
			continue;
		}
		port_wide_quad(t[lane], port_wide_word(s, kind, row + x0), port_wide_word(s, kind, row + x1),
			port_wide_word(s, kind, below + x0), port_wide_word(s, kind, below + x1));
	}
}

static inline __attribute__((always_inline)) void port_wide_fetch_swizzled(
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD mask = l->swizzle_mask, common = l->swizzle_common;
		DWORD x0 = at->x0[lane], y0 = at->y0[lane], x1, y1;
		/* port_plan_fetch's offsets: the common bits spread, a longer
		   side's other bits (the shorter side has none) above them: from
		   bit common to bit 2 * common */
		DWORD sx0 = port_wide_spread[x0 & mask] | ((x0 & ~mask) << common);
		DWORD sy0 = (port_wide_spread[y0 & mask] << 1) | ((y0 & ~mask) << common);
		DWORD sx1, sy1;
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes);
			continue;
		}
		x1 = at->x1[lane];
		y1 = at->y1[lane];
		sx1 = port_wide_spread[x1 & mask] | ((x1 & ~mask) << common);
		sy1 = (port_wide_spread[y1 & mask] << 1) | ((y1 & ~mask) << common);
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy0) * bytes), port_wide_word(s, kind, s->bits + (sx0 | sy1) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy1) * bytes));
	}
}

/* the stages whose texture is one colour (the game binds a texture of a
   few white, black or grey texels where a program asks for one more than
   the material has): every level the stage can read is kept and each of
   its texels is the same word. Whatever the place, the filter and the
   level of detail, a read then weighs that word with itself, which gives
   its parts back exactly, as long as the place is a number
   (graphics_raster.c asks that of each triangle:
   port_raster_alike_holds). So the stage is a constant of the draw: its
   coordinates are not weighed, no level of detail is worked out for it
   and no texel is read, and the program's code is written with its value.
   HALO2_PORT_PIXEL_ALIKE=0: every stage is read */
static int port_pixel_alike_value = -1;

void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level;
	if (port_pixel_alike_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_ALIKE");
		port_pixel_alike_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_alike_value || plan->wide != 1)
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], levels = state->samplers[stage].mip_levels;
		struct port_plan_texture const *t = &plan->textures[stage];
		uint32_t word = 0;
		if (state->texture_modes[stage] != 1 || !state->samplers[stage].on || (t->flat != 1 && t->flat != 2) || !levels)
			continue;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		for (level = 0; level < levels; level++)
		{
			struct port_kept_level const *kept = __atomic_load_n(&t->level[level].kept, __ATOMIC_ACQUIRE);
			/* (the levels past one of one colour are asked for here: the
			   bands may never read them) */
			if (!kept && level)
				kept = port_kept_ask(&t->level[level], 0);
			if (!kept || kept == port_kept_none || !kept->alike || (level && kept->texels[0] != word))
				break;
			word = kept->texels[0];
			/* (no band reads it now: it is in use all the same) */
			__atomic_store_n(&((struct port_kept_level *)kept)->seen, __atomic_load_n(&port_kept_beats, __ATOMIC_RELAXED),
				__ATOMIC_RELAXED);
		}
		if (level < levels)
			continue;
		plan->alike |= 1u << stage;
		plan->alike_value[stage][0] = (float)((word >> 16) & 0xff) / 255.0f;
		plan->alike_value[stage][1] = (float)((word >> 8) & 0xff) / 255.0f;
		plan->alike_value[stage][2] = (float)(word & 0xff) / 255.0f;
		plan->alike_value[stage][3] = t->alpha_one ? 1.0f : (float)(word >> 24) / 255.0f;
	}
}

unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan)
{
	return plan->alike;
}

/* whether a span of the draw side by side asks a triangle's planes for a
   cube map's or a dot-product read's level (port_lod_planes' NEEDS) */
int port_pixel_plan_points(struct port_pixel_plan const *plan)
{
	return plan->points || plan->cube_lods || plan->wide == 2;
}

/* a swizzled volume: each coordinate's bits from the texture's tables
   (port_wide_volume_of) */
static inline __attribute__((always_inline)) void port_wide_fetch_slices(struct port_plan_texture const *texture,
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		uint32_t const *x = texture->volume[0] + l->volume_at[0], *y = texture->volume[1] + l->volume_at[1];
		uint32_t const *z = texture->volume[2] + l->volume_at[2];
		DWORD x0 = x[at->x0[lane]], y0 = y[at->y0[lane]], z0 = z[at->z0[lane]], x1, y1, z1;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes);
			continue;
		}
		x1 = x[at->x1[lane]];
		y1 = y[at->y1[lane]];
		z1 = z[at->z1[lane]];
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z0) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z0) * bytes));
		port_wide_quad(t[PORT_WIDE_MOST_LANES + lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z1) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z1) * bytes));
	}
}

/* HOW: 1, each lane reads one texel; 2, every lane reads the same level */
#define PORT_WIDE_TAKES struct port_plan_level const *const levels[], struct port_wide_places const *at, int how, \
	struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes
#define PORT_WIDE_BLOCKS(name, kind) \
	static void port_wide_blocks_##name(PORT_WIDE_TAKES) \
	{ \
		if (how & 1) \
			port_wide_fetch_blocks(levels, at, 1, tiles, t, lanes, kind); \
		else \
			port_wide_fetch_blocks(levels, at, 0, tiles, t, lanes, kind); \
	}
#define PORT_WIDE_TEXELS(name, kind) \
	static void port_wide_rows_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_rows(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_rows(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_swizzled_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_swizzled(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_swizzled(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_slices_##name(struct port_plan_texture const *texture, \
		struct port_plan_level const *const levels[], struct port_wide_places const *at, int point, \
		uint32_t t[][4], unsigned lanes) \
	{ \
		if (point) \
			port_wide_fetch_slices(texture, levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_slices(texture, levels, at, 0, t, lanes, kind); \
	}
PORT_WIDE_BLOCKS(dxt1, PORT_TEXEL_DXT1)
PORT_WIDE_BLOCKS(dxt3, PORT_TEXEL_DXT3)
PORT_WIDE_BLOCKS(dxt5, PORT_TEXEL_DXT5)
PORT_WIDE_TEXELS(argb8888, PORT_TEXEL_ARGB8888)
PORT_WIDE_TEXELS(xrgb8888, PORT_TEXEL_XRGB8888)
PORT_WIDE_TEXELS(argb4444, PORT_TEXEL_ARGB4444)
PORT_WIDE_TEXELS(y8, PORT_TEXEL_Y8)
PORT_WIDE_TEXELS(ay8, PORT_TEXEL_AY8)
PORT_WIDE_TEXELS(a8, PORT_TEXEL_A8)
PORT_WIDE_TEXELS(a8y8, PORT_TEXEL_A8Y8)
PORT_WIDE_TEXELS(p8, PORT_TEXEL_P8)

/* the readers for eight pixels, or none */
#define PORT_WIDE_FETCH(form) static port_wide_fetch port_wide##form##_fetch_of(int read, int kind);
PORT_EACH_FORM_OF_EIGHT(PORT_WIDE_FETCH)
#undef PORT_WIDE_FETCH

/* a level's reader of words, or none */
static port_wide_fetch port_wide_fetch_of(int read, int kind)
{
#if PORT_WIDE_EIGHT
	if (port_form() != PORT_FORM_FOUR)
	{
		port_wide_fetch eight = PORT_FORM_OF_EIGHT(fetch_of)(read, kind);
		if (eight)
			return eight;
	}
#endif
	if (read == PORT_PLAN_READ_BLOCKS)
		return kind == PORT_TEXEL_DXT1 ? port_wide_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ? port_wide_blocks_dxt3 :
			port_wide_blocks_dxt5;
	if (read != PORT_PLAN_READ_ROWS && read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb8888 : port_wide_swizzled_argb8888;
	case PORT_TEXEL_XRGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_xrgb8888 : port_wide_swizzled_xrgb8888;
	case PORT_TEXEL_ARGB4444: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb4444 : port_wide_swizzled_argb4444;
	case PORT_TEXEL_Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_y8 : port_wide_swizzled_y8;
	case PORT_TEXEL_AY8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_ay8 : port_wide_swizzled_ay8;
	case PORT_TEXEL_A8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8 : port_wide_swizzled_a8;
	case PORT_TEXEL_A8Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8y8 : port_wide_swizzled_a8y8;
	case PORT_TEXEL_P8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_p8 : port_wide_swizzled_p8;
	default: return NULL;
	}
}

/* a volume's levels, its tables of places and its reader (t->fetch_volume;
   none: it goes pixel by pixel): port_swizzle3 deals the bits of x, y and
   z in turn from the lowest, each dropping out when its bits run out, so
   a texel's place is three parts or'ed together, each coordinate's bits
   moved to its own places; the next whole number moved so is the last
   one plus 1 with every other place set, so that the carry crosses them */
static void port_wide_volume_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD levels)
{
	unsigned used[3] = { 0, 0, 0 };
	DWORD level;
	t->fetch_volume = NULL;
	if (!s->on || !s->swizzled || !s->volume || !levels)
		return;
	for (level = 0; level < levels; level++)
	{
		struct port_plan_level *l = &t->level[level];
		uint32_t places[3] = { 0, 0, 0 };
		DWORD sizes[3], bits[3], bit, i;
		unsigned out = 0, k;
		port_plan_level_of(l, s, level);
		sizes[0] = l->s.width;
		sizes[1] = l->s.height;
		sizes[2] = l->s.depth;
		for (k = 0; k < 3; k++)
		{
			if (!sizes[k] || used[k] + sizes[k] > PORT_WIDE_VOLUME)
				return;
			bits[k] = port_size_bits(sizes[k]);
		}
		if (bits[0] + bits[1] + bits[2] > 30 || l->s.kind != s->kind)
			return;
		for (bit = 0; bit < bits[0] || bit < bits[1] || bit < bits[2]; bit++)
			for (k = 0; k < 3; k++)
				if (bit < bits[k])
					places[k] |= 1u << out++;
		for (k = 0; k < 3; k++)
		{
			uint32_t *table = t->volume[k] + used[k], next = 0;
			for (i = 0; i < sizes[k]; i++)
			{
				table[i] = next;
				next = ((next | ~places[k]) + 1) & places[k];
			}
			l->volume_at[k] = (unsigned short)used[k];
			used[k] += sizes[k];
		}
	}
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888: t->fetch_volume = port_wide_slices_argb8888; break;
	case PORT_TEXEL_XRGB8888: t->fetch_volume = port_wide_slices_xrgb8888; break;
	case PORT_TEXEL_ARGB4444: t->fetch_volume = port_wide_slices_argb4444; break;
	case PORT_TEXEL_Y8: t->fetch_volume = port_wide_slices_y8; break;
	case PORT_TEXEL_AY8: t->fetch_volume = port_wide_slices_ay8; break;
	case PORT_TEXEL_A8: t->fetch_volume = port_wide_slices_a8; break;
	case PORT_TEXEL_A8Y8: t->fetch_volume = port_wide_slices_a8y8; break;
	case PORT_TEXEL_P8: t->fetch_volume = port_wide_slices_p8; break;
	default: break;
	}
}

static int port_wide_edges_of(struct port_plan_level const *l, int volume)
{
	DWORD all = ~(DWORD)0;
	if (l->s.address_u == 2 || (l->s.address_u == 1 && l->wrap_u == all) ||
		l->s.address_v == 2 || (l->s.address_v == 1 && l->wrap_v == all) ||
		(volume && (l->s.address_w == 2 || (l->s.address_w == 1 && l->wide_b[3] == -1))))
		return 4;
	return (l->s.address_u == 4 ? 1 : 0) | (l->s.address_v == 4 ? 2 : 0) | (volume && l->s.address_w == 4 ? 8 : 0);
}

/* how many of a texel's parts, from the red on, are the red (GREY, by its
   format) once a border with the word WORD may stand for a texel */
static int port_wide_grey_of(int grey, int borders, DWORD word)
{
	DWORD red = (word >> 16) & 0xff;
	if (borders && grey == 4 && word >> 24 != red)
		grey = 3;
	return borders && (word & 0xffffff) != red * 0x010101u ? 0 : grey;
}

/* the largest squared change a pixel at which port_stage_lod's test of a
   stage's NUMBERS surely finds it not minified (with a bias B, half the
   logarithm of the square plus B above 0), with room for the logarithm's
   own error; 0 when no change is sure */
static float port_plan_near_most(float const numbers[8])
{
	if (numbers[6] > 0.5f || !(numbers[2] > -16.0f && numbers[2] < 16.0f))
		return 0.0f;
	return numbers[2] == 0.0f ? 0.998f : 0.99f * powf(2.0f, -2.0f * numbers[2]);
}

/* a band's next draw compares each block it reads again */
void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band)
{
	DWORD u;
	if (plan->wide)
		for (u = 0; u < plan->used_count; u++)
			port_wide_tiles[band][plan->used[u]][0].level = port_wide_tiles[band][plan->used[u]][1].level = NULL;
}

int port_wide_own(struct port_plan_texture const *t)
{
	return t->parts & ~(t->alpha_one ? 8 : 0) & ~(t->grey == 4 ? 14 : t->grey == 3 ? 6 : 0);
}

/* whether the lanes may read the stage's depth map side by side, and the
   masks of its places */
static int port_wide_shadow_of(struct port_plan_texture *t, struct port_sampler const *s)
{
	int side;
	/* a map in rows, its coordinates in texels, as the game makes them */
	if (!s->linear || s->cube || s->bytes != 4 || s->width < 2 || s->height < 2 || s->width > 0x10000 ||
		s->height > 0x10000 || s->shadow_function == PORT_SHADOW_RAW)
		return 0;
	for (side = 0; side < 2; side++)
	{
		DWORD mode = side ? s->address_v : s->address_u, size = side ? s->height : s->width;
		if (mode == 2 || (mode == 1 && (size & (size - 1))))
			return 0;
		t->shadow_wrap[side] = mode == 1 ? (int)size - 1 : -1;
	}
	return 1;
}

/* the parts of an earlier stage's texel that a dot product of STAGE takes */
static void port_wide_feeds(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	plan->textures[state->input_textures[stage]].fed |= state->dot_mappings[stage] < 4 ? 7 : 15;
}

/* a stage's reads as words: each level's way of reading must be the first's.
   FETCH, or FETCH_VOLUME or SHADOW, is set where there is such a way, and the
   EDGES its levels ask for */
static void port_wide_fetches_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD mode, int borders)
{
	DWORD const levels = s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
	DWORD level, face;
	if ((mode == 1 || mode == 9) && t->fast)
	{
		t->fetch = port_wide_fetch_of(t->level[0].read, t->level[0].s.kind);
		for (level = 0; level < levels; level++)
		{
			t->edges |= port_wide_edges_of(&t->level[level], 0);
			if (t->level[level].read != t->level[0].read)
				t->fetch = NULL;
		}
	}
	else if ((mode == 3 || mode == 11 || mode == 12) && t->cube_fast)
	{
		t->fetch = port_wide_fetch_of(t->faces[0][0].read, t->faces[0][0].s.kind);
		for (face = 0; face < 6; face++)
			for (level = 0; level < levels; level++)
			{
				t->edges |= port_wide_edges_of(&t->faces[face][level], 0);
				if (t->faces[face][level].read != t->faces[0][0].read)
					t->fetch = NULL;
			}
	}
	else if ((mode == 1 || mode == 2) && s->kind == PORT_TEXEL_DEPTH24)
	{
		t->shadow = port_wide_shadow_of(t, s);
		/* (the answer is one number, but past an edge with a border it is the
		   border's: often black with an alpha of 1) */
		if (t->shadow)
			t->grey = port_wide_grey_of(4, borders, s->border);
	}
	else if (mode == 2)
	{
		port_wide_volume_of(t, s, levels);
		for (level = 0; level < levels; level++)
			t->edges |= port_wide_edges_of(&t->level[level], 1);
	}
}

/* which of port_wide8_flat's reads a stage takes (FLAT) */
static int port_wide_flat_of(struct port_plan_texture const *t, struct port_sampler const *s, DWORD mode)
{
	int read;
	if (!t->fetch || t->edges)
		return 0;
	read = mode == 1 || mode == 9 ? t->level[0].read : t->faces[0][0].read;
	if (read == PORT_PLAN_READ_BLOCKS)
		return 1;
	if (read == PORT_PLAN_READ_SWIZZLED && (s->kind == PORT_TEXEL_ARGB8888 || s->kind == PORT_TEXEL_XRGB8888 ||
		s->kind == PORT_TEXEL_Y8 || (s->kind == PORT_TEXEL_P8 && s->palette)))
		return 2;
	return t->rows_words ? 3 : 0;
}

/* a stage that sets its register: how its texels are read side by side; 0 when
   it has to go pixel by pixel */
static int port_wide_texture_of(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD stage)
{
	struct port_plan_texture *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD const mode = state->texture_modes[stage];
	int const borders = s->address_u == 4 || s->address_v == 4 || (mode == 2 && s->address_w == 4);
	t->fetch = NULL;
	t->fetch_volume = NULL;
	t->shadow = 0;
	t->flat = 0;
	t->together = t->most > 1 && port_pixel_spread_together();
	t->parts = t->held = 15;
	t->edges = 0;
	t->any_level = port_level_free(s) && t->most < 2;
	if (mode > 4 && s->on && !t->any_level)
		plan->points = 1;
	if (!s->on)
	{
		/* a stage that is off: its register stays 0 */
		plan->wide_zero |= 1u << (PORT_REG_T0 + stage);
		return 1;
	}
	t->alpha_one = (s->kind == PORT_TEXEL_XRGB8888 || s->kind == PORT_TEXEL_Y8) && !borders;
	t->grey = port_wide_grey_of(s->kind == PORT_TEXEL_Y8 || s->kind == PORT_TEXEL_A8Y8 || s->kind == PORT_TEXEL_A8 ? 3 :
		s->kind == PORT_TEXEL_AY8 ? 4 : 0, borders, s->border);
	/* (its alpha, or the part that is its alpha, is looked at whatever the
	   program reads) */
	if (plan->kill >> stage & 1)
		t->fed |= t->grey == 4 ? 1 : 8;
	port_wide_fetches_of(t, s, mode, borders);
	t->rows_words = (mode != 1 && mode != 9) || t->level[0].read != PORT_PLAN_READ_ROWS || (t->edges & 4) ? 0 :
		s->kind == PORT_TEXEL_ARGB8888 ? 1 : s->kind == PORT_TEXEL_XRGB8888 ? 2 : 0;
	t->own = port_wide_own(t);
	t->flat = port_wide_flat_of(t, s, mode);
	return t->fetch || t->fetch_volume || t->shadow;
}

/* the flat stages whose level of detail an earlier one's numbers give too
   (LIKE) */
static void port_wide_like_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->like = 0;
		if (state->texture_modes[stage] == 1 && !t->any_level)
			for (i = 0; i < stage && !t->like; i++)
				if (state->texture_modes[i] == 1 && !plan->textures[i].any_level && plan->textures[i].most == t->most &&
					memcmp(plan->textures[i].numbers, t->numbers, sizeof(t->numbers)) == 0)
					t->like = (int)i + 1;
	}
}

/* whether a draw's spans may go this way, and what they read, once a draw
   (port_plan_begin_in's last step): plan->wide 1 when its texture stages
   all go through the words, 3 when they do and some are dot products
   (their levels of detail come after the texels they read), 2 when the
   stages go pixel by pixel and the rest side by side, 0 never;
   plan->wide_reads the inputs they need */
void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u;
	int dots = 0;
	unsigned reads = 0, registers;
	plan->wide = 0;
	if (!port_pixel_wide_mode() || !port_wide_exact || !plan->spans || !plan->nearest ||
		(_mm_getcsr() & 0x6000) || plan->check || plan->code_check)
		return;
	plan->wide = 1;
	plan->points = 0;
	plan->wide_zero = 0xfu << PORT_REG_T0;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		plan->textures[u].fed = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture *t = &plan->textures[stage];
		if (mode != 1 || state->samplers[stage].kind == PORT_TEXEL_DEPTH24)
			reads |= PORT_WIDE_READS_R << stage;
		/* a dot-product stage reads the texel of a stage before it (two for
		   mode 11, which takes stage 3's vector too). (Mode 6 likewise, and its
		   reads go pixel by pixel: a draw of the water's has a stage no word
		   reader takes anyway, the pairs) */
		if (mode == 6)
			plan->wide = 2;
		else if (mode > 4)
		{
			dots = 1;
			port_wide_feeds(plan, state, stage);
			if (mode == 11)
			{
				port_wide_feeds(plan, state, 3);
				reads |= PORT_WIDE_READS_R << 3;
			}
		}
		t->near_most = port_plan_near_most(t->numbers);
		/* (several reads from a texel a pixel on, whatever the bias) */
		if (t->most > 1 && t->near_most > 0.998f)
			t->near_most = 0.998f;
		/* (a dot product alone reads no texel, so it needs no level, and
		   sets no register: it stays 0) */
		if (mode == 17)
		{
			t->any_level = 1;
			continue;
		}
		plan->wide_zero &= ~(1u << (PORT_REG_T0 + stage));
		if (mode != 4 && !port_wide_texture_of(plan, state, stage))
			plan->wide = 2;
	}
	port_wide_like_of(plan, state);
	if (plan->wide == 2)
		reads |= 0xfu * PORT_WIDE_READS_R;
	else if (dots)
		plan->wide = 3;
	registers = port_plan_registers_of(plan);
	if (registers & (1u << PORT_REG_V0))
		reads |= PORT_WIDE_READS_V0;
	if (plan->needs_sum || (registers & (1u << PORT_REG_V1)))
		reads |= PORT_WIDE_READS_V1;
	plan->wide_reads = reads;
}

/* what graphics_raster.c asks a draw's plan: 0 when its spans do not go side
   by side, else the inputs they read (PORT_WIDE_READS_...; the first bit
   always) */
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan)
{
	return plan->wide ? 1u | plan->wide_reads : 0;
}

/* a draw that must go through the walk of a pixel at a time
   (graphics_raster.c's port_raster_plan_own), and one whose spans hold one row's pixels only
   (its stages go pixel by pixel, four of a row at once) */
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan)
{
	plan->wide = 0;
	if (!plan->code)
		port_plan_code_of(plan);
}

int port_pixel_plan_rows_apart(struct port_pixel_plan const *plan)
{
	return plan->wide == 2;
}

/* the span pixel by pixel until the combiners, from the same inputs */
static __attribute__((noinline)) void port_wide_alone(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const columns[PORT_SPAN], long row,
	port_vec const *in, port_vec out[4])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	float __attribute__((aligned(16))) shaded[PORT_SPAN][4];
	port_vec turned[4];
	long places[PORT_SPAN];
	unsigned lane;
	DWORD stage;
	int part;
	port_span_turn(&in[0], turned);
	memcpy(w->diffuse, turned, sizeof(turned));
	port_span_turn(&in[4], turned);
	memcpy(w->specular, turned, sizeof(turned));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_span_turn(&in[8 + 4 * stage], turned);
		for (lane = 0; lane < PORT_SPAN; lane++)
			memcpy(w->texture[lane][stage], &turned[lane], sizeof(turned[lane]));
	}
	memcpy(w->fog, &in[24], sizeof(w->fog));
	for (lane = 0; lane < PORT_SPAN; lane++)
		places[lane] = columns[lane];
	if (planes)
	{
		/* (a draw whose stages go side by side has not set the triangle's
		   planes out: graphics_raster.c) */
		if (plan->wide != 2)
			port_pixel_plan_lods_triangle(plan, band, planes);
		port_pixel_plan_span_lods(plan, band, lanes, state, planes, places, row);
	}
	else
		for (lane = 0; lane < lanes; lane++)
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
	port_pixel_plan_span_shade(plan, band, lanes, state, shaded);
	for (stage = 0; plan->kill >> stage; stage++)
		for (lane = 0; lane < lanes && (plan->kill >> stage & 1); lane++)
			if (port_plan_bands[band].span_in[3 + stage][lane][3] < PORT_ALPHA_KILLED &&
				port_plan_bands[band].span_in[3 + stage][lane][3] >= -PORT_ALPHA_KILLED)
			{
				uint32_t const mark = PORT_PIXEL_LEFT_OUT;
				uint32_t was;
				memcpy(&was, &shaded[lane][3], sizeof(was));
				state->counts->shaded -= was != mark;
				memcpy(&shaded[lane][3], &mark, sizeof(mark));
			}
	for (part = 0; part < 4; part++)
		turned[part] = port_vload(shaded[part]);
	port_span_turn(turned, out);
}

#if PORT_WIDE_EIGHT
/* ---- a pass over the screen, for both forms of eight ----

   What graphics_pixel_lanes_passes.h keeps of a pass from one group of pixels
   to the next. */

#define PORT_EVEN_TEXELS 16      /* texels a pass's stages read at a pixel, four a stage */
#define PORT_EVEN_FAR 4096.0f    /* how far out a place in texels may lie */
#define PORT_EVEN_COLUMNS 640
static int port_pixel_even_value = -1;

/* the inputs (PORT_W(span)'s 25) of the eight pixels from COLUMN of ROW on, of the
   triangle OF is about, as the longer way works them out */
typedef void (*port_even_places)(void const *of, long column, long row, void *inputs);

static struct __attribute__((aligned(64))) port_wide_even
{
	int texels, stages;
	int scaled;                      /* some stage steps another power of two: ROWS, below */
	int plain;                       /* every stage reads its four parts, none a grey */
	int moved;                       /* stage 2's place comes from a texel: modes 17 and 9 */
	int given;                       /* some stage's places are off the grid: from PLACES */
	port_even_places places;
	void const *of;
	long row;                                  /* the row AT is for */
	struct
	{
		uint32_t const *at;                    /* column 0's texel on that row */
		BYTE const *bits;
		size_t pitch;
		int x, y, last;                        /* its place from the pixel's; the last row */
		int hold;                              /* held at the first and last row, else come round */
		unsigned parts;                        /* those a stage weighs */
	} texel[PORT_EVEN_TEXELS];
	struct
	{
		int slot, weighed, own, grey;
		int from[4];                           /* its four texels (the first alone when it weighs none) */
		float a, b;
	} stage[PORT_TEXTURE_STAGES];
	/* the rows weighed along themselves, of the thread that walks the band */
	struct port_even_rows *rows;
	struct
	{
		int top, bottom;                       /* which of its two rows (bottom -1: it weighs one) */
		float b;
	} between[PORT_TEXTURE_STAGES];
} port_wide_evens[PORT_PLAN_BANDS];

/* a stage's rows: the pass's columns and what they read (all of it equal:
   the columns are still right), where the rows come from (that too: the
   rows are), the texels of each column and the weight between them, and
   two of the texture's rows, a part after another, 2^24 times as large as
   the parts are (PORT_W(weigh_large)) */
#define PORT_EVEN_UNITS (PORT_EVEN_COLUMNS / 8 + 1)
struct port_even_rows
{
	struct port_even_stage
	{
		struct port_even_across
		{
			long from, to;                     /* the columns, FROM a multiple of eight */
			float x, step;                     /* column 0's place in texels, and the step */
			float corner, scale;               /* GIVEN: the first corner's coordinate at X, a STEP a column, */
			int last, wrap, linear, given;     /* and the texels a unit */
		} across;
		struct port_even_down
		{
			unsigned long draw;                /* the plan's number, new for each draw */
			BYTE const *bits;
			size_t pitch;
			float y, step, corner, scale;
			int last, wrap, own, given;
		} down;
		long of[2];                            /* the texture's rows held (-1: none) */
		unsigned char have[2][PORT_EVEN_UNITS];   /* which eight columns of each are worked out */
		unsigned char how[PORT_EVEN_UNITS];    /* how eight columns' texels are read (PORT_W(even_fill)) */
		int __attribute__((aligned(32))) at[2][8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) a[8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) number[2][4][8 * PORT_EVEN_UNITS];
	} stage[PORT_TEXTURE_STAGES];
};
static __thread struct port_even_rows *port_even_rows_own;

/* a triangle of a pass, as the raster stage gives it: its first corner's four stages'
   coordinates, their changes across and down, the corner's place, and the triangle's
   columns */
struct port_even_triangle
{
	float const (*corner)[4], (*across)[4], (*down)[4];
	float fx, fy;
	long left, right;
};

/* whether passes go by rows at all */
static int port_even_on(void)
{
	if (port_pixel_even_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_EVEN");
		port_pixel_even_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_even_value;
}

/* the calling thread's rows, on a cache line, kept to its end; NULL without memory */
static struct port_even_rows *port_even_rows_ready(void)
{
	if (!port_even_rows_own)
	{
		char *room = (char *)calloc(1, sizeof(struct port_even_rows) + 64);
		if (room)
			port_even_rows_own = (struct port_even_rows *)(void *)(room + (64 - ((size_t)room & 63)));
	}
	return port_even_rows_own;
}

/* where a stage's texels lie as words in rows: in the texture itself, or in its level
   kept worked out; 0 when it is not kept */
static int port_even_words(struct port_plan_texture const *t, BYTE const **bits, size_t *pitch)
{
	struct port_plan_level const *l = &t->level[0];
	struct port_kept_level const *kept;
	if (t->flat == 3)
	{
		*bits = l->s.bits;
		*pitch = l->s.pitch;
		return 1;
	}
	kept = port_kept_at(l);
	if (!kept)
		return 0;
	*bits = (BYTE const *)kept->texels;
	*pitch = (size_t)kept->row * 4;
	return 1;
}

/* the pass's texel at X, Y from a pixel's own place in the texture of T, whose words
   lie at BITS: one of those it has, or a new one; its number */
static int port_even_texel(struct port_wide_even *e, struct port_plan_texture const *t, BYTE const *bits, size_t pitch,
	int x, int y)
{
	struct port_plan_level const *l = &t->level[0];
	int const hold = l->wrap_v == ~(DWORD)0, last = l->wide_b[1];
	int j;
	for (j = 0; j < e->texels; j++)
		if (e->texel[j].bits == bits && e->texel[j].x == x && e->texel[j].y == y && e->texel[j].pitch == pitch &&
			e->texel[j].last == last && e->texel[j].hold == hold)
			return j;
	e->texel[j].bits = bits;
	e->texel[j].pitch = pitch;
	e->texel[j].x = x;
	e->texel[j].y = y;
	e->texel[j].last = last;
	e->texel[j].hold = hold;
	e->texel[j].parts = 0;
	e->texels++;
	return j;
}
#endif

#define PORT_WIDE_LANES 4
#include "graphics_pixel_lanes.h"
#undef PORT_WIDE_LANES
#define PORT_WIDE_LANES 8
#if PORT_WIDE_AVX2
PORT_BUILT_FOR("avx2,fma,popcnt")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#endif
#if PORT_WIDE_EIGHT
#define PORT_WIDE_HALVES
PORT_BUILT_FOR("sse4.1")
#include "graphics_pixel_lanes.h"
PORT_BUILT_END
#undef PORT_WIDE_HALVES
#endif
#undef PORT_WIDE_LANES
