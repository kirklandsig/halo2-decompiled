/* port/graphics/graphics_pixel_lanes.h: the pixel stage's steps on a span's
   pixels side by side. A part of graphics_pixel.c, which includes it once a
   form (graphics_lanes.h). */

#include "graphics_lanes.h"

/* a lane's own of eight numbers, by its count (0 to 7) */
PORT_W_INLINE wide_vec PORT_W(spread_pick)(float const numbers[8], wide_ivec count)
{
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(permutevar8x32_ps)(PORT_M(load_ps)(numbers), (__m256i)count);
#else
	return (wide_vec){ numbers[count[0] & 7], numbers[count[1] & 7], numbers[count[2] & 7], numbers[count[3] & 7] };
#endif
}

/* port_vclamp(v, 0, 1) (graphics_pixel.c's two choices as the packed
   minimum with 1 first, then the packed maximum with 0 first) */
PORT_W_INLINE wide_vec PORT_W(clamp)(wide_vec v)
{
	return port_w_most(port_w_splat(0.0f), port_w_least(port_w_splat(1.0f), v));
}

/* bytes (a lane each, 0 to 255) as their parts' values: port_wide_part.
   (Eight at a time the first product goes into the sum as it is: it has
   no rounding of its own, n * 257 being at most 16 bits) */
PORT_W_INLINE wide_vec PORT_W(part)(wide_ivec bytes)
{
	wide_vec n = port_w_float(bytes);
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(fmadd_ps)((__m256)n, PORT_M(set1_ps)(PORT_WIDE_MOST), (__m256)(n * port_w_splat(port_wide_rest)));
#else
	return n * port_w_splat(PORT_WIDE_MOST) + n * port_w_splat(port_wide_rest);
#endif
}

/* a part's byte of each lane's word: red, green, blue, alpha */
PORT_W_INLINE wide_ivec PORT_W(byte_of)(wide_ivec words, int part)
{
	if (part == 3)
		return port_w_down(words, 24);
	if (part == 2)
		return words & 0xff;
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(shuffle_epi8)((__m256i)words, part ?
		PORT_M(setr_epi8)(1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1, -1, 13, -1, -1, -1, 1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1,
			-1, 13, -1, -1, -1) :
		PORT_M(setr_epi8)(2, -1, -1, -1, 6, -1, -1, -1, 10, -1, -1, -1, 14, -1, -1, -1, 2, -1, -1, -1, 6, -1, -1, -1, 10, -1,
			-1, -1, 14, -1, -1, -1));
#else
	return port_w_down(words, part ? 8 : 16) & 0xff;
#endif
}

/* a texel's place held to 0 and the level's LAST */
PORT_W_INLINE wide_ivec PORT_W(hold)(wide_ivec at, wide_ivec last)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(max_epi32)(PORT_M(min_epi32)((__m256i)at, (__m256i)last), PORT_M(setzero_si256)());
#else
	wide_ivec past = at > last;
	at = (at & ~past) | (last & past);
	return at & (at > -1);
#endif
}

/* four words of each lane, the lane's at PORT_W_OF, a word a vector */
#if PORT_WIDE_LANES == 8
#define PORT_W_PAIR(lane) PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(_mm_loadu_ps(PORT_W_OF(lane))), \
	_mm_loadu_ps(PORT_W_OF(lane + 4)), 1)
#define PORT_W_FOUR \
	__m256 a = PORT_W_PAIR(0), b = PORT_W_PAIR(1), c = PORT_W_PAIR(2), d = PORT_W_PAIR(3); \
	__m256 ab = PORT_M(unpacklo_ps)(a, b), cd = PORT_M(unpacklo_ps)(c, d); \
	out[0] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[1] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee); \
	ab = PORT_M(unpackhi_ps)(a, b); \
	cd = PORT_M(unpackhi_ps)(c, d); \
	out[2] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[3] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee);
#else
#define PORT_W_FOUR \
	__m128 a = _mm_loadu_ps(PORT_W_OF(0)), b = _mm_loadu_ps(PORT_W_OF(1)), c = _mm_loadu_ps(PORT_W_OF(2)); \
	__m128 d = _mm_loadu_ps(PORT_W_OF(3)), ab = _mm_unpacklo_ps(a, b), cd = _mm_unpacklo_ps(c, d); \
	out[0] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[1] = (wide_vec)_mm_movehl_ps(cd, ab); \
	ab = _mm_unpackhi_ps(a, b); \
	cd = _mm_unpackhi_ps(c, d); \
	out[2] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[3] = (wide_vec)_mm_movehl_ps(cd, ab);
#endif

/* the lanes' levels' numbers at PLACE in each (four words) */
PORT_W_INLINE void PORT_W(turn)(struct port_plan_level const *const levels[], size_t place, wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)((BYTE const *)levels[lane] + place))
	PORT_W_FOUR
#undef PORT_W_OF
}

/* the lanes' four texels */
PORT_W_INLINE void PORT_W(turn_texels)(uint32_t const (*t)[4], wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)t[lane])
	PORT_W_FOUR
#undef PORT_W_OF
}
#undef PORT_W_FOUR
#undef PORT_W_PAIR

/* 1 when every lane of a weight (0 to 1, from PORT_W(floor)) is 0: then
   what it weighs is its first number alone, c0 + (c1 - c0) * 0, the same
   bits for any two texels (a unit that rounds down would make two texels
   of 0 weigh to -0: port_plan_wide_of keeps such a draw off this path) */
PORT_W_INLINE int PORT_W(none)(wide_vec weight)
{
#if PORT_WIDE_LANES == 8
	return PORT_M(testz_si256)((__m256i)weight, (__m256i)weight);
#else
	return !port_w_bits((wide_ivec)weight != 0);
#endif
}

/* four texels (their words, a texel of each lane a vector) weighed along
   the row by A and between the rows by B */
PORT_W_INLINE void PORT_W(weigh)(struct port_plan_texture const *t, wide_vec const words[4],
	wide_vec a, wide_vec b, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4], top, bottom;
		if (part == 3 && t->alpha_one)
		{
			out[3] = port_w_splat(1.0f);
			break;
		}
		if (part && part < t->grey)
		{
			out[part] = out[0];
			continue;
		}
		if (!((t->parts >> part) & 1))
			continue;
		for (k = 0; k < 4; k++)
			c[k] = PORT_W(part)(PORT_W(byte_of)((wide_ivec)words[k], part));
		top = c[0] + (c[1] - c[0]) * a;
		bottom = c[2] + (c[3] - c[2]) * a;
		out[part] = top + (bottom - top) * b;
	}
}

/* the whole number below each lane's value and what is left of it
   (port_floorf's, within 2^31 of 0; with eight lanes at any number, the
   whole number as port_texel_whole's) */
PORT_W_INLINE wide_ivec PORT_W(floor)(wide_vec v, wide_vec *rest)
{
#if PORT_WIDE_LANES == 8
	/* (the unit's own step down; 0 where V is -0, whose rest then has the
	   other sign: a weight of 0 all the same) */
	__m256 below = PORT_M(round_ps)((__m256)v, 1);   /* 1: down (the Windows headers leave the name out) */
	*rest = v - (wide_vec)below;
	return (wide_ivec)PORT_M(cvtps_epi32)(below);
#else
	wide_ivec i = port_w_whole(v), down;
	wide_vec whole = port_w_float(i);
	down = whole > v;
	whole -= (wide_vec)(down & (wide_ivec)port_w_splat(1.0f));
	*rest = v - whole;
	return i + down;
#endif
}

#if PORT_WIDE_LANES == 8
/* the blocks a span's eight pixels read of one level put in the tile and
   compared, those the tile's window has no bit for: SPAN: their columns
   (two), then their rows (of blocks, counted on past the level's side
   where it wraps, whose number of blocks is a power of two). The window is
   moved over the span's where it does not hold them all, and keeps the
   bits of the places in both. 0: the span is wider than a window */
__attribute__((noinline)) static int PORT_W(tile_have)(struct port_wide_tile *p,
	struct port_plan_level const *l, int kind, __m256i const span[4])
{
	DWORD across = l->wrap_u >> 2, down = l->wrap_v >> 2, block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	int __attribute__((aligned(16))) bounds[4];
	int left, right, top, bottom, row, k;
	__m256i one = PORT_M(set1_epi32)(1), columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1), bits, all, x[2], y[2];
	/* the least and the largest column and row, the largest as the least of
	   the numbers turned over (~n) */
	all = PORT_M(cmpeq_epi32)(one, one);
	x[0] = PORT_M(min_epi32)(span[0], span[1]);
	x[1] = PORT_M(xor_si256)(PORT_M(max_epi32)(span[0], span[1]), all);
	y[0] = PORT_M(min_epi32)(span[2], span[3]);
	y[1] = PORT_M(xor_si256)(PORT_M(max_epi32)(span[2], span[3]), all);
	x[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi32)(x[0], x[1]), PORT_M(unpackhi_epi32)(x[0], x[1]));
	y[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi32)(y[0], y[1]), PORT_M(unpackhi_epi32)(y[0], y[1]));
	x[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi64)(x[0], y[0]), PORT_M(unpackhi_epi64)(x[0], y[0]));
	x[0] = PORT_M(min_epi32)(x[0], PORT_M(permute2x128_si256)(x[0], x[0], 1));
	_mm_store_si128((__m128i *)(void *)bounds, PORT_M(castsi256_si128)(x[0]));
	left = bounds[0];
	right = ~bounds[1];
	top = bounds[2];
	bottom = ~bounds[3];
	/* (places read are within 2^23 of 0, so these fit) */
	if (right - left >= PORT_WIDE_TILE_COLUMNS || bottom - top >= PORT_WIDE_TILE_ROWS)
		return 0;
	if (p->level != l)
	{
		p->level = l;
		p->left = left - (PORT_WIDE_TILE_COLUMNS - 1 - (right - left)) / 2;
		p->top = top - (PORT_WIDE_TILE_ROWS - 1 - (bottom - top)) / 2;
		_mm_store_si128((__m128i *)(void *)p->valid, _mm_setzero_si128());
	}
	else
	{
		if (left < p->left || right >= p->left + PORT_WIDE_TILE_COLUMNS)
		{
			int to = left - (PORT_WIDE_TILE_COLUMNS - 1 - (right - left)) / 2, by = to - p->left;
			uint32_t lost = ~0u;
			/* the columns the window leaves: those before its new first, or
			   from its new end on */
			if (by > -PORT_WIDE_TILE_COLUMNS && by < PORT_WIDE_TILE_COLUMNS)
			{
				unsigned first = (unsigned)(by > 0 ? p->left : to) % PORT_WIDE_TILE_COLUMNS;
				lost = (1u << (by > 0 ? by : -by)) - 1;
				lost = lost << first | lost >> ((32 - first) & 31);
			}
			for (k = 0; k < PORT_WIDE_TILE_ROWS; k++)
				p->valid[k] &= ~lost;
			p->left = to;
		}
		if (top < p->top || bottom >= p->top + PORT_WIDE_TILE_ROWS)
		{
			int to = top - (PORT_WIDE_TILE_ROWS - 1 - (bottom - top)) / 2, by = to - p->top;
			for (k = 0; k < PORT_WIDE_TILE_ROWS; k++)
				if (by >= PORT_WIDE_TILE_ROWS || by <= -PORT_WIDE_TILE_ROWS || (by > 0 ? k < by : k >= PORT_WIDE_TILE_ROWS + by))
					p->valid[(unsigned)(p->top + k) % PORT_WIDE_TILE_ROWS] = 0;
			p->top = to;
		}
	}
#ifdef PORT_WIDE_HALVES
	x[0] = PORT_M(and_si256)(span[0], columns);
	x[1] = PORT_M(and_si256)(span[1], columns);
	bits = port_halves_bothi(_mm_or_si128(port_halves_bit(port_halves_lowi(x[0])), port_halves_bit(port_halves_lowi(x[1]))),
		_mm_or_si128(port_halves_bit(port_halves_highi(x[0])), port_halves_bit(port_halves_highi(x[1]))));
#else
	bits = PORT_M(or_si256)(PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[0], columns)),
		PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[1], columns)));
#endif
	for (row = top; row <= bottom; row++)
	{
		__m256i at = PORT_M(set1_epi32)(row);
		__m256i here = PORT_M(and_si256)(bits, PORT_M(or_si256)(PORT_M(cmpeq_epi32)(span[2], at), PORT_M(cmpeq_epi32)(span[3], at)));
		__m128i half = _mm_or_si128(PORT_M(castsi256_si128)(here), PORT_M(extracti128_si256)(here, 1));
		unsigned place = (unsigned)row % PORT_WIDE_TILE_ROWS;
		uint32_t need, missing;
		BYTE const *blocks;
		half = _mm_or_si128(half, _mm_shuffle_epi32(half, 0x4e));
		half = _mm_or_si128(half, _mm_shuffle_epi32(half, 0xb1));
		need = (uint32_t)_mm_cvtsi128_si32(half);
		missing = need & ~p->valid[place];
		blocks = l->s.bits + (size_t)((DWORD)row & down) * l->s.pitch;
		for (; missing; missing &= missing - 1)
		{
			unsigned column = (unsigned)__builtin_ctz(missing);
			DWORD x = (DWORD)(p->left + (int)((column - (unsigned)p->left) % PORT_WIDE_TILE_COLUMNS));
			port_wide_block_at(blocks + (size_t)(x & across) * block_bytes, kind, place * PORT_WIDE_TILE_COLUMNS + column, p);
		}
		p->valid[place] |= need;
	}
	return 1;
}

#ifdef PORT_WIDE_HALVES
/* the bytes of one of a register's four words a lane, by the low two bits
   of the lane's number */
static inline __attribute__((always_inline)) __m128i PORT_W(row_picks)(__m128i at)
{
	at = _mm_shuffle_epi8(_mm_slli_epi32(_mm_and_si128(at, _mm_set1_epi32(3)), 2),
		_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
	return _mm_add_epi8(at, _mm_set1_epi32(0x03020100));
}
#endif

/* the texels eight pixels of one level weigh, a corner a vector (WORDS: x0
   y0, x1 y0, x0 y1, x1 y1): X0 and X1 their columns, Y0 and Y1 their rows,
   counted on past the level's side where it wraps. A column and the next
   are side by side in the tile whatever block they are in, so each
   pixel's two pairs are two loads (a lane whose X1 is its X0, held at the
   level's edge, gets the texel after it: its weight is 0). 0: the tile
   cannot hold the span's blocks */
static inline __attribute__((always_inline)) int PORT_W(blocks_beside)(struct port_plan_level const *l,
	int kind, struct port_wide_tile *p, __m256i x0, __m256i x1, __m256i y0, __m256i y1, __m256 words[4])
{
	__m256i span[4], valid, away, column, one = PORT_M(set1_epi32)(1), columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1);
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = p->texels[0];
	int row;
	span[0] = PORT_M(srai_epi32)(x0, 2);
	span[1] = PORT_M(srai_epi32)(x1, 2);
	span[2] = PORT_M(srai_epi32)(y0, 2);
	span[3] = PORT_M(srai_epi32)(y1, 2);
	away = PORT_M(set1_epi32)(p->left);
	away = PORT_M(andnot_si256)(columns, PORT_M(or_si256)(PORT_M(sub_epi32)(span[0], away), PORT_M(sub_epi32)(span[1], away)));
	column = PORT_M(set1_epi32)(p->top);
	column = PORT_M(or_si256)(PORT_M(sub_epi32)(span[2], column), PORT_M(sub_epi32)(span[3], column));
	away = PORT_M(or_si256)(away, PORT_M(andnot_si256)(PORT_M(set1_epi32)(PORT_WIDE_TILE_ROWS - 1), column));
	/* the bits of each pixel's blocks: its two rows' words, at its two
	   columns (the permute reads its row's two low bits) */
#ifdef PORT_WIDE_HALVES
	{
		/* (no shift by a number a lane here: the columns' bits made, and
		   none of them missing) */
		__m128i const held = _mm_load_si128((__m128i const *)(void const *)p->valid);
		__m128i const both[2] = { port_halves_lowi(columns), port_halves_highi(columns) };
		__m128i lost[2];
		for (row = 0; row < 2; row++)
		{
			__m128i const bits = _mm_or_si128(port_halves_bit(_mm_and_si128(((__m128i const *)&span[0])[row], both[row])),
				port_halves_bit(_mm_and_si128(((__m128i const *)&span[1])[row], both[row])));
			__m128i const above = _mm_shuffle_epi8(held, PORT_W(row_picks)(((__m128i const *)&span[2])[row]));
			__m128i const below = _mm_shuffle_epi8(held, PORT_W(row_picks)(((__m128i const *)&span[3])[row]));
			lost[row] = _mm_andnot_si128(_mm_and_si128(above, below), bits);
		}
		valid = port_halves_bothi(lost[0], lost[1]);
	}
#define PORT_WIDE_HELD(valid) PORT_M(testz_si256)(valid, valid)
#else
	valid = PORT_M(broadcastsi128_si256)(_mm_load_si128((__m128i const *)(void const *)p->valid));
	valid = PORT_M(castps_si256)(PORT_M(and_ps)(PORT_M(permutevar_ps)(PORT_M(castsi256_ps)(valid), span[2]),
		PORT_M(permutevar_ps)(PORT_M(castsi256_ps)(valid), span[3])));
	valid = PORT_M(and_si256)(PORT_M(srlv_epi32)(valid, PORT_M(and_si256)(span[0], columns)),
		PORT_M(srlv_epi32)(valid, PORT_M(and_si256)(span[1], columns)));
#define PORT_WIDE_HELD(valid) PORT_M(testc_si256)(valid, one)
#endif
	if (__builtin_expect(p->level != l || !PORT_M(testz_si256)(away, away) || !PORT_WIDE_HELD(valid), 0))
		if (!PORT_W(tile_have)(p, l, kind, span))
			return 0;
#undef PORT_WIDE_HELD
	(void)one;
	column = PORT_M(and_si256)(x0, PORT_M(set1_epi32)(4 * PORT_WIDE_TILE_COLUMNS - 1));
	away = PORT_M(set1_epi32)(4 * PORT_WIDE_TILE_ROWS - 1);
	valid = PORT_M(set1_epi32)(PORT_WIDE_TILE_ROW);
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y0, away), valid), column));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y1, away), valid), column));
	/* (the compiler would take the places out of the vectors again, two
	   steps each, where a load is one) */
	__asm__ volatile("" : "+m"(from));
	for (row = 0; row < 2; row++)
	{
		int const *f = from[row];
#define PORT_WIDE_PAIRS(a, b) _mm_shuffle_ps(_mm_loadu_ps((float const *)(void const *)(texels + f[a])), \
	_mm_loadu_ps((float const *)(void const *)(texels + f[b] - 2)), _MM_SHUFFLE(3, 2, 1, 0))
		__m256 first = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(0, 1)), PORT_WIDE_PAIRS(4, 5), 1);
		__m256 second = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(2, 3)), PORT_WIDE_PAIRS(6, 7), 1);
#undef PORT_WIDE_PAIRS
		words[2 * row] = PORT_M(shuffle_ps)(first, second, 0x88);
		words[2 * row + 1] = PORT_M(shuffle_ps)(first, second, 0xdd);
	}
	return 1;
}

/* port_wide_spread of eight coordinates' low bits (four bits at a time by
   a table of sixteen), and their other bits above */
static inline __attribute__((always_inline)) __m256i PORT_W(spread_places)(__m256i v, __m256i mask,
	__m128i common, int down)
{
	__m256i low = PORT_M(and_si256)(v, mask), spread;
	spread = PORT_M(or_si256)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf)), PORT_M(or_si256)(
		PORT_M(slli_epi32)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf0)), 4),
		PORT_M(slli_epi32)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf00)), 8)));
	spread = PORT_M(shuffle_epi8)(PORT_M(broadcastsi128_si256)(_mm_setr_epi8(0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80,
		81, 84, 85)), spread);
	if (down)
		spread = PORT_M(add_epi32)(spread, spread);
	return PORT_M(or_si256)(spread, PORT_M(sll_epi32)(PORT_M(andnot_si256)(mask, v), common));
}

/* port_wide_fetch_swizzled for eight pixels of one level: their places at
   once, then the texels as they are, made words four at a time */
static inline __attribute__((always_inline)) void PORT_W(fetch_swizzled)(
	struct port_plan_level const *l, struct port_wide_places const *at, uint32_t t[][4], int kind)
{
	struct port_sampler const *s = &l->s;
	DWORD bytes = port_wide_bytes(kind);
	__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), x0, x1, y0, y1;
	__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
	uint32_t __attribute__((aligned(32))) from[4][8];
	BYTE const *bits = s->bits;
	unsigned lane;
	x0 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->x0), mask, common, 0);
	x1 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->x1), mask, common, 0);
	y0 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->y0), mask, common, 1);
	y1 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->y1), mask, common, 1);
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(or_si256)(x0, y0));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(or_si256)(x1, y0));
	PORT_M(store_si256)((__m256i *)(void *)from[2], PORT_M(or_si256)(x0, y1));
	PORT_M(store_si256)((__m256i *)(void *)from[3], PORT_M(or_si256)(x1, y1));
	for (lane = 0; lane < 8; lane++)
	{
		__m128i four;
		uint32_t v[4];
		unsigned k;
		for (k = 0; k < 4; k++)
		{
			BYTE const *p = bits + from[k][lane] * bytes;
			if (kind == PORT_TEXEL_P8 || kind == PORT_TEXEL_ARGB4444)
				v[k] = port_wide_word(s, kind, p);
			else if (bytes == 4)
				memcpy(&v[k], p, sizeof(v[k]));
			else
				v[k] = bytes == 2 ? p[0] | ((uint32_t)p[1] << 8) : p[0];
		}
		four = _mm_setr_epi32((int)v[0], (int)v[1], (int)v[2], (int)v[3]);
		switch (kind)
		{
		case PORT_TEXEL_XRGB8888: four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u)); break;
		case PORT_TEXEL_Y8:
			four = _mm_or_si128(_mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1)),
				_mm_set1_epi32((int)0xff000000u));
			break;
		case PORT_TEXEL_AY8:
			four = _mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
			break;
		case PORT_TEXEL_A8: four = _mm_or_si128(_mm_slli_epi32(four, 24), _mm_set1_epi32(0xffffff)); break;
		case PORT_TEXEL_A8Y8:
			four = _mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, 1, 4, 4, 4, 5, 8, 8, 8, 9, 12, 12, 12, 13));
			break;
		default: break;
		}
		_mm_store_si128((__m128i *)(void *)t[lane], four);
	}
}

/* the texels eight pixels weigh, of a kept level (as
   PORT_W(blocks_beside)'s WORDS): columns X0 and the ones after them,
   rows Y0 and Y1, inside the level */
static inline __attribute__((always_inline)) void PORT_W(kept_beside)(struct port_kept_level const *k,
	__m256i x0, __m256i y0, __m256i y1, __m256 words[4])
{
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = k->texels;
	__m256i by = PORT_M(set1_epi32)((int)k->row);
	int row;
	/* (a row's number and a row's length fit 16 bits with their signs) */
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(add_epi32)(PORT_M(madd_epi16)(y0, by), x0));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(add_epi32)(PORT_M(madd_epi16)(y1, by), x0));
	__asm__ volatile("" : "+m"(from));
	for (row = 0; row < 2; row++)
	{
		int const *f = from[row];
#define PORT_WIDE_PAIRS(a, b) _mm_shuffle_ps(_mm_loadu_ps((float const *)(void const *)(texels + f[a])), \
	_mm_loadu_ps((float const *)(void const *)(texels + f[b] - 2)), _MM_SHUFFLE(3, 2, 1, 0))
		__m256 first = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(0, 1)), PORT_WIDE_PAIRS(4, 5), 1);
		__m256 second = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(2, 3)), PORT_WIDE_PAIRS(6, 7), 1);
#undef PORT_WIDE_PAIRS
		words[2 * row] = PORT_M(shuffle_ps)(first, second, 0x88);
		words[2 * row + 1] = PORT_M(shuffle_ps)(first, second, 0xdd);
	}
}

/* the same where the eight pixels all read one row (one Y0 and one Y1),
   within eight columns, as three in ten of a level's reads do: a row's
   eight texels in one load, put in the pixels' order by one step, in place
   of a load a pixel and row. (A load may start in a row's last texels: the
   level's memory goes on for 32 past the last row.) 0: another span */
static inline __attribute__((always_inline)) int PORT_W(kept_rows)(struct port_kept_level const *k,
	__m256i x0, __m256i y0, __m256i y1, __m256 words[4])
{
	int from = ((wide_ivec)x0)[0], to = ((wide_ivec)x0)[7];
	__m256i base, away, first, last;
	float const *above, *below;
	from = from < to ? from : to;
	base = PORT_M(sub_epi32)(x0, PORT_M(set1_epi32)(from));
	first = PORT_M(xor_si256)(y0, PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y0)));
	last = PORT_M(xor_si256)(y1, PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y1)));
	away = PORT_M(or_si256)(PORT_M(srli_epi32)(base, 3), PORT_M(or_si256)(first, last));
	if (!PORT_M(testz_si256)(away, away))
		return 0;
	above = (float const *)(void const *)(k->texels + (size_t)(DWORD)((wide_ivec)y0)[0] * k->row + from);
	below = (float const *)(void const *)(k->texels + (size_t)(DWORD)((wide_ivec)y1)[0] * k->row + from);
	words[0] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(above), base);
	words[1] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(above + 1), base);
	words[2] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(below), base);
	words[3] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(below + 1), base);
	return 1;
}

/* the texel each of eight pixels reads of it alone */
static inline __attribute__((always_inline)) __m256 PORT_W(kept_one)(struct port_kept_level const *k,
	__m256i x, __m256i y)
{
	int __attribute__((aligned(32))) f[8];
	uint32_t const *t = k->texels;
	PORT_M(store_si256)((__m256i *)(void *)f, PORT_M(add_epi32)(PORT_M(madd_epi16)(y, PORT_M(set1_epi32)((int)k->row)), x));
	__asm__ volatile("" : "+m"(f));
	return PORT_M(castsi256_ps)(PORT_M(inserti128_si256)(PORT_M(castsi128_si256)(_mm_setr_epi32((int)t[f[0]], (int)t[f[1]],
		(int)t[f[2]], (int)t[f[3]])), _mm_setr_epi32((int)t[f[4]], (int)t[f[5]], (int)t[f[6]], (int)t[f[7]]), 1));
}

/* eight texels at the places AT (counted in texels) of a swizzled level,
   as words: 32-bit ones, a palette's or a grey */
static inline __attribute__((always_inline)) __m256 PORT_W(texels_at)(struct port_sampler const *s,
	int kind, __m256i places)
{
	int __attribute__((aligned(32))) at[8];
	BYTE const *bits = s->bits;
	__m256i words;
	PORT_M(store_si256)((__m256i *)(void *)at, places);
	__asm__ volatile("" : "+m"(at));
#define PORT_WIDE_EACH(one) PORT_M(inserti128_si256)(PORT_M(castsi128_si256)(_mm_setr_epi32((int)one(0), (int)one(1), (int)one(2), \
	(int)one(3))), _mm_setr_epi32((int)one(4), (int)one(5), (int)one(6), (int)one(7)), 1)
#define PORT_WIDE_WORD_AT(lane) (((uint32_t const *)(void const *)bits)[at[lane]])
#define PORT_WIDE_INDEX_AT(lane) (s->palette[bits[at[lane]]])
#define PORT_WIDE_BYTE_AT(lane) (bits[at[lane]])
	switch (kind)
	{
	case PORT_TEXEL_P8: words = PORT_WIDE_EACH(PORT_WIDE_INDEX_AT); break;
	case PORT_TEXEL_Y8:
		words = PORT_M(or_si256)(PORT_M(shuffle_epi8)(PORT_WIDE_EACH(PORT_WIDE_BYTE_AT), PORT_M(broadcastsi128_si256)(
			_mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1))), PORT_M(set1_epi32)((int)0xff000000u));
		break;
	case PORT_TEXEL_XRGB8888: words = PORT_M(or_si256)(PORT_WIDE_EACH(PORT_WIDE_WORD_AT), PORT_M(set1_epi32)((int)0xff000000u)); break;
	default: words = PORT_WIDE_EACH(PORT_WIDE_WORD_AT); break;   /* PORT_TEXEL_ARGB8888 */
	}
#undef PORT_WIDE_EACH
#undef PORT_WIDE_WORD_AT
#undef PORT_WIDE_INDEX_AT
#undef PORT_WIDE_BYTE_AT
	return PORT_M(castsi256_ps)(words);
}

/* the readers for eight pixels */
#define PORT_WIDE_SWIZZLED_EIGHT(name, kind) \
	static void PORT_W(swizzled_##name)(PORT_WIDE_TAKES) \
	{ \
		if (how == 2 && __atomic_load_n(&levels[0]->kept, __ATOMIC_ACQUIRE) == port_kept_none) \
			PORT_W(fetch_swizzled)(levels[0], at, t, kind); \
		else \
			port_wide_swizzled_##name(levels, at, how, tiles, t, lanes); \
	}

PORT_WIDE_SWIZZLED_EIGHT(argb8888, PORT_TEXEL_ARGB8888)
PORT_WIDE_SWIZZLED_EIGHT(xrgb8888, PORT_TEXEL_XRGB8888)
PORT_WIDE_SWIZZLED_EIGHT(argb4444, PORT_TEXEL_ARGB4444)
PORT_WIDE_SWIZZLED_EIGHT(y8, PORT_TEXEL_Y8)
PORT_WIDE_SWIZZLED_EIGHT(ay8, PORT_TEXEL_AY8)
PORT_WIDE_SWIZZLED_EIGHT(a8, PORT_TEXEL_A8)
PORT_WIDE_SWIZZLED_EIGHT(a8y8, PORT_TEXEL_A8Y8)
PORT_WIDE_SWIZZLED_EIGHT(p8, PORT_TEXEL_P8)

static port_wide_fetch PORT_W(fetch_of)(int read, int kind)
{
	if (read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888: return PORT_W(swizzled_argb8888);
	case PORT_TEXEL_XRGB8888: return PORT_W(swizzled_xrgb8888);
	case PORT_TEXEL_ARGB4444: return PORT_W(swizzled_argb4444);
	case PORT_TEXEL_Y8: return PORT_W(swizzled_y8);
	case PORT_TEXEL_AY8: return PORT_W(swizzled_ay8);
	case PORT_TEXEL_A8: return PORT_W(swizzled_a8);
	case PORT_TEXEL_A8Y8: return PORT_W(swizzled_a8y8);
	case PORT_TEXEL_P8: return PORT_W(swizzled_p8);
	default: return NULL;
	}
}

/* the texels of a span whose lanes read one row of the level (two where
   they weigh four texels), at most eight columns apart, from a level that
   is rows of 32-bit texels: a full-screen pass reading another target, or
   one as large or larger. Each corner's eight texels are one load and one
   shuffle; no lane takes its own four, so none are turned to a corner a
   vector after. The eight words loaded lie in the row (its last eight
   where the lanes end there). 0: the span is none of these */
static inline __attribute__((always_inline)) int PORT_W(beside)(struct port_plan_level const *l,
	__m256i x0, __m256i x1, __m256i y0, __m256i y1, int point, int kind, wide_vec words[4])
{
	__m256i base, away, base1, all = PORT_M(set1_epi32)(kind == 2 ? (int)0xff000000u : 0);
	int last = l->wide_b[0] - 7, from = ((wide_ivec)x0)[0], to = ((wide_ivec)x0)[7], from1 = 0;
	BYTE const *row = l->s.bits + (DWORD)((wide_ivec)y0)[0] * l->s.pitch, *below = row;
	if (last < 0)
		return 0;
	from = from < to ? from : to;
	from = from < last ? from : last;
	base = PORT_M(set1_epi32)(from);
	away = PORT_M(or_si256)(PORT_M(srli_epi32)(PORT_M(sub_epi32)(x0, base), 3), PORT_M(xor_si256)(y0,
		PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y0))));
	if (!point)
	{
		from1 = ((wide_ivec)x1)[0];
		to = ((wide_ivec)x1)[7];
		from1 = from1 < to ? from1 : to;
		from1 = from1 < last ? from1 : last;
		base1 = PORT_M(set1_epi32)(from1);
		away = PORT_M(or_si256)(away, PORT_M(or_si256)(PORT_M(srli_epi32)(PORT_M(sub_epi32)(x1, base1), 3), PORT_M(xor_si256)(y1,
			PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y1)))));
		below = l->s.bits + (DWORD)((wide_ivec)y1)[0] * l->s.pitch;
		x1 = PORT_M(sub_epi32)(x1, base1);
	}
	if (!PORT_M(testz_si256)(away, away))
		return 0;
	x0 = PORT_M(sub_epi32)(x0, base);
#define PORT_WIDE_BESIDE(line, first, which) ((wide_vec)PORT_M(or_si256)(all, PORT_M(permutevar8x32_epi32)( \
	PORT_M(loadu_si256)((__m256i const *)(void const *)((line) + (size_t)(first) * 4)), which)))
	words[0] = PORT_WIDE_BESIDE(row, from, x0);
	if (!point)
	{
		words[1] = PORT_WIDE_BESIDE(row, from1, x1);
		words[2] = PORT_WIDE_BESIDE(below, from, x0);
		words[3] = PORT_WIDE_BESIDE(below, from1, x1);
	}
#undef PORT_WIDE_BESIDE
	return 1;
}
#endif

/* the lanes' reads of their levels at U, V (fractions of the size, or
   texels), weighed (LINEAR: a mask of the lanes that weigh four texels;
   the others read the nearest), into four parts a lane each. VOLUME: a
   volume's, at U, V and W, eight texels in two slices. The lanes read by
   themselves (a bit each) */
PORT_W_INLINE int PORT_W(level)(struct port_plan_texture const *t, struct port_plan_level const *const levels[],
	wide_vec u, wide_vec v, wide_vec w, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4],
	int volume)
{
	struct port_plan_level const *l = levels[0];
	/* (PORT_W(floor) is right far past the 2^23 from which every float is
	   whole) */
	wide_vec a, b, d = port_w_splat(0.0f), fu, fv, fw = d,
		most = port_w_splat(volume || (t->edges & 4) ? 8388608.0f : PORT_WIDE_LANES == 8 ? __builtin_inff() : 2147483648.0f);
	wide_ivec i, j, k = { 0 }, inside, last_x, last_y, last_z = { 0 };
	struct port_wide_places at;
	uint32_t __attribute__((aligned(32))) texels[2 * PORT_WIDE_MOST_LANES][4];
	int odd, out_of, part, lane, same, past = 0, weighs_any = linear_bits;
	unsigned long long border = 0;
	wide_ivec left[8];   /* (a volume's second slice's in the last four) */
	wide_vec words[4];
	size_t differ = 0;
	for (lane = 1; lane < PORT_WIDE_LANES; lane++)
		differ |= (size_t)levels[lane] ^ (size_t)l;
	same = !differ;
	wide_ivec wrap_u, wrap_v, wrap_w = { 0 };
	if (same)
	{
		u *= port_w_splat(l->wide_a[0]);
		v *= port_w_splat(l->wide_a[1]);
		wrap_u = port_w_splati(l->wrap_u);
		wrap_v = port_w_splati(l->wrap_v);
		last_x = port_w_splati(l->wide_b[0]);
		last_y = port_w_splati(l->wide_b[1]);
		if (volume)
		{
			w *= port_w_splat(l->wide_c[0]);
			last_z = port_w_splati(l->wide_b[2]);
			wrap_w = port_w_splati(l->wide_b[3]);
		}
	}
	else
	{
		wide_vec n[4];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_a), n);
		u *= n[0];
		v *= n[1];
		wrap_u = (wide_ivec)n[2];
		wrap_v = (wide_ivec)n[3];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_b), n);
		last_x = (wide_ivec)n[0];
		last_y = (wide_ivec)n[1];
		if (volume)
		{
			last_z = (wide_ivec)n[2];
			wrap_w = (wide_ivec)n[3];
			PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_c), n);
			w *= n[0];
		}
	}
	fu = u;
	fv = v;
	fw = w;
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		fu = u - half;
		fv = v - half;
		if (volume)
			fw = w - half;
	}
	/* a lane MOST or further from 0, or not a number, is read by itself,
	   below */
	inside = ((wide_vec)((wide_ivec)fu & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)fv & 0x7fffffff) < most);
	if (volume)
		inside &= (wide_vec)((wide_ivec)fw & 0x7fffffff) < most;
	odd = port_w_bits(inside) ^ PORT_W_ALL;
	/* a wrapped level whose size is a power of two: the low bits */
	i = PORT_W(floor)(fu, &a) & wrap_u;
	j = PORT_W(floor)(fv, &b) & wrap_v;
	if (volume)
		k = PORT_W(floor)(fw, &d) & wrap_w;
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
		if (volume)
			d = (wide_vec)((wide_ivec)d & linear);
	}
	/* every lane on its first texel's centre, as a pass that copies pixel for
	   pixel: that texel alone is read (a lane read by itself, below, still
	   weighs its four). Asked for 32-bit texels in rows alone, as such a
	   pass reads: the others' meshes would pay for it */
	if (!volume && t->rows_words && weighs_any && PORT_W(none)((wide_vec)((wide_ivec)a | (wide_ivec)b)))
		weighs_any = 0;
	if (__builtin_expect(!t->edges, 1))
	{
		/* wrapped above, or held at the level's edges (a lane read by
		   itself anywhere inside) */
		*(wide_ivec *)at.x0 = PORT_W(hold)(i, last_x);
		*(wide_ivec *)at.y0 = PORT_W(hold)(j, last_y);
		*(wide_ivec *)at.x1 = PORT_W(hold)((i + 1) & wrap_u, last_x);
		*(wide_ivec *)at.y1 = PORT_W(hold)((j + 1) & wrap_v, last_y);
		if (volume)
		{
			*(wide_ivec *)at.z0 = PORT_W(hold)(k, last_z);
			*(wide_ivec *)at.z1 = PORT_W(hold)((k + 1) & wrap_w, last_z);
		}
	}
	else if (!(t->edges & 4))
	{
		/* the border along any side: the places held inside as above, and
		   the texels it leaves out as masks (LEFT); a span with every
		   texel left out reads none: the border's own parts, which weighed
		   with each other are themselves */
		wide_ivec on_u = port_w_splati(-(t->edges & 1)), on_v = port_w_splati(-(t->edges >> 1 & 1)), x[2], y[2], all;
		for (part = 0; part < 2; part++)
		{
			wide_ivec to_x = (i + part) & wrap_u, to_y = (j + part) & wrap_v;
			x[part] = PORT_W(hold)(to_x, last_x);
			y[part] = PORT_W(hold)(to_y, last_y);
			*(wide_ivec *)(part ? at.x1 : at.x0) = x[part];
			*(wide_ivec *)(part ? at.y1 : at.y0) = y[part];
			x[part] = (x[part] != to_x) & on_u;
			y[part] = (y[part] != to_y) & on_v;
		}
		left[0] = x[0] | y[0];
		left[1] = x[1] | y[0];
		left[2] = x[0] | y[1];
		left[3] = x[1] | y[1];
		all = left[0] & left[1] & left[2] & left[3];
		past = port_w_bits(left[0] | left[1] | left[2] | left[3]);
		if (volume)
		{
			wide_ivec on_w = port_w_splati(-(t->edges >> 3)), next = (k + 1) & wrap_w, z0 = PORT_W(hold)(k, last_z);
			wide_ivec z1 = PORT_W(hold)(next, last_z);
			*(wide_ivec *)at.z0 = z0;
			*(wide_ivec *)at.z1 = z1;
			z0 = (z0 != k) & on_w;
			z1 = (z1 != next) & on_w;
			for (part = 0; part < 4; part++)
			{
				left[4 + part] = left[part] | z1;
				left[part] |= z0;
			}
			all |= z0 & z1;
			past |= port_w_bits(z0 | z1);
		}
		if (past && (port_w_bits(weighs_any ? all : left[0]) | odd) == PORT_W_ALL)
		{
			wide_ivec word = port_w_splati((int)l->s.border);
			for (part = 0; part < 4; part++)
				out[part] = PORT_W(part)(PORT_W(byte_of)(word, part));
			goto alone;
		}
	}
	else
	{
		*(wide_ivec *)at.x0 = i;
		*(wide_ivec *)at.y0 = j;
		*(wide_ivec *)at.x1 = i + 1;
		*(wide_ivec *)at.y1 = j + 1;
		/* the texels inside the level; a lane at its edge takes each
		   coordinate through the address mode */
		inside = (i > -1) & (j > -1) & (i < last_x) & (j < last_y);
		if (volume)
		{
			*(wide_ivec *)at.z0 = k;
			*(wide_ivec *)at.z1 = k + 1;
			inside &= (k > -1) & (k < last_z);
		}
		out_of = port_w_bits(inside) ^ PORT_W_ALL;
		if (out_of | odd)
			border = port_wide_edges(levels, &at, (unsigned)(out_of | odd), (unsigned)odd, volume);
	}
#if PORT_WIDE_LANES == 8
	if (!volume && same && t->rows_words && PORT_W(beside)(l, *(__m256i const *)(void const *)at.x0,
			*(__m256i const *)(void const *)at.x1, *(__m256i const *)(void const *)at.y0, *(__m256i const *)(void const *)at.y1,
			!weighs_any, t->rows_words, words))
		goto read;
#endif
	if (volume)
		t->fetch_volume(t, levels, &at, !linear_bits, texels, PORT_WIDE_LANES);
	else
		t->fetch(levels, &at, !weighs_any | same << 1, port_wide_tiles[band][stage], texels, PORT_WIDE_LANES);
	if (__builtin_expect(border != 0, 0))
		for (lane = 0; lane < 8 * PORT_WIDE_LANES; lane++)
			if ((border >> lane) & 1)
				texels[(lane >> 3) + (lane & 4 ? PORT_WIDE_MOST_LANES : 0)][lane & 3] = levels[lane >> 3]->s.border;
	PORT_W(turn_texels)((uint32_t const (*)[4])texels, words);
#if PORT_WIDE_LANES == 8
read:
#endif
	if (past)
		for (part = 0; part < 4; part++)
			words[part] = (wide_vec)(((wide_ivec)words[part] & ~left[part]) | (port_w_splati((int)l->s.border) & left[part]));
	if (!weighs_any)
	{
		wide_ivec word = (wide_ivec)words[0];
		for (part = 0; part < 4; part++)
			out[part] = PORT_W(part)(PORT_W(byte_of)(word, part));
	}
	else
	{
		PORT_W(weigh)(t, (wide_vec const *)words, a, b, out);
		if (volume)
		{
			wide_vec next[4];
			PORT_W(turn_texels)((uint32_t const (*)[4])texels + PORT_WIDE_MOST_LANES, words);
			if (past)
				for (part = 0; part < 4; part++)
					words[part] = (wide_vec)(((wide_ivec)words[part] & ~left[4 + part]) |
						(port_w_splati((int)l->s.border) & left[4 + part]));
			PORT_W(weigh)(t, (wide_vec const *)words, a, b, next);
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					out[part] = out[part] + (next[part] - out[part]) * d;
			for (part = 1; part < t->grey; part++)
				out[part] = out[0];
		}
	}
alone:
	if (__builtin_expect(odd, 0))
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				struct port_plan_level const *own = levels[lane];
				float got[4];
				int weighs = (linear_bits >> lane) & 1;
				if (volume)
					port_sample3(&own->s, u[lane], v[lane], w[lane], weighs, got);
				else
				{
					port_vec read = (weighs ? own->bilinear : own->point)(own, u[lane], v[lane], &port_plan_bands[band],
						stage);
					memcpy(got, &read, sizeof(got));
				}
				for (part = 0; part < 4; part++)
					out[part][lane] = got[part];
			}
	return odd;
}

/* port_plan_sample_levels' (and port_sample_volume's) for the span: each
   lane's levels (BASE: a flat texture's, or its face's), at its level of
   detail; LIVE the lanes whose reads count */
PORT_W_INLINE int PORT_W(sample_of)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *s, struct port_plan_level const *const base[], wide_vec u, wide_vec v, wide_vec w,
	wide_vec lod, int live, unsigned band, DWORD stage, wide_vec out[4], int volume)
{
	wide_ivec minified = lod > port_w_splat(0.0f), all = port_w_splati(-1), first, last, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR;
	int min = s->min_filter == D3DTEXF_LINEAR, linear_bits, weighed, part, lane, odd;
	struct port_plan_level const *levels[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) at[PORT_WIDE_LANES];
	wide_vec rest;
	if (!bits)
		return PORT_W(level)(t, base, u, v, w, mag ? all : all ^ all, mag ? PORT_W_ALL : 0, band, stage, out, volume);
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	first = port_w_whole(lod);
	rest = lod - port_w_float(first);
	last = port_w_splati(s->mip_levels - 1);
	/* past the last level, the last; no second level from the last one */
	rest = s->mip_filter == D3DTEXF_LINEAR ? (wide_vec)((wide_ivec)rest & (first < last)) : port_w_splat(0.0f);
	first = (first & (first < last)) | (last & ~(first < last));
	*(wide_ivec *)at = first;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		levels[lane] = base[lane] + at[lane];
	odd = PORT_W(level)(t, levels, u, v, w, linear, linear_bits, band, stage, out, volume);
	weighed = port_w_bits(rest > port_w_splat(0.0f));
	if (weighed)
	{
		wide_vec next[4];
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			levels[lane] += (weighed >> lane) & 1;
		odd |= PORT_W(level)(t, levels, u, v, w, linear, linear_bits, band, stage, next, volume);
		for (part = 0; part < 4; part++)
			if ((t->held >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
	return odd;
}

static __attribute__((noinline)) int PORT_W(sample)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *const base[],
	wide_vec const place[3], wide_vec const *lod, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return PORT_W(sample_of)(state, t, s, base, place[0], place[1], place[1], *lod, live, band, stage, out, 0);
}

static __attribute__((noinline)) int PORT_W(sample_volume)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *const base[],
	wide_vec const place[3], wide_vec const *lod, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	state->counts->volume_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return PORT_W(sample_of)(state, t, s, base, place[0], place[1], place[2], *lod, live, band, stage, out, 1);
}

#if PORT_WIDE_LANES == 8
/* ---- a flat stage's eight pixels from one level ----

   Most spans read one level in every lane (the next one too where they
   weigh two), from compressed blocks or a palette's indices. PORT_W(level)
   takes any lanes: each lane's level by its address, the four texels of
   each lane together, then turned to a corner a vector. PORT_W(flat)
   takes such a span alone: the level's numbers once, its corners straight
   from the tile's rows (PORT_W(blocks_beside)) or from the indices, and
   the same weighing. It answers 0 before it has counted anything where a
   lane is not so (levels that differ, a border, a side below four texels,
   a coordinate that is no number), and the span goes the other way. A lane
   that does not weigh a second level is read from it all the same, and
   weighs it with 0: its first level's part, whatever the second's. */

/* a byte N's value, N / 255, 2^24 times as large: N three times over is N *
   (2^24 - 1) / 255, a whole number a float holds, and that plus its own
   2^24th part, rounded once, is N / 255 rounded, 2^24 times over
   (port_wide_begin tries all 256). PORT_W(weigh)'s steps on such numbers
   round as on the values themselves, so the scale comes off at the end,
   once a part and not once a texel (PORT_W(flat)) */
static inline __attribute__((always_inline)) void PORT_W(weigh_large)(struct port_plan_texture const *t,
	wide_vec const words[4], wide_vec a, wide_vec b, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4], top, bottom;
		__m256i thrice;
		if (!((t->own >> part) & 1))
			continue;
		thrice = PORT_M(broadcastsi128_si256)(_mm_load_si128(&port_wide_thrice[part]));
		for (k = 0; k < 4; k++)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[k], thrice));
			c[k] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
		top = c[0] + (c[1] - c[0]) * a;
		bottom = c[2] + (c[3] - c[2]) * a;
		out[part] = top + (bottom - top) * b;
	}
}

/* one level's part of it: the parts at U, V into OUT, 2^24 times as large;
   0: the other way */
static inline __attribute__((always_inline)) int PORT_W(flat_level)(struct port_plan_texture const *t,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage,
	wide_vec out[4], int flat)
{
	/* any number: past 2^23 a coordinate is whole, so its weight is 0, and
	   one no 32-bit whole number holds gives the lowest, as
	   port_texel_whole's (the figures' fog in the menus reads its texture's
	   last row at 10 million texels and more) */
	wide_vec a, b, most = port_w_splat(__builtin_inff()), words[4];
	wide_ivec x0, y0, x1, y1, held;
	struct port_kept_level const *kept;
	int part;
	u *= port_w_splat(l->wide_a[0]);
	v *= port_w_splat(l->wide_a[1]);
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		u -= half;
		v -= half;
	}
	if (port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) !=
			PORT_W_ALL || (flat == 1 && ((l->wrap_u & l->wrap_v) & 3) != 3))
		return 0;
	x0 = PORT_W(floor)(u, &a);
	y0 = PORT_W(floor)(v, &b);
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
	}
	/* counted on where the level wraps; else held at its edges, where a
	   pixel's two columns may be one: its weight along the row is 0 */
	x1 = x0 + 1;
	y1 = y0 + 1;
	if (l->wrap_u == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[0]);
		x0 = PORT_W(hold)(x0, held);
		x1 = PORT_W(hold)(x1, held);
		a = (wide_vec)((wide_ivec)a & (x0 != x1));
	}
	if (l->wrap_v == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[1]);
		y0 = PORT_W(hold)(y0, held);
		y1 = PORT_W(hold)(y1, held);
	}
	if (flat == 3)
	{
		x0 &= port_w_splati(l->wrap_u);
		x1 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		/* (every lane on its first texel's centre, as a pass that copies
		   pixel for pixel: that texel alone) */
		if (linear_bits && PORT_W(none)((wide_vec)((wide_ivec)a | (wide_ivec)b)))
			linear_bits = 0;
		if (!PORT_W(beside)(l, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1, !linear_bits, t->rows_words, words))
			return 0;
		if (!linear_bits)
			goto one;
	}
	else if ((kept = __atomic_load_n(&l->kept, __ATOMIC_ACQUIRE)) != port_kept_none && (kept || (kept = port_kept_of(l)) != NULL) &&
		kept != port_kept_none)
	{
		/* the level's texels kept in rows */
		x0 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		if (!linear_bits)
		{
			words[0] = (wide_vec)PORT_W(kept_one)(kept, (__m256i)x0, (__m256i)y0);
			goto one;
		}
		if (!PORT_W(kept_rows)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words))
			PORT_W(kept_beside)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words);
	}
	else if (flat == 2)
	{
		__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), across, down, next;
		__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
		int kind = l->s.kind;
		across = PORT_W(spread_places)((__m256i)(x0 & port_w_splati(l->wrap_u)), mask, common, 0);
		down = PORT_W(spread_places)((__m256i)(y0 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[0] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		if (!linear_bits)
			goto one;
		next = PORT_W(spread_places)((__m256i)(x1 & port_w_splati(l->wrap_u)), mask, common, 0);
		words[1] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
		down = PORT_W(spread_places)((__m256i)(y1 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[2] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		words[3] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
	}
	else if (!PORT_W(blocks_beside)(l, l->s.kind, port_wide_tiles[band][stage] + (l->slots >> 2), (__m256i)x0, (__m256i)x1,
			(__m256i)y0, (__m256i)y1, (__m256 *)words))
		return 0;
	PORT_W(weigh_large)(t, (wide_vec const *)words, a, b, out);
	return 1;
one:
	/* one texel a lane */
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[0], PORT_M(broadcastsi128_si256)(
				_mm_load_si128(&port_wide_thrice[part]))));
			out[part] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
	return 1;
}

/* PORT_W(flat_level) out of line, for the rarer spans */
static __attribute__((noinline)) int PORT_W(flat_any)(struct port_plan_texture const *t, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	return flat == 1 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 1) :
		flat == 2 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 2) :
		PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 3);
}

/* the parts' scale taken off, and the parts that are copies or 1 */
static inline __attribute__((always_inline)) void PORT_W(flat_end)(struct port_plan_texture const *t, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] *= port_w_splat(PORT_WIDE_SMALL);
	for (part = 1; part < t->grey; part++)
		out[part] = out[0];
	if (t->alpha_one)
		out[3] = port_w_splat(1.0f);
}

/* a span whose lanes lie on two levels, one after the other (FIRST: each
   lane's): both read in every lane, and the one after them where a lane on
   the second weighs it, and each lane takes its own two. WEIGHED: the live
   lanes that weigh a second level. 0 where the lanes are further apart, or
   a level's read does not answer */
static __attribute__((noinline)) int PORT_W(flat_two)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear,
	int linear_bits, wide_ivec first, wide_vec rest, int weighed, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec read[3][4];
	wide_ivec further;
	int part, low = first[0] < first[7] ? first[0] : first[7], any;
	further = first - port_w_splati(low);
	if (port_w_bits((further & ~port_w_splati(1)) != port_w_splati(0)))
		return 0;
	further = further != port_w_splati(0);
	/* (a lane on the last level weighs no other: its REST is 0
	   there, so the third level is one the texture has) */
	any = port_w_bits((wide_vec)(further & (rest > port_w_splat(0.0f))));
	l += low;
	if (!PORT_W(flat_any)(t, l, u, v, linear, linear_bits, band, stage, read[0], flat) ||
		!PORT_W(flat_any)(t, l + 1, u, v, linear, linear_bits, band, stage, read[1], flat) ||
		(any && !PORT_W(flat_any)(t, l + 2, u, v, linear, linear_bits, band, stage, read[2], flat)))
		return 0;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			wide_vec from = port_w_select(further, read[1][part], read[0][part]);
			wide_vec to = any ? port_w_select(further, read[2][part], read[1][part]) : read[1][part];
			out[part] = from + (to - from) * rest;
		}
	state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	PORT_W(flat_end)(t, out);
	return 1;
}

/* PORT_W(sample_of) for a flat stage; FLAT: the stage's kind of read (t->flat) */
static inline __attribute__((always_inline)) int PORT_W(flat_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec lod = *level, rest, next[4];
	wide_ivec minified = lod > port_w_splat(0.0f), all = port_w_splati(-1), first, last, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits, weighed, part;
	if (!bits)
	{
		if (!PORT_W(flat_level)(t, l, u, v, mag ? all : all ^ all, mag ? PORT_W_ALL : 0, band, stage, out, flat))
			return 0;
		goto scale;
	}
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	first = port_w_whole(lod);
	rest = lod - port_w_float(first);
	last = port_w_splati(s->mip_levels - 1);
	rest = s->mip_filter == D3DTEXF_LINEAR ? (wide_vec)((wide_ivec)rest & (first < last)) : port_w_splat(0.0f);
	first = (wide_ivec)PORT_M(min_epi32)((__m256i)first, (__m256i)last);
	weighed = port_w_bits(rest > port_w_splat(0.0f));
	if (__builtin_expect(port_w_bits(first != port_w_splati(first[0])) != 0, 0))
		return PORT_W(flat_two)(state, t, l, u, v, linear, linear_bits, first, rest, weighed & live, band, stage, out, flat);
	l += first[0];
	if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, flat))
		return 0;
	if (weighed)
	{
		if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
			return 0;
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
scale:
	PORT_W(flat_end)(t, out);
	return 1;
}

/* a function a kind: compressed blocks, a swizzled level's texels, rows */
#define PORT_WIDE_FLAT(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec const *level, \
		int live, unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_of)(state, t, s, l, u, v, level, live, band, stage, out, flat); \
	}
PORT_WIDE_FLAT(PORT_W(flat_blocks), 1)
PORT_WIDE_FLAT(PORT_W(flat_swizzled), 2)
PORT_WIDE_FLAT(PORT_W(flat_rows), 3)
#undef PORT_WIDE_FLAT

static inline __attribute__((always_inline)) int PORT_W(flat)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_blocks) : t->flat == 2 ? PORT_W(flat_swizzled) : PORT_W(flat_rows))(state, t,
		s, l, u, v, level, live, band, stage, out);
}

/* PORT_W(spread) for a flat stage whose lanes read one level (and weigh the
   next one): the level is the same in every read of a pixel, so it is
   worked out once, and the reads' sums are kept 2^24 times as large, as
   PORT_W(flat_level) gives them (a power of two, so each step rounds as
   on the values themselves), and made the values once. 0, with nothing
   counted, where a lane's level is another or a read does not answer: the
   span goes a read at a time */
static inline __attribute__((always_inline)) int PORT_W(flat_spread_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	struct port_plan_level const *l = t->level;
	wide_vec const none = port_w_splat(0.0f);
	wide_vec lod = *level, rest = none, read[4], next[4], first[4], sum[4], over;
	wide_ivec count = (wide_ivec)how[0], all = port_w_splati(-1), minified = lod > none, on = all, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0), weighed = 0, part, i;
	unsigned long counted = 0;
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	if (bits)
	{
		wide_ivec low, last = port_w_splati(s->mip_levels - 1);
		lod = (wide_vec)((wide_ivec)lod & minified);
		low = port_w_whole(lod);
		if (s->mip_filter == D3DTEXF_LINEAR)
			rest = (wide_vec)((wide_ivec)(lod - port_w_float(low)) & (low < last));
		low = (wide_ivec)PORT_M(min_epi32)((__m256i)low, (__m256i)last);
		if (port_w_bits(low != port_w_splati(low[0])))
			return 0;
		weighed = port_w_bits(rest > none);
		l += low[0];
	}
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec along, u, v;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		u = place[0] + how[1] * along;
		v = place[1] + how[2] * along;
		if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, read, flat))
			return 0;
		if (weighed)
		{
			if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
				return 0;
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					read[part] = read[part] + (next[part] - read[part]) * rest;
			counted += (unsigned long)__builtin_popcount((unsigned)(weighed & live & port_w_bits(on)));
		}
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
			{
				if (i)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - first[part]));
				else
				{
					first[part] = read[part];
					sum[part] = none;
				}
			}
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] = first[part] + sum[part] * over;
	state->counts->mip_weighed += counted;
	PORT_W(flat_end)(t, out);
	return 1;
}

#define PORT_WIDE_SPREAD(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, wide_vec const place[2], wide_vec const *level, wide_vec const how[3], int live, \
		unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_spread_of)(state, t, s, place, level, how, live, band, stage, out, flat); \
	}
PORT_WIDE_SPREAD(PORT_W(flat_spread_blocks), 1)
PORT_WIDE_SPREAD(PORT_W(flat_spread_swizzled), 2)
PORT_WIDE_SPREAD(PORT_W(flat_spread_rows), 3)
#undef PORT_WIDE_SPREAD

static inline __attribute__((always_inline)) int PORT_W(flat_spread)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_spread_blocks) : t->flat == 2 ? PORT_W(flat_spread_swizzled) : PORT_W(flat_spread_rows))(state,
		t, s, place, level, how, live, band, stage, out);
}
#endif

/* graphics_lod.h's cube map steps at this width */
#undef LOD_T
#undef LOD_B
#undef LOD_FN
#undef LOD_CONST
#undef LOD_OVER
#undef LOD_ABS
#undef LOD_SEL
#define LOD_T wide_vec
#define LOD_B wide_ivec
#define LOD_FN(name) PORT_W(lod_##name)
#define LOD_CONST(x) port_w_splat(x)
#define LOD_OVER(a) (port_w_splat(1.0f) / (a))
#define LOD_ABS(a) ((wide_vec)((wide_ivec)(a) & 0x7fffffff))
#define LOD_SEL(condition, a, b) port_w_select((condition), (a), (b))
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* port_vlog2 */
PORT_W_INLINE wide_vec PORT_W(log2)(wide_vec x)
{
	wide_ivec bits = (wide_ivec)x;
	wide_vec exponent = port_w_float((port_w_down(bits, 23) & 0xff) - 127), x1, p;
	x1 = (wide_vec)((bits & 0x7fffff) | 0x3f800000) - port_w_splat(1.0f);
	p = port_w_splat(PORT_LOG2_P6);
	p = p * x1 + port_w_splat(PORT_LOG2_P5);
	p = p * x1 + port_w_splat(PORT_LOG2_P4);
	p = p * x1 + port_w_splat(PORT_LOG2_P3);
	p = p * x1 + port_w_splat(PORT_LOG2_P2);
	p = p * x1 + port_w_splat(PORT_LOG2_P1);
	p = p * x1 + port_w_splat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* port_stage_vlod (level 0, 0.0, for a lane that is not minified) */
PORT_W_INLINE wide_vec PORT_W(stage_lod)(wide_vec rho, wide_vec half, float const numbers[8])
{
	wide_vec zero = port_w_splat(0.0f), quarter = port_w_splat(0.25f), exact = half + port_w_splat(numbers[2]);
	wide_vec last, largest, x, whole, nearest;
	wide_ivec minified, small;
	if (numbers[6] > 0.5f)
		minified = port_w_splati(-1);
	else if (numbers[2] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_w_splat(1.0f);
	if (!(numbers[5] > 0.5f))
		return (wide_vec)(minified & (wide_ivec)quarter);
	last = port_w_splat(numbers[3]);
	largest = port_w_splat(numbers[4]);
	exact = port_w_select(exact < last, exact, last);
	exact = port_w_select(exact < largest, largest, exact);
	if (numbers[7] > 0.5f)
		return (wide_vec)(minified & (wide_ivec)exact);
	x = exact + port_w_splat(0.5f);
	small = (x < port_w_splat(8388608.0f)) & (x > port_w_splat(-8388608.0f));
	whole = port_w_float(port_w_whole((wide_vec)(small & (wide_ivec)x)));
	nearest = port_w_select(small, whole, x);
	return (wide_vec)(minified & (wide_ivec)port_w_select(nearest >= port_w_splat(1.0f), nearest, quarter));
}

/* the span's levels of detail (port_plan_span_levels' steps, the cube map
   stages' coordinates a coordinate a vector too): each stage's level into
   LODS; 0 when a number they come from is not one (the span then goes
   pixel by pixel, as port_pixel_plan_span_lods does) */
static __attribute__((noinline)) int PORT_W(lods)(struct port_pixel_plan const *plan, struct port_lod_planes const *planes,
	int const *columns, int const *rows, wide_vec lods[PORT_TEXTURE_STAGES])
{
	DWORD stage, cubes = plan->cube_lods & planes->needs & ~(planes->needs >> PORT_LOD_NEAR_CUBES);
	wide_ivec odd = { 0 };
	wide_vec across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	wide_vec vd = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	wide_vec vq1 = port_w_splat(planes->q[1]), vq2 = port_w_splat(planes->q[2]);
	wide_vec vw = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + vq1 * across) + vq2 * vd);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float const *n = plan->textures[stage].numbers;
		wide_vec rho, half;
		int k, c;
		if (((planes->stages | cubes) & (1u << stage)) && plan->textures[stage].any_level)
		{
			/* (a cube map's too, which is worked out only to be counted:
			   port_level_free) */
			lods[stage] = port_w_splat(0.0f);
			continue;
		}
		if (planes->stages & (1u << stage))
		{
			wide_vec change[2][2], ux, vx, uy, vy, a, b;
			int like = plan->textures[stage].like - 1;
			if (like >= 0 && (planes->stages & (1u << like)) &&
				memcmp(planes->p[like], planes->p[stage], 2 * sizeof(planes->p[stage][0])) == 0)
			{
				lods[stage] = lods[like];
				if (plan->textures[stage].most > 1)
					for (k = 0; k < 3; k++)
						lods[PORT_PIXEL_SPREAD(stage) + k] = lods[PORT_PIXEL_SPREAD(like) + k];
				continue;
			}
			for (k = 0; k < 2; k++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][k][1]), p2 = port_w_splat(planes->p[stage][k][2]);
				wide_vec t = ((port_w_splat(planes->p[stage][k][0]) + p1 * across) + p2 * vd) * vw;
				change[k][0] = (p1 - t * vq1) * vw;
				change[k][1] = (p2 - t * vq2) * vw;
			}
			ux = change[0][0] * port_w_splat(n[0]);
			vx = change[1][0] * port_w_splat(n[1]);
			uy = change[0][1] * port_w_splat(n[0]);
			vy = change[1][1] * port_w_splat(n[1]);
			a = ux * ux + vx * vx;
			b = uy * uy + vy * vy;
			rho = port_w_select(a > b, a, b);
			if (plan->textures[stage].most > 1)
			{
				/* port_spread_of's steps: the count, the step, and the level
				   by the shorter side */
				int most = (int)plan->textures[stage].most;
				wide_vec shorter = port_w_select(a > b, b, a), least = rho * port_w_splat(1.0f / (float)(most * most));
				wide_ivec count = port_w_splati(1), far = rho > port_w_splat(1.0f), many;
				odd |= rho != rho;
				for (k = 1; k < most; k++)
					count -= far & (rho > port_w_splat((float)(k * k)) * shorter);
				many = count > port_w_splati(1);
				lods[PORT_PIXEL_SPREAD(stage)] = (wide_vec)count;
				for (k = 0; k < 2; k++)
					lods[PORT_PIXEL_SPREAD(stage) + 1 + k] = (wide_vec)(many &
						(wide_ivec)port_w_select(a > b, change[k][0], change[k][1]));
				rho = port_w_select(shorter > least, shorter, least);
			}
		}
		else if (cubes & (1u << stage))
		{
			wide_vec d[3][3];
			for (c = 0; c < 3; c++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][c][1]), p2 = port_w_splat(planes->p[stage][c][2]);
				d[0][c] = ((port_w_splat(planes->p[stage][c][0]) + p1 * across) + p2 * vd) * vw;
				d[1][c] = (p1 - d[0][c] * vq1) * vw;
				d[2][c] = (p2 - d[0][c] * vq2) * vw;
				odd |= (d[0][c] != d[0][c]) | (d[1][c] != d[1][c]) | (d[2][c] != d[2][c]);
			}
			rho = PORT_W(lod_cube_rho)((wide_vec const (*)[3])d, port_w_splat(n[0]), port_w_splat(n[1]));
		}
		else
			continue;
		odd |= rho != rho;
		if (n[2] == 0.0f && !(n[6] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f)))
		{
			/* no lane minified (stage_lod's test without a bias): level 0 in
			   each, whatever the logarithm */
			lods[stage] = port_w_splat(0.0f);
			continue;
		}
		if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
			half = port_w_splat(0.5f) * PORT_W(log2)(rho);
		else
			half = port_w_splat(0.0f);
		lods[stage] = PORT_W(stage_lod)(rho, half, n);
	}
	return !port_w_bits(odd);
}

/* a cube map's texels at the lanes' DIRECTIONs: the place on the face,
   then the face's levels at LOD (port_plan_cube's steps and count) */
PORT_W_INLINE int PORT_W(cube)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *sampler, wide_vec const direction[3], wide_vec const *lod, int live, unsigned band,
	DWORD stage, wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) face[PORT_WIDE_LANES];
	wide_vec index, place[3];
	wide_ivec valid;
	int counted, part, lane, odd;
	PORT_W(lod_cube_place)(direction, &index, &place[0], &place[1], &valid);
	*(wide_ivec *)face = port_w_whole(index);
	counted = live & port_w_bits(valid);
#if PORT_WIDE_LANES == 8
	/* one face in every lane */
	if (t->flat && port_w_bits(*(wide_ivec *)face == port_w_splati(face[0])) == PORT_W_ALL &&
		PORT_W(flat)(state, t, sampler, t->faces[face[0]], place[0], place[1], lod, counted, band, stage, out))
	{
		odd = 0;
		goto read;
	}
#endif
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->faces[face[lane]];
	odd = PORT_W(sample)(state, t, sampler, base, place, lod, counted, band, stage, out);
#if PORT_WIDE_LANES == 8
read:
#endif
	for (part = 0; part < 4; part++)
		out[part] = (wide_vec)((wide_ivec)out[part] & valid);
	state->counts->cube_lookups += (unsigned long)__builtin_popcount((unsigned)counted);
	return odd;
}

/* the counts of a level of detail worked out at the pixel
   (port_plan_cube_lod's and port_lookup_lod_with's) */
PORT_W_INLINE void PORT_W(count_lod)(struct port_pixel_state const *state, wide_vec lod, int live)
{
	state->counts->lookups_minified += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.0f))));
	state->counts->lookups_past_level0 += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.25f))));
}

/* a flat stage's lanes that take several reads each (HOW: a lane's count,
   then its step's two parts, as PORT_W(lods) left them), and their means
   (port_sample_flat's steps). A lane whose reads are all taken reads its
   place again, for nothing */
static __attribute__((noinline)) int PORT_W(spread)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *sampler, wide_vec const place[2], wide_vec const *lod, wide_vec const how[3], int live,
	unsigned band, DWORD stage, wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_ivec count = (wide_ivec)how[0], on = port_w_splati(-1);
	wide_vec read[4], sum[4], at[3], over;
	int part, lane, i, odd = 0;
#if PORT_WIDE_LANES == 8
	if (t->flat && t->together && PORT_W(flat_spread)(state, t, sampler, place, lod, how, live, band, stage, out))
		return 0;
#endif
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->level;
	for (part = 0; part < 4; part++)
		sum[part] = port_w_splat(0.0f);
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec *to = i ? read : out, along;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		at[0] = place[0] + how[1] * along;
		at[1] = place[1] + how[2] * along;
#if PORT_WIDE_LANES == 8
		if (!(t->flat && PORT_W(flat)(state, t, sampler, t->level, at[0], at[1], lod, live & port_w_bits(on), band, stage,
				to)))
#endif
			odd |= PORT_W(sample)(state, t, sampler, base, at, lod, live & port_w_bits(on), band, stage, to);
		if (i)
			for (part = 0; part < 4; part++)
				if ((t->held >> part) & 1)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - out[part]));
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->held >> part) & 1)
			out[part] = out[part] + sum[part] * over;
	return odd;
}

/* two texels beside each other of each lane's row, the first at PLACE
   (bytes from BITS): the first ones, then the second ones */
PORT_W_INLINE void PORT_W(beside_two)(BYTE const *bits, int const place[PORT_WIDE_LANES], wide_ivec out[2])
{
#define PORT_W_TWO(lane) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void const *)(bits + place[lane])), \
	(__m64 const *)(void const *)(bits + place[lane + 1]))
#if PORT_WIDE_LANES == 8
	__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(0)), PORT_W_TWO(4), 1);
	__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(2)), PORT_W_TWO(6), 1);
	out[0] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0x88);
	out[1] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0xdd);
#else
	__m128 p = PORT_W_TWO(0), q = PORT_W_TWO(2);
	out[0] = (wide_ivec)_mm_shuffle_ps(p, q, 0x88);
	out[1] = (wide_ivec)_mm_shuffle_ps(p, q, 0xdd);
#endif
#undef PORT_W_TWO
}

/* depth texels through the shadow compare (port_shadow_test): 1 where it
   holds, else 0 */
PORT_W_INLINE wide_vec PORT_W(compare)(DWORD function, wide_ivec words, wide_vec reference)
{
#if PORT_WIDE_LANES == 8
	wide_vec depth = (wide_vec)PORT_M(cvtepi32_ps)(PORT_M(srli_epi32)((__m256i)words, 8));
#else
	wide_vec depth = (wide_vec)_mm_cvtepi32_ps(_mm_srli_epi32((__m128i)words, 8));
#endif
	wide_ivec holds = { 0 };
	switch (function)
	{
	case 0x201: holds = depth < reference; break;
	case 0x202: holds = depth == reference; break;
	case 0x203: holds = depth <= reference; break;
	case 0x204: holds = depth > reference; break;
	case 0x205: holds = depth != reference; break;
	case 0x206: holds = depth >= reference; break;
	case 0x207: holds = port_w_splati(-1); break;
	}
	return (wide_vec)(holds & (wide_ivec)port_w_splat(1.0f));
}

/* a light's depth map read through the shadow compare for the span, by
   port_sample_shadow's steps: the place over q in texels, the four texels
   around it (or the nearest) each compared with the third coordinate over
   q, and the four answers weighed. A lane's texels are two loads, one a
   row, of two texels beside each other: held at the map's edge the two are
   the last two, and the first or the second stands for both. AT: the
   stage's four coordinates. A lane whose two columns are not beside each
   other (they come round the map's edge), or whose place is no number or
   too far away (as over a q of 0), is read by port_sample_shadow itself;
   the answer is whether any was */
static __attribute__((noinline)) int PORT_W(shadow)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const at[4], wide_vec const *lod, int live,
	wide_vec out[4])
{
	DWORD function = s->shadow_function;
	wide_vec const one = port_w_splat(1.0f), most = port_w_splat(8388608.0f);
	wide_vec q = at[3], u = at[0], v = at[1], reference = at[2];
	wide_vec half, a, b, c[4], top, bottom;
	wide_ivec minified = *lod > port_w_splat(0.0f), linear, i, j, x1, y0, y1, base, words[2], over0, over1, apart;
	wide_ivec last_x = port_w_splati((int)s->width - 1), last_y = port_w_splati((int)s->height - 1);
	wide_ivec wrap_u = port_w_splati(t->shadow_wrap[0]), wrap_v = port_w_splati(t->shadow_wrap[1]);
	int __attribute__((aligned(32))) place[2][PORT_WIDE_LANES], rows[2][PORT_WIDE_LANES], from[PORT_WIDE_LANES];
	int odd, lane, part, borders = s->address_u == 4 || s->address_v == 4;
	if (port_w_bits(q != one))
	{
		wide_vec over = one / q;
		u *= over;
		v *= over;
		reference *= over;
	}
	linear = (s->min_filter == D3DTEXF_LINEAR ? minified : minified ^ minified) |
		(s->mag_filter == D3DTEXF_LINEAR ? ~minified : minified ^ minified);
	half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
	u -= half;
	v -= half;
	odd = port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) ^
		PORT_W_ALL;
	i = PORT_W(floor)(u, &a) & wrap_u;
	j = PORT_W(floor)(v, &b) & wrap_v;
	a = (wide_vec)((wide_ivec)a & linear);
	b = (wide_vec)((wide_ivec)b & linear);
	/* the columns: BASE and the one after it are read; the first texel is
	   the second of the two where the place is held at the last column */
	base = PORT_W(hold)(i, last_x - 1);
	x1 = PORT_W(hold)((i + 1) & wrap_u, last_x);
	over0 = PORT_W(hold)(i, last_x) > base;
	over1 = x1 > base;
	apart = (((x1 - base) & ~1) != 0) & linear;
	odd |= port_w_bits(apart);
	y0 = PORT_W(hold)(j, last_y);
	y1 = PORT_W(hold)((j + 1) & wrap_v, last_y);
	*(wide_ivec *)from = base;
	*(wide_ivec *)rows[0] = y0;
	*(wide_ivec *)rows[1] = y1;
	for (part = 0; part < 2; part++)
	{
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			place[part][lane] = rows[part][lane] * (int)s->pitch + from[lane] * 4;
		PORT_W(beside_two)(s->bits, place[part], words);
		top = PORT_W(compare)(function, words[0], reference);
		bottom = PORT_W(compare)(function, words[1], reference);
		c[2 * part] = port_w_select(over0, bottom, top);
		c[2 * part + 1] = port_w_select(over1, bottom, top);
	}
	top = c[0] + (c[1] - c[0]) * a;
	bottom = c[2] + (c[3] - c[2]) * a;
	out[0] = top + (bottom - top) * b;
	out[1] = out[2] = out[3] = out[0];
	if (borders)
	{
		/* the texels past an edge with a border: the border's part (red
		   first), each of its different ones weighed by itself */
		wide_ivec on_u = port_w_splati(-(s->address_u == 4)), on_v = port_w_splati(-(s->address_v == 4)), x[2], y[2];
		x[0] = ((i < 0) | (i > last_x)) & on_u;
		x[1] = ((i + 1 < 0) | (i + 1 > last_x)) & on_u;
		y[0] = ((j < 0) | (j > last_y)) & on_v;
		y[1] = ((j + 1 < 0) | (j + 1 > last_y)) & on_v;
		for (part = 0; part < 4 && port_w_bits(x[0] | x[1] | y[0] | y[1]); part++)
		{
			unsigned number = s->border >> (part == 3 ? 24 : 16 - 8 * part) & 0xff;
			wide_vec border = port_w_splat(port_over_255[number]), d[4];
			if (part && number == (s->border >> (part == 3 ? 0 : 24 - 8 * part) & 0xff))
			{
				out[part] = out[part - 1];
				continue;
			}
			for (lane = 0; lane < 4; lane++)
				d[lane] = port_w_select(x[lane & 1] | y[lane >> 1], border, c[lane]);
			top = d[0] + (d[1] - d[0]) * a;
			bottom = d[2] + (d[3] - d[2]) * a;
			out[part] = top + (bottom - top) * b;
		}
	}
	if (__builtin_expect(odd, 0))
	{
		unsigned long lookups = state->counts->shadow_lookups;
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				float coordinates[4], got[4];
				for (part = 0; part < 4; part++)
					coordinates[part] = at[part][lane];
				port_sample_shadow(state, s, coordinates, (*lod)[lane], got);
				for (part = 0; part < 4; part++)
					out[part][lane] = got[part];
			}
		state->counts->shadow_lookups = lookups;
	}
	state->counts->shadow_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return odd;
}

/* a stage of modes 1 to 4 on a span; whether a lane was read by itself */
PORT_W_INLINE int PORT_W(texture)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, DWORD stage, DWORD mode,
	wide_vec (*s)[4])
{
	struct port_plan_texture const *t = &plan->textures[stage];
	struct port_sampler const *sampler = &state->samplers[stage];
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_vec const *at = &in[8 + 4 * stage];
	wide_vec *out = s[PORT_REG_T0 + stage], lod;
	int part, lane;
	if (mode == 4)
	{
		for (part = 0; part < 4; part++)
			out[part] = PORT_W(clamp)(at[part]);
		return 0;
	}
	if (t->shadow)
		return PORT_W(shadow)(state, t, sampler, at, &lods[stage], live, out);
	if (!t->fetch && !t->fetch_volume)
		return 0;
	if (plan->alike & (1u << stage))
	{
		for (part = 0; part < 4; part++)
			out[part] = port_w_splat(plan->alike_value[stage][part]);
		return 0;
	}
	lod = lods[stage];
	if (mode <= 2)
	{
		wide_vec q = at[3], over, place[3], one = port_w_splat(1.0f);
		place[0] = at[0];
		place[1] = at[1];
		q = port_w_select(q != port_w_splat(0.0f), q, one);
		over = one;
		if (port_w_bits(q != one))
		{
			over = one / q;
			place[0] *= over;
			place[1] *= over;
		}
		if (t->most > 1 && port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(stage)] > port_w_splati(1)))
			return PORT_W(spread)(state, t, sampler, place, &lod, &lods[PORT_PIXEL_SPREAD(stage)], live, band, stage, out);
#if PORT_WIDE_LANES == 8
		if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], &lod, live, band, stage, out))
			return 0;
#endif
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			base[lane] = t->level;
		if (mode == 1)
			return PORT_W(sample)(state, t, sampler, base, place, &lod, live, band, stage, out);
		place[2] = at[2] * over;
		return PORT_W(sample_volume)(state, t, sampler, base, place, &lod, live, band, stage, out);
	}
	/* mode 3: port_plan_cube_lod's counts (0 where the triangle's levels
	   are its own: none counted), then the cube map's read */
	PORT_W(count_lod)(state, lod, live);
	return PORT_W(cube)(state, t, sampler, at, &lod, live, band, stage, out);
}

/* the texture stages of a span whose stages all go through the words;
   whether a lane of any was read by itself */
PORT_W_INLINE int PORT_W(textures)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, wide_vec (*s)[4])
{
	DWORD u;
	int odd = 0;
	for (u = 0; u < plan->used_count; u++)
		odd |= PORT_W(texture)(plan, state, in, lods, live, band, plan->used[u], state->texture_modes[plan->used[u]], s);
	return odd;
}

/* what the reads of a stage of mode 1 that is not read would have counted:
   the lanes that weigh a second level, once a read (PORT_W(sample_of)'s and
   PORT_W(spread)'s) */
PORT_W_INLINE void PORT_W(count_unread)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const lods[PORT_TEXTURE_STAGES], int live, DWORD stage)
{
	struct port_plan_texture const *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	wide_vec lod = lods[stage], rest;
	wide_ivec first;
	int weighed, i;
	if ((!t->fetch && !t->fetch_volume) || s->mip_filter != D3DTEXF_LINEAR || (plan->alike & (1u << stage)))
		return;
	lod = (wide_vec)((wide_ivec)lod & (lod > port_w_splat(0.0f)));
	first = port_w_whole(lod);
	rest = (wide_vec)((wide_ivec)(lod - port_w_float(first)) & (first < port_w_splati(s->mip_levels - 1)));
	weighed = port_w_bits(rest > port_w_splat(0.0f)) & live;
	if (!weighed)
		return;
	state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	for (i = 1; i < (int)t->most; i++)
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed &
			port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(stage)] > port_w_splati(i))));
}

/* the lanes whose parts PARTS of a register are all 0 */
PORT_W_INLINE int PORT_W(none_of)(wide_vec const r[4], unsigned parts)
{
	wide_ivec none = port_w_splati(-1);
	int part;
	for (part = 0; part < 4; part++)
		if (parts >> part & 1)
			none &= r[part] == port_w_splat(0.0f);
	return port_w_bits(none);
}

/* the lanes whose values from the corners are all numbers of a usual size
   (the two colours, the fog factor, the stages' coordinates): a sum with
   one that is none, or is past every bound, is none of a usual size. (A
   coordinate over a q near 0 may be past every bound too; a q of 0 stands
   for 1, and such a lane is worked out all the same) */
static __attribute__((noinline)) int PORT_W(numbers)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec (*s)[4])
{
	wide_vec const most = port_w_splat(1099511627776.0f), least = port_w_splat(1.0f / 1099511627776.0f);
	wide_vec all = port_w_splat(0.0f);
	wide_ivec sound = port_w_splati(-1);
	DWORD u;
	int part;
#define PORT_W_SIZE(v) ((wide_vec)((wide_ivec)(v) & 0x7fffffff))
	for (part = 0; part < 4; part++)
	{
		if (plan->wide_reads & PORT_WIDE_READS_V0)
			all += s[PORT_REG_V0][part];
		if (plan->wide_reads & PORT_WIDE_READS_V1)
			all += s[PORT_REG_V1][part];
	}
	if (plan->fog)
		all += s[PORT_REG_FOG][3];
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		wide_vec const *at = &in[8 + 4 * stage];
		if (plan->alike & (1u << stage))
			continue;
		all += PORT_W_SIZE(at[0]) + PORT_W_SIZE(at[1]);
		/* (a third coordinate nothing reads may hold anything) */
		if (mode != 1)
			all += PORT_W_SIZE(at[2]);
		if (mode == 4)
			all += PORT_W_SIZE(at[3]);
		else if (mode != 3)
			sound &= PORT_W_SIZE(at[3]) > least;
	}
#undef PORT_W_SIZE
	return port_w_bits(sound & (all < most));
}

/* PORT_W(textures) for a draw that leaves a pixel as it was where a texel
   or a corner's colour is 0 (port_pixel_plan_dark); DARK: every live lane
   is such a one, and what was not read by then is left out */
PORT_W_INLINE int PORT_W(textures_dark)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, wide_vec (*s)[4], int *dark)
{
	DWORD u;
	/* (SOUND: PORT_W(numbers)' lanes, asked for once, when it matters) */
	int odd = 0, none = 0, sound = PORT_W_ALL, asked = 0, black[PORT_TEXTURE_STAGES] = { 0 };
	if (plan->dark_parts[PORT_TEXTURE_STAGES])
		none |= PORT_W(none_of)(s[PORT_REG_V0], plan->dark_parts[PORT_TEXTURE_STAGES]);
	if (plan->dark_parts[PORT_TEXTURE_STAGES + 1])
		none |= PORT_W(none_of)(s[PORT_REG_V1], plan->dark_parts[PORT_TEXTURE_STAGES + 1]);
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->dark_order[u];
		if (u >= plan->dark_read && !(live & ~none))
		{
			if (!asked)
				sound = PORT_W(numbers)(plan, state, in, s);
			asked = 1;
			if (!(live & ~(none & sound)))
			{
				PORT_W(count_unread)(plan, state, lods, live, stage);
				continue;
			}
		}
		odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, state->texture_modes[stage], s);
		if (plan->dark_parts[stage])
			none |= PORT_W(none_of)(s[PORT_REG_T0 + stage], plan->dark_parts[stage]);
		else if (plan->dark_twos[stage])
		{
			unsigned with = plan->dark_twos[stage];
			black[stage] = PORT_W(none_of)(s[PORT_REG_T0 + stage], (unsigned)plan->textures[stage].held & 7);
			for (; with && black[stage]; with &= with - 1)
				none |= black[stage] & black[__builtin_ctz(with)];
		}
	}
	if (!(live & ~none) && !asked)
		sound = PORT_W(numbers)(plan, state, in, s);
	*dark = !(live & ~(none & sound));
	return odd;
}

/* ---- the dot-product stages side by side ----

   A dot-product stage's (modes 9, 11, 12 and 17) place, and so its level
   of detail, come from the texel an earlier stage has just read, so the
   stages cannot each be read for the whole span at once. port_wideN_dots
   takes the span's stages in their order as port_plan_textures does, each
   step on every lane: the vector a texel makes (port_dot_vector), the
   products, the reflection, the level of detail from the coordinates'
   changes at the pixels (graphics_lod.h's lookup_rho, compiled at this
   width as the cube map's steps are), and the read. Each lane takes its
   pixel's own steps on its own numbers.

   A number that is not one may keep other bits here than there (which
   operand's it keeps is the compiler's), and nothing kept depends on
   those bits: a level of detail comes out of compares, which answer the
   same for any of them; a place that is not a number is read by itself,
   as in the stages above, through the reads of a pixel alone; and the
   vector of a texel such a lane read comes from port_dot_vector itself. */

/* the vectors a stage's mapping makes of the lanes' texels
   (port_dot_vector); ODD: the lanes some texel of which was read by
   itself, whose parts may be any number */
PORT_W_INLINE void PORT_W(dot_vector)(wide_vec const texel[4], DWORD mapping, int odd, wide_vec out[3])
{
	wide_vec bytes[4];
	int c, lane;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	/* (a half or more, and below 256: cut to the whole number below) */
	for (c = 0; c < (mapping < 4 ? 3 : 4); c++)
		bytes[c] = port_w_float(port_w_whole(PORT_W(clamp)(texel[c]) * port_w_splat(255.0f) + port_w_splat(0.5f)));
	if (mapping < 4)
		for (c = 0; c < 3; c++)
		{
			wide_vec byte = bytes[c];
			if (mapping == 1)
				out[c] = (byte - port_w_splat(128.0f)) / port_w_splat(127.0f);
			else if (mapping == 2)
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(255.5f),
					byte + port_w_splat(0.5f)) / port_w_splat(127.5f);
			else
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(256.0f), byte) /
					port_w_splat(127.0f);
		}
	else
	{
		wide_vec high = bytes[3] * port_w_splat(256.0f) + bytes[0], low = bytes[1] * port_w_splat(256.0f) + bytes[2];
		if (mapping == 4)
		{
			out[0] = high / port_w_splat(65535.0f);
			out[1] = low / port_w_splat(65535.0f);
			out[2] = port_w_splat(1.0f);
		}
		else
		{
			wide_vec most = port_w_splat(32768.0f), turn = port_w_splat(65536.0f), rest;
			out[0] = port_w_select(high >= most, high - turn, high) / port_w_splat(32767.0f);
			out[1] = port_w_select(low >= most, low - turn, low) / port_w_splat(32767.0f);
			rest = port_w_splat(1.0f) - out[0] * out[0] - out[1] * out[1];
			out[2] = port_w_root(port_w_most(port_w_splat(0.0f), rest));
		}
	}
	if (__builtin_expect(odd, 0))
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				float own[4], got[3];
				for (c = 0; c < 4; c++)
					own[c] = texel[c][lane];
				port_dot_vector(own, mapping, got);
				for (c = 0; c < 3; c++)
					out[c][lane] = got[c];
			}
}

/* a vector's product with a stage's first three coordinates */
PORT_W_INLINE wide_vec PORT_W(dot)(wide_vec const at[3], wide_vec const vector[3])
{
	return at[0] * vector[0] + at[1] * vector[1] + at[2] * vector[2];
}

/* the coordinates the stages of planes->needs have at the span's pixels
   and their changes across one, a coordinate a vector
   (port_pixel_plan_lods_at's point) */
static __attribute__((noinline)) void PORT_W(points)(struct port_lod_planes const *planes, int const *columns,
	int const *rows, wide_vec point[PORT_TEXTURE_STAGES][3][4])
{
	wide_vec across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	wide_vec vd = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	wide_vec vq1 = port_w_splat(planes->q[1]), vq2 = port_w_splat(planes->q[2]);
	wide_vec vw = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + vq1 * across) + vq2 * vd);
	DWORD stage;
	int c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->needs & (1u << stage))
			for (c = 0; c < 4; c++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][c][1]), p2 = port_w_splat(planes->p[stage][c][2]);
				wide_vec v = ((port_w_splat(planes->p[stage][c][0]) + p1 * across) + p2 * vd) * vw;
				point[stage][0][c] = v;
				point[stage][1][c] = (p1 - v * vq1) * vw;
				point[stage][2][c] = (p2 - v * vq2) * vw;
			}
}

/* a dot-product stage's level of detail (port_lookup_lod_with), counted */
PORT_W_INLINE wide_vec PORT_W(lookup_lod)(struct port_pixel_state const *state, float const n[8], DWORD stage,
	DWORD mode, wide_vec const (*point)[3][4], wide_vec const (*vectors)[3], int live)
{
	wide_vec rho, half, lod;
	/* (no level of its can matter) */
	if (port_level_free(&state->samplers[stage]))
		return port_w_splat(0.0f);
	rho = PORT_W(lod_lookup_rho)(stage, mode, point, vectors, port_w_splat(n[0]), port_w_splat(n[1]));
	if (n[2] == 0.0f && !(n[6] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f)))
		return port_w_splat(0.0f);
	if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
		half = port_w_splat(0.5f) * PORT_W(log2)(rho);
	else
		half = port_w_splat(0.0f);
	lod = PORT_W(stage_lod)(rho, half, n);
	PORT_W(count_lod)(state, lod, live);
	return lod;
}

/* the texture stages of a span with dot products among them. POINT: the
   coordinates' changes at the pixels (none: a triangle without planes,
   whose levels are 0) */
static __attribute__((noinline)) int PORT_W(dots)(struct port_pixel_plan const *plan,
	struct port_pixel_state const *state, wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES],
	wide_vec const (*point)[3][4], int live, unsigned band, wide_vec (*s)[4])
{
	wide_vec zero = port_w_splat(0.0f), vectors[PORT_TEXTURE_STAGES][3], dots[PORT_TEXTURE_STAGES];
	wide_vec const nothing[4] = { zero, zero, zero, zero };
	unsigned made = 0;   /* the stages whose registers hold a texel; the others' are 0 */
	DWORD u;
	int odd = 0, c;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		dots[u] = vectors[u][0] = vectors[u][1] = vectors[u][2] = zero;
#define PORT_W_SOURCE(which) (made & (1u << state->input_textures[which]) ? \
	(wide_vec const *)s[PORT_REG_T0 + state->input_textures[which]] : nothing)
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *sampler = &state->samplers[stage];
		wide_vec *out = s[PORT_REG_T0 + stage], lod = zero;
		if (mode <= 4)
		{
			odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, mode, s);
			if (mode == 4 || t->fetch || t->fetch_volume || t->shadow)
				made |= 1u << stage;
			continue;
		}
		PORT_W(dot_vector)(PORT_W_SOURCE(stage), state->dot_mappings[stage], odd, vectors[stage]);
		dots[stage] = PORT_W(dot)(&in[8 + 4 * stage], vectors[stage]);
		if (mode == 17)
			continue;
		state->counts->dot_lookups += (unsigned long)__builtin_popcount((unsigned)live);
		if (!sampler->on)
			continue;
		if (mode == 9)
		{
			struct port_plan_level const *base[PORT_WIDE_LANES];
			wide_vec place[3];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 9, point, (wide_vec const (*)[3])vectors, live);
			place[0] = dots[1];
			place[1] = dots[2];
			made |= 1u << stage;
#if PORT_WIDE_LANES == 8
			/* from one level as a flat stage's (the menus' warp reads a
			   level of 16 by 16 texels this way) */
			if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], &lod, live, band, stage, out))
				continue;
#endif
			for (c = 0; c < PORT_WIDE_LANES; c++)
				base[c] = t->level;
			odd |= PORT_W(sample)(state, t, sampler, base, place, &lod, live, band, stage, out);
		}
		else if (mode == 11)
		{
			wide_vec normal[3];
			PORT_W(dot_vector)(PORT_W_SOURCE(3), state->dot_mappings[3], odd, vectors[3]);
			normal[0] = dots[1];
			normal[1] = dots[2];
			normal[2] = PORT_W(dot)(&in[8 + 4 * 3], vectors[3]);
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 11, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, normal, &lod, live, band, stage, out);
		}
		else
		{
			wide_vec eye[3], reflection[3], length, along;
			for (c = 0; c < 3; c++)
				eye[c] = in[8 + 4 * (1 + c) + 3];
			length = dots[1] * dots[1] + dots[2] * dots[2] + dots[3] * dots[3];
			along = dots[1] * eye[0] + dots[2] * eye[1] + dots[3] * eye[2];
			along = (wide_vec)((wide_ivec)(port_w_splat(2.0f) * along * (port_w_splat(1.0f) / length)) & (length > zero));
			for (c = 0; c < 3; c++)
				reflection[c] = dots[1 + c] * along - eye[c];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 12, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, reflection, &lod, live, band, stage, out);
		}
		made |= 1u << stage;
	}
#undef PORT_W_SOURCE
	return odd;
}

/* the span through port_wide_alone, four pixels at a time where they
   share a row, else one */
static __attribute__((noinline)) void PORT_W(alone)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const *columns, int const *rows,
	wide_vec const *in, wide_vec *out)
{
	unsigned from = 0, lane, i;
	while (from < lanes)
	{
		port_vec part[25], got[4];
		int __attribute__((aligned(16))) own[PORT_SPAN];
		unsigned count = 1;
		while (count < PORT_SPAN && from + count < lanes && rows[from + count] == rows[from])
			count++;
		for (lane = 0; lane < PORT_SPAN; lane++)
		{
			unsigned which = from + (lane < count ? lane : 0);
			own[lane] = columns[which];
			for (i = 0; i < 25; i++)
				((float *)&part[i])[lane] = ((float const *)&in[i])[which];
			/* (a stage of one colour has no coordinates here: any place gives its
	   colour) */
			for (i = 0; plan->alike >> i; i++)
				if (plan->alike & (1u << i))
				{
					((float *)&part[8 + 4 * i])[lane] = ((float *)&part[9 + 4 * i])[lane] = ((float *)&part[10 + 4 * i])[lane] = 0.0f;
					((float *)&part[11 + 4 * i])[lane] = 1.0f;
				}
		}
		port_wide_alone(plan, band, count, state, planes, own, rows[from], part, got);
		for (lane = 0; lane < count; lane++)
			for (i = 0; i < 4; i++)
				((float *)&out[i])[from + lane] = ((float const *)&got[i])[lane];
		from += count;
	}
	for (; from < PORT_WIDE_LANES; from++)
		for (i = 0; i < 4; i++)
			((float *)&out[i])[from] = 0.0f;
}

/* port_wideN_levels' for a draw whose stages, or all but its dot
   products, go through the words */
PORT_W_INLINE int PORT_W(levels_of)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, wide_vec lods[PORT_TEXTURE_STAGES])
{
	DWORD u;
	if (planes && !PORT_W(lods)(plan, planes, columns, rows, lods))
		return 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		if (mode <= 2 && !(planes && (planes->stages & (1u << stage))))
		{
			lods[stage] = port_w_splat(state->lods[stage]);
			if (plan->textures[stage].most > 1)
				lods[PORT_PIXEL_SPREAD(stage)] = (wide_vec)port_w_splati(1);
		}
		else if (mode == 3 && !(planes && (planes->needs & ~(planes->needs >> PORT_LOD_NEAR_CUBES) & (1u << stage))))
			lods[stage] = port_w_splat(0.0f);
	}
	return 1;
}

/* each stage's level of detail at the span's pixels, a vector a stage
   (for port_wideN_shade): worked out from the triangle's PLANES where a
   stage's level is each pixel's own, else the triangle's one level, or 0
   for a cube map; 0 when a pixel's is not a number, or the plan's stages
   go pixel by pixel: the span then goes through port_wideN_span */
int PORT_W(levels)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels)
{
	return plan->wide == 1 && PORT_W(levels_of)(plan, state, planes, columns, rows, (wide_vec *)levels);
}

#if PORT_WIDE_LANES == 8
/* the draw's program as a list of steps (graphics_pixel.c, "the program as a
   list of steps") on the vectors V: the span's registers, then the values
   the steps keep. Each kind of work goes on to the next step's by itself, so
   a step is one jump and reads what it has, and no more */
static __attribute__((noinline)) void PORT_W(steps)(struct port_mix_do const *step, wide_vec *v, wide_vec *out)
{
#define PORT_DO_LABEL(name) &&name,
	static void const *const works[PORT_DO_COUNT] = { PORT_DO_WORKS(PORT_DO_LABEL) };
#undef PORT_DO_LABEL
#define PORT_DO(name, value) name: v[step->into] = (wide_vec)(value); step++; goto *works[step->work]
#define PORT_DO_A v[step->a]
#define PORT_DO_B v[step->b]
#define PORT_DO_C v[step->c]
	goto *works[step->work];
	PORT_DO(ADD, PORT_DO_A + PORT_DO_B);
	PORT_DO(ADD_NUMBER, PORT_DO_A + port_w_splat(step->number));
	PORT_DO(SUB, PORT_DO_A - PORT_DO_B);
	PORT_DO(NUMBER_SUB, port_w_splat(step->number) - PORT_DO_A);
	PORT_DO(MUL, PORT_DO_A * PORT_DO_B);
	PORT_DO(MUL_NUMBER, PORT_DO_A * port_w_splat(step->number));
	PORT_DO(MUL_ADD, PORT_DO_A * PORT_DO_B + PORT_DO_C);
	PORT_DO(MUL_ADD_NUMBER, PORT_DO_A * port_w_splat(step->number) + port_w_splat(step->second));
	PORT_DO(LEAST, port_w_least(port_w_splat(step->number), PORT_DO_A));
	PORT_DO(MOST, port_w_most(port_w_splat(step->number), PORT_DO_A));
	PORT_DO(BOUNDS, port_w_most(port_w_splat(step->second), port_w_least(port_w_splat(step->number), PORT_DO_A)));
	/* (all ones where the bit is clear, and AB taken there) */
	PORT_DO(BIT, (port_w_whole(PORT_DO_A) & (wide_ivec)port_w_splat(step->number)) == 0);
	PORT_DO(PICK, port_w_select((wide_ivec)PORT_DO_A, PORT_DO_B, PORT_DO_C));
	PORT_DO(NUMBER, port_w_splat(step->number));
OUT:
	out[step->into] = PORT_DO_A;
	step++;
	goto *works[step->work];
END:
	return;
#undef PORT_DO
#undef PORT_DO_A
#undef PORT_DO_B
#undef PORT_DO_C
}

/* whether the draw has a program for eight, and that program on the registers
   S. Its code by halves does four pixels, so it runs for each half */
PORT_W_INLINE int PORT_W(has_program)(struct port_pixel_plan const *plan)
{
	return plan->code_eight || plan->steps;
}

PORT_W_INLINE void PORT_W(program)(struct port_pixel_plan const *plan, wide_vec (*s)[4], void *out)
{
	if (!plan->code_eight)
	{
		PORT_W(steps)(plan->steps, s[0], (wide_vec *)out);
		return;
	}
	plan->code_eight(s, out);
#ifdef PORT_WIDE_HALVES
	plan->code_eight((port_vec *)(void *)s + 1, (port_vec *)out + 1);
#endif
}
#endif

/* the program on the registers S through the four-pixel combiners (their
   code, or the plan's steps), the registers that the textures and colours
   do not fill given their numbers first */
PORT_W_INLINE void PORT_W(combine)(struct port_pixel_plan *plan, unsigned band, wide_vec (*s)[4], wide_vec *out)
{
	unsigned zero;
	int part;
#if PORT_WIDE_LANES == 8
	/* a half after the other, in the registers for four. What the textures'
	   parts do not hold (port_mix_make found that nothing comes of them) is
	   0 here and not what an earlier draw left: these combiners work it out
	   all the same, and 0 times a value that is no number would be none */
	port_vec (*four)[4] = port_plan_bands[band].s, got[4], none = port_vsplat(0.0f);
	int half, stage, slot;
	for (half = 0; half < 2; half++)
	{
		for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
		{
			port_vec *r = four[__builtin_ctz(zero)];
			r[0] = r[1] = r[2] = r[3] = none;
		}
		for (slot = PORT_REG_V0; slot <= PORT_REG_V1; slot++)
			for (part = 0; part < 4; part++)
				four[slot][part] = plan->wide_reads & (PORT_WIDE_READS_V0 << (slot - PORT_REG_V0)) ?
					((port_vec const *)&s[slot][part])[half] : none;
		for (part = 0; part < 3 + !plan->fog; part++)
			four[PORT_REG_FOG][part] = port_vsplat(plan->fog_color[part]);
		if (plan->fog)
			four[PORT_REG_FOG][3] = ((port_vec const *)&s[PORT_REG_FOG][3])[half];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			unsigned held = plan->alike >> stage & 1 ? 15 : (unsigned)plan->textures[stage].held;
			slot = PORT_REG_T0 + stage;
			if (!(plan->wide_zero >> slot & 1))
				for (part = 0; part < 4; part++)
					four[slot][part] = held >> part & 1 ? ((port_vec const *)&s[slot][part])[half] : none;
		}
		four[PORT_REG_R0][3] = four[PORT_REG_T0][3];
		if (plan->code)
		{
			plan->code(four);
			memcpy(got, &port_plan_bands[band].span_work[12], sizeof(got));
		}
		else
			port_span_combine(plan, four, got);
		for (part = 0; part < 4; part++)
			((port_vec *)&out[part])[half] = got[part];
	}
#else
	for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
	{
		wide_vec *r = s[__builtin_ctz(zero)];
		r[0] = r[1] = r[2] = r[3] = port_w_splat(0.0f);
	}
	for (part = 0; part < 3 + !plan->fog; part++)
		s[PORT_REG_FOG][part] = port_w_splat(plan->fog_color[part]);
	s[PORT_REG_R0][3] = s[PORT_REG_T0][3];
	if (plan->code)
	{
		plan->code(s);
		for (part = 0; part < 4; part++)
			out[part] = (wide_vec)port_plan_bands[band].span_work[12 + part];
	}
	else
		port_span_combine(plan, port_plan_bands[band].s, (port_vec *)out);
#endif
}

/* a span's colours from its inputs and its levels; POINT with DOTS: the
   draw has dot-product stages (port_wideN_dots) */
PORT_W_INLINE void PORT_W(shade_of)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, wide_vec const *in, wide_vec const *lods, wide_vec const (*point)[3][4], int dots,
	wide_vec *out)
{
#if PORT_WIDE_LANES == 8
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s;
#else
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_plan_bands[band].s;
#endif
	wide_ivec left_out = { 0 };
	int part, odd;
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
	state->counts->shaded += lanes;
	if (!dots && plan->dark)
	{
		int dark;
		odd = PORT_W(textures_dark)(plan, state, in, lods, (1 << lanes) - 1, band, s, &dark);
		if (dark)
		{
			for (part = 0; part < 4; part++)
				out[part] = port_w_splat(0.0f);
			return;
		}
	}
	else
		odd = dots ? PORT_W(dots)(plan, state, in, lods, point, (1 << lanes) - 1, band, s) :
			PORT_W(textures)(plan, state, in, lods, (1 << lanes) - 1, band, s);
	/* the lanes a texel's alpha of 0 leaves out, before the program (which
	   may write the registers) */
	if (__builtin_expect(plan->kill != 0, 0))
	{
		for (part = 0; plan->kill >> part; part++)
			if (plan->kill >> part & 1)
				left_out |= (s[PORT_REG_T0 + part][3] < port_w_splat(PORT_ALPHA_KILLED)) &
					(s[PORT_REG_T0 + part][3] >= port_w_splat(-PORT_ALPHA_KILLED));
		state->counts->shaded -= (unsigned long)__builtin_popcount((unsigned)port_w_bits(left_out) & ((1u << lanes) - 1));
	}
#if PORT_WIDE_LANES == 8
	/* (its code knows the registers that hold one number, and an alpha of
	   1, which a lane read by itself may not have) */
	if (PORT_W(has_program)(plan) && !odd)
	{
		PORT_W(program)(plan, s, out);
		if (__builtin_expect(plan->kill != 0, 0))
			out[3] = (wide_vec)((left_out & port_w_splati(PORT_PIXEL_LEFT_OUT)) | (~left_out & (wide_ivec)out[3]));
		return;
	}
#endif
	(void)odd;
	PORT_W(combine)(plan, band, s, out);
	if (plan->kill)
		out[3] = (wide_vec)((left_out & port_w_splati(PORT_PIXEL_LEFT_OUT)) | (~left_out & (wide_ivec)out[3]));
}

/* a span's colours from its inputs (as port_wideN_span's) and its levels:
   its pixels may be of several triangles */
void PORT_W(shade)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colours)
{
	PORT_W(shade_of)(plan, band, lanes, state, (wide_vec const *)inputs, (wide_vec const *)levels, NULL, 0,
		(wide_vec *)colours);
}

/* the span of a draw with dot-product stages */
static __attribute__((noinline)) void PORT_W(span_dots)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const *columns, int const *rows,
	wide_vec const *in, wide_vec const *lods, wide_vec *out)
{
	wide_vec point[PORT_TEXTURE_STAGES][3][4];
	int points = plan->points && planes && planes->needs;
	if (points)
		PORT_W(points)(planes, columns, rows, point);
	PORT_W(shade_of)(plan, band, lanes, state, in, lods, points ? (wide_vec const (*)[3][4])point : NULL, 1, out);
}

/* a span's colours. IN: the inputs, a vector a part (a pixel a lane; a
   lane past the span's LANES pixels holds its first pixel's): the first
   colour's four parts, the second's, the four stages' coordinates, the
   fog factor; those port_pixel_plan_wide leaves out may hold anything.
   COLUMNS and ROWS: the pixels' places. PLANES: the triangle's when its
   levels are worked out at each pixel, else none. OUT: red, green, blue,
   alpha. */
void PORT_W(span)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void const *inputs, void *colours)
{
	wide_vec lods[PORT_PIXEL_LEVELS];
	if (PORT_W(levels)(plan, state, planes, columns, rows, lods))
		PORT_W(shade)(plan, band, lanes, state, inputs, lods, colours);
	else if (plan->wide == 3 && PORT_W(levels_of)(plan, state, planes, columns, rows, lods))
		PORT_W(span_dots)(plan, band, lanes, state, planes, columns, rows, (wide_vec const *)inputs, lods,
			(wide_vec *)colours);
	else
		PORT_W(alone)(plan, band, lanes, state, planes, columns, rows, (wide_vec const *)inputs, (wide_vec *)colours);
}

#if PORT_WIDE_LANES == 8
/* ---- the stages of a pass over the screen as one step ----

   A pass over the screen (the menus' four blurs, a picture, the text's
   panels) reads each texture a whole texel further a pixel: across, a
   coordinate in texels is the column and a number K that is the same for
   the whole triangle, down the row and another. The coordinates are then
   not weighed at the pixels: K's whole part says which texel, its fraction
   is every pixel's weight, and eight pixels' texels are one load from the
   texture's row. The four stages of a blur read one texture a texel or two
   apart: a texel that two stages weigh is loaded and turned to numbers
   once.

   It must give each pixel the bits the longer way gives. That holds where
   every step of the longer way is exact: the step across is 1 and down 0
   (or the other way round) times a power of two, the corner's coordinate
   and place are multiples of 1/256 and at most PORT_EVEN_FAR, so every
   product, sum and difference on the way to the texel's number is a
   multiple of 1/256 below 2^15, which a float holds; q is 1. The weighing
   is PORT_W(weigh_large)'s. Stages of one colour are numbers in the
   program's code by now. The groups at a row's ends whose texels are
   held at the texture's edge, or come round, go the longer way.
   HALO2_PORT_PIXEL_EVEN=0: every group does

   A pass that makes a picture larger or smaller (the glow over the scene
   is a picture of 160 by 120 laid over 640 by 480, and is made by passes
   that step four texels a pixel) steps another power of two, from an
   eighth to eight. The sums are as exact, on a finer grid. Its pixels'
   weights along the row are not one number, but they are the same on every
   row, and so are the texels' columns: both are worked out once a draw. A
   row of the texture, weighed along itself for the pass's columns, eight at
   a time as they are asked for, is kept while the rows that weigh it are
   drawn: a picture made four times as high reads each of its rows four
   times and more, and only the weighing between two rows is left to a
   pixel. Each drawing thread has such rows of its own, two a stage, right
   for one draw. The steps are the longer way's in its order: along the row
   first, then between the rows.

   A place off that grid, or a step that is no power of two (half of the
   passes of a level's blur, the loading picture's), rounds at some pixels
   and not at others, so K and its like do not give it. But a coordinate
   that does not change down the screen is the same on every row as the
   longer way works it out, rounding and all, and one that does not change
   across it is the same in every column. So such a stage goes by rows too,
   with its places from the raster stage's own steps (PLACES, the function
   the longer way's coordinates come from): once a draw for the columns,
   once a row for the row.

   A pass may also move a picture's place by what it reads from another (the
   menus' background, the haze over a scene): stage 1 (mode 17) and stage 2
   (mode 9) each multiply the vector a texel of an earlier stage makes with
   their own coordinates, and stage 2 reads at the two products. Its other
   stages go by rows as above; the two products and the read are the longer
   way's own (port_wideN_dots), and need those two stages' coordinates
   weighed at the pixels. A group with a place the read does not take (a
   number that is none) goes the longer way from its start */

/* K, a coordinate's number of texels past the pixel's own place: from the
   first corner's coordinate C, SCALE texels a unit, and the corner's place
   F; its whole part and its fraction; 0 where a step may round */
static inline int PORT_W(even_place)(float c, float scale, float f, float half, int *whole, float *part)
{
	uint32_t bits;
	float place = c * scale, k;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	k = place - f - half;
	*whole = (int)k;
	if ((float)*whole > k)
		--*whole;
	*part = k - (float)*whole;
	return 1;
}

/* the same for a step of STEP texels a pixel, a power of two from an eighth
   to eight: column 0's place; 0 where a step may round */
static inline int PORT_W(even_start)(float c, float scale, float f, float step, float half, float *start)
{
	uint32_t bits;
	float place = c * scale;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	memcpy(&bits, &step, sizeof(bits));
	if ((bits & 0x7fffff) || !(step >= 0.125f && step <= 8.0f))
		return 0;
	*start = place - step * f - half;
	return 1;
}

/* eight columns of a stage (the UNITth) at PLACE, in texels: which texels
   each reads, and the weight between them */
static inline __attribute__((always_inline)) void PORT_W(even_columns)(struct port_even_stage *stage,
	struct port_even_across const *across, long unit, wide_vec place)
{
	wide_ivec last = port_w_splati(across->last), wrap = port_w_splati(across->wrap);
	wide_vec a;
	wide_ivec x0 = PORT_W(floor)(place, &a), x1 = x0 + 1;
	if (!across->linear)
		a = port_w_splat(0.0f);
	x0 = PORT_W(hold)(x0 & wrap, last);
	x1 = PORT_W(hold)(x1 & wrap, last);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[0][8 * unit], (__m256i)x0);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[1][8 * unit], (__m256i)x1);
	PORT_M(store_ps)(&stage->a[8 * unit], (__m256)a);
	/* the texels all in eight beside each other; or each column's two
	   beside each other; or neither */
	stage->how[unit] = x0[0] <= across->last - 7 && !port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) > 7) &&
		!port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) < 0) ? 0 : port_w_bits(x1 == x0 + 1) == PORT_W_ALL ? 1 : 2;
}

/* a stage of such a pass: its columns' texels and weights, unless the
   thread's last such stage had the same, and its rows' source. 1: its
   columns are still to be given (port_even_give) */
static __attribute__((noinline)) int PORT_W(even_stage_of)(struct port_even_stage *stage, struct port_even_across const *across,
	struct port_even_down const *down)
{
	long unit, units = (across->to - across->from) / 8 + 1;
	wide_vec const eight = (wide_vec){ 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f };
	int same = memcmp(&stage->across, across, sizeof(*across)) == 0;
	if (same && memcmp(&stage->down, down, sizeof(*down)) == 0)
		return 0;
	stage->down = *down;
	stage->of[0] = stage->of[1] = -1;
	if (same)
		return 0;
	if (across->given)
	{
		/* (no columns are right until they are all given) */
		stage->across.to = -1;
		return 1;
	}
	stage->across = *across;
	for (unit = 0; unit < units; unit++)
		PORT_W(even_columns)(stage, across, unit, port_w_splat(across->x) +
			port_w_splat(across->step) * (eight + port_w_splat((float)(across->from + 8 * unit))));
	return 0;
}

/* a coordinate's place in texels, with PORT_W(flat_level)'s steps */
static inline __attribute__((always_inline)) wide_vec PORT_W(even_texels)(wide_vec coordinate, float scale, int linear)
{
	coordinate *= port_w_splat(scale);
	if (linear)
		coordinate -= port_w_splat(0.5f);
	return coordinate;
}

/* the columns of the stages of WHICH, a bit each, from the raster stage's
   own coordinates; 0: one of them is no number */
static __attribute__((noinline)) int PORT_W(even_give)(struct port_wide_even *e, struct port_even_across const *columns, unsigned which)
{
	wide_vec in[25];
	long unit, units = 0;
	int k;
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			units = (columns[k].to - columns[k].from) / 8 + 1;
	for (unit = 0; unit < units; unit++)
	{
		/* (any row: these do not change down the screen) */
		e->places(e->of, columns[0].from + 8 * unit, 0, in);
		for (k = 0; k < e->stages; k++)
			if (which >> k & 1)
			{
				wide_vec place = PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0)], columns[k].scale, columns[k].linear);
				if (port_w_bits((wide_vec)((wide_ivec)place & 0x7fffffff) < port_w_splat(__builtin_inff())) != PORT_W_ALL)
					return 0;
				PORT_W(even_columns)(&e->rows->stage[k], &columns[k], unit, place);
			}
	}
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			e->rows->stage[k].across = columns[k];
	return 1;
}

/* whether a coordinate from corner C, STEP a pixel, SCALE texels a unit, of a
   triangle whose corner lies at F may be given: every place on the way is a number */
static inline int PORT_W(even_may)(float c, float step, float scale, float f)
{
	return c >= -1e6f && c <= 1e6f && step >= -1e6f && step <= 1e6f && scale > 0.0f && scale <= PORT_EVEN_FAR && f >= -1e6f && f <= 1e6f;
}

/* whether the draw is a pass with a moved read, as the part above has it:
   stage 1 of mode 17 and stage 2 of mode 9, each on the texel of an earlier
   stage of mode 1 all of whose parts are in its register, and a read of one
   level */
static int PORT_W(even_moved)(struct port_pixel_plan const *plan, struct port_pixel_state const *state)
{
	struct port_plan_texture const *t = &plan->textures[2];
	DWORD stage;
	if (state->texture_modes[1] != 17 || state->texture_modes[2] != 9 || state->texture_modes[3] > 1 || !state->samplers[2].on ||
		!t->flat || !t->any_level || plan->points)
		return 0;
	for (stage = 1; stage <= 2; stage++)
	{
		DWORD from = state->input_textures[stage];
		struct port_plan_texture const *source = &plan->textures[from];
		if (from >= stage || state->texture_modes[from] != 1 || (plan->alike & (1u << from)) || !state->samplers[from].on ||
			source->grey || (source->alpha_one && state->dot_mappings[stage] >= 4))
			return 0;
	}
	return 1;
}

/* whether every stage of the triangle's pixels goes this way: its first
   corner's four stages' coordinates, their planes, and that corner's place
   (FX, FY); its columns, from LEFT to RIGHT. LEAST and MOST: the first and
   the last column a group of eight may start at. PLACES, asked with OF: the
   pixels' inputs, for a stage whose places are off the grid. The answer's
   bits 2 and 3: the stages (1 and 2) whose coordinates the pixels need */
int PORT_W(even_begin)(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most, port_even_places places, void const *of)
{
	struct port_wide_even *e = &port_wide_evens[band];
	struct port_even_across given[PORT_TEXTURE_STAGES];
	int scaled = 0;
	unsigned which = 0;
	float part;
	DWORD u;
	int k, j;
	if (port_pixel_even_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_EVEN");
		port_pixel_even_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_even_value || !(plan->wide == 1 || plan->wide == 3) || plan->kill)
		return 0;
	e->moved = plan->wide == 3;
	if (e->moved && !PORT_W(even_moved)(plan, state))
		return 0;
	e->texels = e->stages = e->given = 0;
	e->places = places;
	e->of = of;
	e->row = -1;
	*least = 0;
	*most = 1l << 20;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		struct port_plan_level const *l = &plan->textures[stage].level[0];
		if (!(plan->alike & (1u << stage)) && state->texture_modes[stage] == 1 && plan->textures[stage].flat)
			scaled |= across[stage][0] * l->wide_a[0] != 1.0f || down[stage][1] * l->wide_a[1] != 1.0f ||
				!PORT_W(even_place)(corner[stage][0], l->wide_a[0], fx, 0.0f, &k, &part) ||
				!PORT_W(even_place)(corner[stage][1], l->wide_a[1], fy, 0.0f, &k, &part);
	}
	if (scaled)
	{
		if (left < 0 || right - (left & ~7l) >= PORT_EVEN_COLUMNS)
			return 0;
		if (!port_even_rows_own)
		{
			/* (on a cache line; a thread keeps its rows to its end) */
			char *room = (char *)calloc(1, sizeof(struct port_even_rows) + 64);
			if (!room)
				return 0;
			port_even_rows_own = (struct port_even_rows *)(void *)(room + (64 - ((size_t)room & 63)));
		}
		e->rows = port_even_rows_own;
		*least = left;
		*most = right - (PORT_WIDE_LANES - 1);
	}
	e->scaled = scaled;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *s = &state->samplers[stage];
		struct port_plan_level const *l = &t->level[0];
		float const *c = corner[stage], *dx = across[stage], *dy = down[stage];
		BYTE const *bits = l->s.bits;
		size_t pitch = l->s.pitch;
		float a, b, half = s->mag_filter == D3DTEXF_LINEAR ? 0.5f : 0.0f;
		int x, y;
		if ((plan->alike & (1u << stage)) || (e->moved && (stage == 1 || stage == 2)))
			continue;
		if (state->texture_modes[stage] != 1 || !s->on || !t->flat || c[3] != 1.0f || dx[3] != 0.0f || dy[3] != 0.0f ||
			dx[1] != 0.0f || dy[0] != 0.0f)
			return 0;
		/* level 0 at every pixel, under the magnifying filter */
		if (!t->any_level && ((planes && (planes->stages & (1u << stage))) || !(state->lods[stage] <= 0.0f)))
			return 0;
		if (scaled)
		{
			struct port_even_across columns;
			struct port_even_down rows;
			memset(&columns, 0, sizeof(columns));
			memset(&rows, 0, sizeof(rows));
			columns.step = dx[0] * l->wide_a[0];
			rows.step = dy[1] * l->wide_a[1];
			if (!PORT_W(even_start)(c[0], l->wide_a[0], fx, columns.step, half, &columns.x) ||
				!PORT_W(even_start)(c[1], l->wide_a[1], fy, rows.step, half, &rows.y))
			{
				if (!PORT_W(even_may)(c[0], dx[0], l->wide_a[0], fx) || !PORT_W(even_may)(c[1], dy[1], l->wide_a[1], fy))
					return 0;
				columns.given = rows.given = 1;
				columns.x = fx;
				columns.step = dx[0];
				columns.corner = c[0];
				columns.scale = l->wide_a[0];
				rows.y = fy;
				rows.step = dy[1];
				rows.corner = c[1];
				rows.scale = l->wide_a[1];
			}
			if (t->flat != 3)
			{
				struct port_kept_level const *kept = port_kept_at(l);
				if (!kept)
					return 0;
				bits = (BYTE const *)kept->texels;
				pitch = (size_t)kept->row * 4;
			}
			columns.from = left & ~7l;
			columns.to = right;
			columns.last = l->wide_b[0];
			columns.wrap = (int)l->wrap_u;
			columns.linear = half > 0.0f;
			rows.draw = plan->draws;
			rows.bits = bits;
			rows.pitch = pitch;
			rows.last = l->wide_b[1];
			rows.wrap = (int)l->wrap_v;
			rows.own = t->own;
			which |= (unsigned)PORT_W(even_stage_of)(&e->rows->stage[e->stages], &columns, &rows) << e->stages;
			given[e->stages] = columns;
			e->given |= rows.given;
			e->stage[e->stages].slot = PORT_REG_T0 + (int)stage;
			e->stage[e->stages].own = t->own;
			e->stage[e->stages].grey = t->grey;
			e->stages++;
			continue;
		}
		if (!PORT_W(even_place)(c[0], l->wide_a[0], fx, half, &x, &a) || !PORT_W(even_place)(c[1], l->wide_a[1], fy, half, &y, &b))
			return 0;
		/* (the nearest texel weighs no other) */
		if (half == 0.0f)
			a = b = 0.0f;
		if (t->flat != 3)
		{
			struct port_kept_level const *kept = port_kept_at(l);
			if (!kept)
				return 0;
			bits = (BYTE const *)kept->texels;
			pitch = (size_t)kept->row * 4;
		}
		if (-x > *least)
			*least = -x;
		k = l->wide_b[0] - (PORT_WIDE_LANES - 1) - (a > 0.0f) - x;
		if (k < *most)
			*most = k;
		e->stage[e->stages].slot = PORT_REG_T0 + (int)stage;
		e->stage[e->stages].own = t->own;
		e->stage[e->stages].grey = t->grey;
		e->stage[e->stages].weighed = a > 0.0f || b > 0.0f;
		e->stage[e->stages].a = a;
		e->stage[e->stages].b = b;
		for (k = 0; k < 4; k++)
		{
			int at_x = x + ((k & 1) && a > 0.0f), at_y = y + ((k & 2) && b > 0.0f), hold = l->wrap_v == ~(DWORD)0;
			for (j = 0; j < e->texels; j++)
				if (e->texel[j].bits == bits && e->texel[j].x == at_x && e->texel[j].y == at_y && e->texel[j].pitch == pitch &&
					e->texel[j].last == l->wide_b[1] && e->texel[j].hold == hold)
					break;
			if (j == e->texels)
			{
				e->texel[j].bits = bits;
				e->texel[j].pitch = pitch;
				e->texel[j].x = at_x;
				e->texel[j].y = at_y;
				e->texel[j].last = l->wide_b[1];
				e->texel[j].hold = hold;
				e->texel[j].parts = 0;
				e->texels++;
			}
			if (a > 0.0f || b > 0.0f)
				e->texel[j].parts |= (unsigned)t->own;
			e->stage[e->stages].from[k] = j;
		}
		e->stages++;
	}
	if (which && !PORT_W(even_give)(e, given, which))
		return 0;
	e->plain = 1;
	for (k = 0; k < e->stages; k++)
		e->plain &= e->stage[k].own == 15 && e->stage[k].grey <= 1;
	return *least > *most ? 0 : e->moved ? 1 | 1 << 2 | 1 << 3 : 1;
}

/* the moved read of eight pixels (port_wideN_dots' steps for modes 17 and
   9), the stages it takes its vectors from in their registers; 0, with
   nothing counted: the read does not take these places */
static inline __attribute__((always_inline)) int PORT_W(even_move)(struct port_pixel_plan const *plan, struct port_pixel_state *state,
	unsigned band, wide_vec const *in, wide_vec (*s)[4])
{
	struct port_plan_texture const *t = &plan->textures[2];
	wide_vec vector[3], place[2], lod = port_w_splat(0.0f);
	PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[1]], state->dot_mappings[1], 0, vector);
	place[0] = PORT_W(dot)(&in[8 + 4 * 1], vector);
	/* (most often the same vector) */
	if (state->input_textures[2] != state->input_textures[1] || state->dot_mappings[2] != state->dot_mappings[1])
		PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[2]], state->dot_mappings[2], 0, vector);
	place[1] = PORT_W(dot)(&in[8 + 4 * 2], vector);
	if (!PORT_W(flat)(state, t, &state->samplers[2], t->level, place[0], place[1], &lod, (1 << PORT_WIDE_LANES) - 1, band, 2,
			s[PORT_REG_T0 + 2]))
		return 0;
	state->counts->dot_lookups += PORT_WIDE_LANES;
	return 1;
}

/* a part of eight texels, 2^24 times as large (PORT_W(weigh_large)) */
#define PORT_EVEN_NUMBER(words, part) ((wide_vec)PORT_W(even_number)(PORT_M(shuffle_epi8)((words), PORT_M(broadcastsi128_si256)( \
	_mm_load_si128(&port_wide_thrice[part])))))
static inline __attribute__((always_inline)) __m256 PORT_W(even_number)(__m256i thrice)
{
	__m256 n = PORT_M(cvtepi32_ps)(thrice);
	return PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
}

/* eight columns (the UNITth) of one of a stage's rows, weighed along the row */
static __attribute__((noinline)) void PORT_W(even_fill)(struct port_even_stage *stage, int which, long unit)
{
	int const *words = (int const *)(void const *)(stage->down.bits + (size_t)stage->of[which] * stage->down.pitch);
	int const *at = &stage->at[0][8 * unit], *beside = &stage->at[1][8 * unit];
	int part, own = stage->down.own;
	__m256i first, second;
	wide_vec a = (wide_vec)PORT_M(load_ps)(&stage->a[8 * unit]);
	stage->have[which][unit] = 1;
	if (stage->how[unit] == 0)
	{
		__m256i row = PORT_M(loadu_si256)((__m256i const *)(void const *)(words + at[0])), from = PORT_M(set1_epi32)(at[0]);
		first = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)at), from));
		second = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)beside), from));
	}
	else if (stage->how[unit] == 1)
	{
#define PORT_EVEN_TWO(k) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void const *)(words + at[k])), \
	(__m64 const *)(void const *)(words + at[k + 1]))
		__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(0)), PORT_EVEN_TWO(4), 1);
		__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(2)), PORT_EVEN_TWO(6), 1);
#undef PORT_EVEN_TWO
		first = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0x88));
		second = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0xdd));
	}
	else
	{
		first = PORT_M(setr_epi32)(words[at[0]], words[at[1]], words[at[2]], words[at[3]], words[at[4]], words[at[5]],
			words[at[6]], words[at[7]]);
		second = PORT_M(setr_epi32)(words[beside[0]], words[beside[1]], words[beside[2]], words[beside[3]], words[beside[4]],
			words[beside[5]], words[beside[6]], words[beside[7]]);
	}
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
		{
			wide_vec c0 = PORT_EVEN_NUMBER(first, part), c1 = PORT_EVEN_NUMBER(second, part);
			PORT_M(store_ps)(&stage->number[which][part][8 * unit], (__m256)(c0 + (c1 - c0) * a));
		}
}

/* row AT of a stage's texture into one of its two, nothing of it worked out yet */
static inline void PORT_W(even_row)(struct port_even_stage *stage, int which, long at)
{
	stage->of[which] = at;
	memset(stage->have[which], 0, sizeof(stage->have[which]));
}

/* a row of the pass: each stage's two rows of its texture, and the weight
   between them */
static __attribute__((noinline)) void PORT_W(even_between)(struct port_wide_even *e, long row)
{
	int k, n;
	wide_vec in[25];
	if (e->given)
		e->places(e->of, e->rows->stage[0].across.from, row, in);
	for (k = 0; k < e->stages; k++)
	{
		struct port_even_stage *stage = &e->rows->stage[k];
		float b;
		long at[2], last = stage->down.last;
		int top, bottom = -1;
		if (stage->down.given)
		{
			wide_vec weight;
			/* (any column: these do not change across it) */
			at[0] = PORT_W(floor)(PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0) + 1], stage->down.scale,
				stage->across.linear), &weight)[0];
			b = stage->across.linear ? weight[0] : 0.0f;
		}
		else
		{
			float place = stage->down.y + stage->down.step * (float)row;
			at[0] = (long)place;
			at[0] -= (float)at[0] > place;
			b = stage->across.linear ? place - (float)at[0] : 0.0f;
		}
		at[1] = at[0] + 1;
		for (n = 0; n < 2; n++)
		{
			at[n] &= stage->down.wrap;
			at[n] = at[n] < 0 ? 0 : at[n] > last ? last : at[n];
		}
		top = stage->of[1] == at[0];
		if (stage->of[top] != at[0])
		{
			/* (not over the one the second row is in) */
			top = b > 0.0f && stage->of[0] == at[1];
			PORT_W(even_row)(stage, top, at[0]);
		}
		if (b > 0.0f)
		{
			bottom = at[1] == at[0] ? top : !top;
			if (stage->of[bottom] != at[1])
				PORT_W(even_row)(stage, bottom, at[1]);
		}
		e->between[k].top = top;
		e->between[k].bottom = bottom;
		e->between[k].b = b;
	}
}

/* eight pixels' colours, from COLUMN of ROW on; IN: the two colours, the
   fog and the coordinates of a moved read's stages as PORT_W(span)'s, where
   the draw reads them. 0: the longer way has to give them */
int PORT_W(even_shade)(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, long column, long row,
	void const *inputs, void *colours)
{
	struct port_wide_even *e = &port_wide_evens[band];
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s, c[PORT_EVEN_TEXELS][4];
	wide_vec const *in = (wide_vec const *)inputs;
	__m256 const small = PORT_M(set1_ps)(PORT_WIDE_SMALL);
	int k, part;
	if (row != e->row)
	{
		if (e->scaled)
			PORT_W(even_between)(e, row);
		for (k = 0; k < e->texels; k++)
		{
			long y = row + e->texel[k].y, last = e->texel[k].last;
			y = !e->texel[k].hold ? y & last : y < 0 ? 0 : y > last ? last : y;
			e->texel[k].at = (uint32_t const *)(void const *)(e->texel[k].bits + (size_t)y * e->texel[k].pitch) + e->texel[k].x;
		}
		e->row = row;
	}
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
	if (e->scaled)
	{
		for (k = 0; k < e->stages; k++)
		{
			struct port_even_stage *stage = &e->rows->stage[k];
			wide_vec *out = s[e->stage[k].slot], b = port_w_splat(e->between[k].b);
			int own = e->stage[k].own, top = e->between[k].top, bottom = e->between[k].bottom;
			long at = column - stage->across.from, unit;
			/* (a group may lie over two eights) */
			for (unit = at >> 3; unit <= (at + 7) >> 3; unit++)
			{
				if (!stage->have[top][unit])
					PORT_W(even_fill)(stage, top, unit);
				if (bottom >= 0 && !stage->have[bottom][unit])
					PORT_W(even_fill)(stage, bottom, unit);
			}
			for (part = 0; part < 4; part++)
				if ((own >> part) & 1)
				{
					wide_vec along = (wide_vec)PORT_M(loadu_ps)(&stage->number[top][part][at]);
					if (bottom >= 0)
						along = along + ((wide_vec)PORT_M(loadu_ps)(&stage->number[bottom][part][at]) - along) * b;
					out[part] = along * (wide_vec)small;
				}
			/* (a grey's other parts: the program reads the first) */
		}
		goto made;
	}
	if (e->plain)
	{
		/* every stage's four parts, as most passes read them: the same sums
		   with nothing asked at each part */
		for (k = 0; k < e->texels; k++)
			if (e->texel[k].parts)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
				c[k][0] = PORT_EVEN_NUMBER(words, 0);
				c[k][1] = PORT_EVEN_NUMBER(words, 1);
				c[k][2] = PORT_EVEN_NUMBER(words, 2);
				c[k][3] = PORT_EVEN_NUMBER(words, 3);
			}
		for (k = 0; k < e->stages; k++)
		{
			wide_vec *out = s[e->stage[k].slot];
			if (!e->stage[k].weighed)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
				out[0] = PORT_EVEN_NUMBER(words, 0) * (wide_vec)small;
				out[1] = PORT_EVEN_NUMBER(words, 1) * (wide_vec)small;
				out[2] = PORT_EVEN_NUMBER(words, 2) * (wide_vec)small;
				out[3] = PORT_EVEN_NUMBER(words, 3) * (wide_vec)small;
			}
			else
			{
				wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
					*c3 = c[e->stage[k].from[3]];
				wide_vec a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
#pragma clang loop unroll(full)
				for (part = 0; part < 4; part++)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
			}
		}
		goto made;
	}
	for (k = 0; k < e->texels; k++)
	{
		__m256i words;
		if (!e->texel[k].parts)
			continue;
		words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
		for (part = 0; part < 4; part++)
			if ((e->texel[k].parts >> part) & 1)
				c[k][part] = PORT_EVEN_NUMBER(words, part);
	}
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot], a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
		wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
			*c3 = c[e->stage[k].from[3]];
		if (!e->stage[k].weighed)
		{
			/* (one texel a pixel: straight to the register) */
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
					out[part] = PORT_EVEN_NUMBER(words, part) * (wide_vec)small;
		}
		else
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
	}
made:
	if (e->moved && !PORT_W(even_move)(plan, state, band, in, s))
		return 0;
	state->counts->shaded += PORT_WIDE_LANES;
	if (PORT_W(has_program)(plan))
	{
		PORT_W(program)(plan, s, colours);
		return 1;
	}
	/* (what the wide code knows by itself, the combiners for four read: a
	   grey's other parts, an alpha of 1, a texture of one colour) */
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot];
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
		if (plan->textures[e->stage[k].slot - PORT_REG_T0].alpha_one)
			out[3] = port_w_splat(1.0f);
	}
	for (k = 0; plan->alike >> k; k++)
		if (plan->alike >> k & 1)
			for (part = 0; part < 4; part++)
				s[PORT_REG_T0 + k][part] = port_w_splat(plan->alike_value[k][part]);
	PORT_W(combine)(plan, band, s, (wide_vec *)colours);
	return 1;
}
#undef PORT_EVEN_NUMBER
#endif
