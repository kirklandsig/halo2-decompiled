/* port/graphics/graphics_pixel_lanes_reads.h: fetch and filter texels for a
   span of pixels. Each lane can read a different texture level.
   graphics_pixel_lanes.h includes this file once per vector form.

   Start with PORT_W(sample_of) near the end. It chooses the levels
   and filters for each lane and blends between levels. PORT_W(level)
   samples one level per lane. It filters across rows, between rows
   and, for a volume, between slices.

   The eight-lane helpers at the top read compressed blocks, cached
   levels, swizzled memory and rows of texels when all lanes share one
   level. They mostly serve PORT_W(flat) in graphics_pixel_lanes_flat.h.
   Two of them also serve the general reader below. PORT_W(level) calls
   PORT_W(words_of), which calls PORT_W(beside) directly or reaches
   PORT_W(fetch_swizzled) through a reader that PORT_W(fetch_of) returns. */

#if PORT_WIDE_LANES == 8
struct PORT_W(block_bounds)
{
	int left, right, top, bottom;
};

/* Find the rectangle of blocks touched by either column and either row of each lane. */
PORT_W_INLINE struct PORT_W(block_bounds) PORT_W(find_blocks)(__m256i const span[4])
{
	int __attribute__((aligned(16))) bounds[4];
	__m256i one = PORT_M(set1_epi32)(1), all, x[2], y[2];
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
	return (struct PORT_W(block_bounds)){ bounds[0], ~bounds[1], bounds[2], ~bounds[3] };
}

/* Move the tile's window (left and top in struct port_wide_tile) so that
   it covers the blocks of BOX.
   Center the window on a new level or move just the axes that no longer fit.
   Only blocks in the overlap on the same level remain valid. */
PORT_W_INLINE void PORT_W(shift_read_area)(struct port_wide_tile *p, struct port_plan_level const *l,
	struct PORT_W(block_bounds) box)
{
	int left = box.left, right = box.right, top = box.top, bottom = box.bottom, k;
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
}

/* Check the missing blocks in each requested row and decode any whose bytes or format changed. */
PORT_W_INLINE void PORT_W(fill_blocks)(struct port_wide_tile *p, struct port_plan_level const *l,
	int kind, __m256i const span[4], struct PORT_W(block_bounds) box)
{
	DWORD across = l->wrap_u >> 2, down = l->wrap_v >> 2, block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	__m256i columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1), bits;
	int row;
#ifdef PORT_WIDE_HALVES
	__m256i x[2];
	x[0] = PORT_M(and_si256)(span[0], columns);
	x[1] = PORT_M(and_si256)(span[1], columns);
	bits = port_halves_bothi(_mm_or_si128(port_halves_bit(port_halves_lowi(x[0])), port_halves_bit(port_halves_lowi(x[1]))),
		_mm_or_si128(port_halves_bit(port_halves_highi(x[0])), port_halves_bit(port_halves_highi(x[1]))));
#else
	__m256i one = PORT_M(set1_epi32)(1);
	bits = PORT_M(or_si256)(PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[0], columns)),
		PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[1], columns)));
#endif
	for (row = box.top; row <= box.bottom; row++)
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
}

/* Ensure the tile holds the compressed blocks needed by eight pixels
   of one level. SPAN gives two block columns and two block rows per
   lane, before wrapping. Move the window as needed, keeping valid bits
   where the old and new windows overlap on the same level. Check the
   remaining blocks against their stored bytes and decode any that differ.
   Return 0 if the span is too wide or too tall for the window. */
__attribute__((noinline)) static int PORT_W(tile_have)(struct port_wide_tile *p,
	struct port_plan_level const *l, int kind, __m256i const span[4])
{
	struct PORT_W(block_bounds) box = PORT_W(find_blocks)(span);
	/* Block coordinates are texel coordinates divided by four, so these differences fit. */
	if (box.right - box.left >= PORT_WIDE_TILE_COLUMNS || box.bottom - box.top >= PORT_WIDE_TILE_ROWS)
		return 0;
	PORT_W(shift_read_area)(p, l, box);
	PORT_W(fill_blocks)(p, l, kind, span, box);
	return 1;
}

#ifdef PORT_WIDE_HALVES
/* Build a byte shuffle mask. The low two bits of each AT value select
   one of the four row words in the tile's validity mask. */
static inline __attribute__((always_inline)) __m128i PORT_W(row_picks)(__m128i at)
{
	at = _mm_shuffle_epi8(_mm_slli_epi32(_mm_and_si128(at, _mm_set1_epi32(3)), 2),
		_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
	return _mm_add_epi8(at, _mm_set1_epi32(0x03020100));
}
#endif

/* Load the two adjacent texels at each offset and group them by corner.
   Each load reads four words. The caller must provide two extra readable
   words after each even lane's pair and before each odd lane's pair.
   Keep both rows of offsets in memory so the compiler loads each offset
   directly instead of extracting it from a vector in two steps. */
PORT_W_INLINE void PORT_W(load_pairs)(uint32_t const *texels, int (*offsets)[2][8], __m256 words[4])
{
	int row;
	__asm__ volatile("" : "+m"(*offsets));
	for (row = 0; row < 2; row++)
	{
		int const *f = (*offsets)[row];
#define PORT_WIDE_PAIRS(a, b) _mm_shuffle_ps(_mm_loadu_ps((float const *)(void const *)(texels + f[a])), \
	_mm_loadu_ps((float const *)(void const *)(texels + f[b] - 2)), _MM_SHUFFLE(3, 2, 1, 0))
		__m256 first = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(0, 1)), PORT_WIDE_PAIRS(4, 5), 1);
		__m256 second = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(2, 3)), PORT_WIDE_PAIRS(6, 7), 1);
#undef PORT_WIDE_PAIRS
		words[2 * row] = PORT_M(shuffle_ps)(first, second, 0x88);
		words[2 * row + 1] = PORT_M(shuffle_ps)(first, second, 0xdd);
	}
}

/* Read four texels per pixel from the tile for eight pixels at one level.
   Return 1 with one vector per corner in WORDS, in the order (X0, Y0),
   (X1, Y0), (X0, Y1), (X1, Y1). Return 0 if the tile cannot hold all
   the blocks the span needs.

   X0 and X1 are columns. Y0 and Y1 are rows. Where the level wraps,
   these coordinates continue past its edge. The tile keeps adjacent
   columns together even across blocks, so each pixel needs only two
   loads. When the edge holds X1 at X0, the load still reads the next
   texel. The caller gives that texel zero weight. */
static inline __attribute__((always_inline)) int PORT_W(blocks_beside)(struct port_plan_level const *l,
	int kind, struct port_wide_tile *p, __m256i x0, __m256i x1, __m256i y0, __m256i y1, __m256 words[4])
{
	__m256i span[4], valid, away, row_offsets, one = PORT_M(set1_epi32)(1);
	__m256i column, row_mask, row_length, columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1);
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = p->texels[0];
	span[0] = PORT_M(srai_epi32)(x0, 2);
	span[1] = PORT_M(srai_epi32)(x1, 2);
	span[2] = PORT_M(srai_epi32)(y0, 2);
	span[3] = PORT_M(srai_epi32)(y1, 2);
	away = PORT_M(set1_epi32)(p->left);
	away = PORT_M(andnot_si256)(columns, PORT_M(or_si256)(PORT_M(sub_epi32)(span[0], away), PORT_M(sub_epi32)(span[1], away)));
	row_offsets = PORT_M(set1_epi32)(p->top);
	row_offsets = PORT_M(or_si256)(PORT_M(sub_epi32)(span[2], row_offsets), PORT_M(sub_epi32)(span[3], row_offsets));
	away = PORT_M(or_si256)(away, PORT_M(andnot_si256)(PORT_M(set1_epi32)(PORT_WIDE_TILE_ROWS - 1), row_offsets));
	/* the bits of each pixel's blocks: its two rows' words, at its two
	   columns (the permute reads its row's two low bits) */
#ifdef PORT_WIDE_HALVES
	{
		/* This form cannot shift each lane by its own count. Make the bits
		   of the two columns instead and keep those that the rows' words
		   lack. VALID then holds the missing bits. It is 0 if the tile has
		   every block. */
		__m128i const held = _mm_load_si128((__m128i const *)(void const *)p->valid);
		__m128i const both[2] = { port_halves_lowi(columns), port_halves_highi(columns) };
		__m128i lost[2];
		int row;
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
	row_mask = PORT_M(set1_epi32)(4 * PORT_WIDE_TILE_ROWS - 1);
	row_length = PORT_M(set1_epi32)(PORT_WIDE_TILE_ROW);
	/* Find each pair's first texel from its column and its row
	   within the tile. */
	PORT_M(store_si256)((__m256i *)(void *)from[0],
		PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y0, row_mask), row_length), column));
	PORT_M(store_si256)((__m256i *)(void *)from[1],
		PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y1, row_mask), row_length), column));
	PORT_W(load_pairs)(texels, &from, words);
	return 1;
}

/* Form the column or row part of eight swizzled texel addresses.
   Put the low column bits in even bit positions and the low row bits
   in odd positions. A table of 16 entries spreads four bits at a time.
   This gives the same result as port_wide_spread, which looks up
   up to 12 bits at once. Put the remaining bits above them. */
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

/* Read four texels for each of eight pixels from one swizzled level into T
   as 32-bit color words. The result is that of port_wide_fetch_swizzled.
   Find all the offsets at once. Then read each pixel's four texels and
   expand them to words together. P8 and ARGB4444 texels go through
   port_wide_word one by one. */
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
		case PORT_TEXEL_PAIR: four = _mm_or_si128(four, _mm_slli_epi32(four, 16)); break;
		default: break;
		}
		_mm_store_si128((__m128i *)(void *)t[lane], four);
	}
}

/* Read four texels per pixel from a cached level, one vector per corner in
   WORDS as in PORT_W(blocks_beside). The columns are X0 and the ones after
   them. The rows are Y0 and Y1. X0, Y0 and Y1 must lie inside the level.
   Each cached row repeats its first texel after the last. */
static inline __attribute__((always_inline)) void PORT_W(kept_beside)(struct port_kept_level const *k,
	__m256i x0, __m256i y0, __m256i y1, __m256 words[4])
{
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = k->texels;
	__m256i by = PORT_M(set1_epi32)((int)k->row);
	/* (a row's number and a row's length fit 16 bits with their signs) */
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(add_epi32)(PORT_M(madd_epi16)(y0, by), x0));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(add_epi32)(PORT_M(madd_epi16)(y1, by), x0));
	PORT_W(load_pairs)(texels, &from, words);
}

/* Read pairs of texels from a cached level for eight lanes.
   All lanes must share Y0 and share Y1. The run of eight starts at
   the smaller of the first columns of lanes 0 and 7. Every lane's
   first column must lie in that run. Return 0 if either test fails.

   Load two overlapping runs per row, one for each column of the pairs,
   then shuffle into lane order and return 1. The level has 32 spare
   texels after its last row for loads near the end. */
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

/* Return one texel per lane from a cached level at the eight
   pairs of coordinates X and Y. */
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

/* Return eight texels from a swizzled level as 32-bit words.
   PLACES gives offsets in texels. If PAIRS is set, repeat each
   two-byte texel in both halves of its word. Otherwise read 32-bit
   colors, look up palette entries or expand gray values. */
static inline __attribute__((always_inline)) __m256 PORT_W(texels_at)(struct port_sampler const *s,
	int pairs, __m256i places)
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
#define PORT_WIDE_PAIR_AT(lane) port_wide_word(s, PORT_TEXEL_PAIR, bits + 2 * (size_t)at[lane])
	if (pairs)
		return PORT_M(castsi256_ps)(PORT_WIDE_EACH(PORT_WIDE_PAIR_AT));
	switch (s->kind)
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
#undef PORT_WIDE_PAIR_AT
	return PORT_M(castsi256_ps)(words);
}

/* Use the eight-pixel swizzled reader when all lanes read four texels
   from the same uncached level (how == 2). Otherwise use the general
   reader for this format. */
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
PORT_WIDE_SWIZZLED_EIGHT(pair, PORT_TEXEL_PAIR)

static port_wide_fetch PORT_W(fetch_of)(int read, int kind)
{
	if (read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (port_wide_kind(kind))
	{
	case PORT_TEXEL_ARGB8888: return PORT_W(swizzled_argb8888);
	case PORT_TEXEL_XRGB8888: return PORT_W(swizzled_xrgb8888);
	case PORT_TEXEL_ARGB4444: return PORT_W(swizzled_argb4444);
	case PORT_TEXEL_Y8: return PORT_W(swizzled_y8);
	case PORT_TEXEL_AY8: return PORT_W(swizzled_ay8);
	case PORT_TEXEL_A8: return PORT_W(swizzled_a8);
	case PORT_TEXEL_A8Y8: return PORT_W(swizzled_a8y8);
	case PORT_TEXEL_P8: return PORT_W(swizzled_p8);
	case PORT_TEXEL_PAIR: return PORT_W(swizzled_pair);
	default: return NULL;
	}
}

/* Read a level stored in rows of 32-bit texels. All lanes must share
   the first row and, for linear filtering, the second. Each set of
   columns (X0 and X1) must fit in its own run of eight within the row.
   One load and shuffle per corner gives WORDS in lane order. POINT
   needs only the first corner. Return 0 if the span does not fit. */
static inline __attribute__((always_inline)) int PORT_W(beside)(struct port_plan_level const *l,
	__m256i x0, __m256i x1, __m256i y0, __m256i y1, int point, int rows_words, wide_vec words[4])
{
	__m256i base, away, base1, all = PORT_M(set1_epi32)(rows_words == PORT_ROWS_OPAQUE ? (int)0xff000000u : 0);
	int last = l->limits_and_wrap_w[0] - 7, from = ((wide_ivec)x0)[0], to = ((wide_ivec)x0)[7], from1 = 0;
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

/* ---- one level per lane ---- */

/* Where the lanes read their levels, an axis (across, down, deep) at a time. A flat read has two axes. */
struct PORT_W(spots)
{
	wide_vec at[3];               /* the coordinates in texels */
	wide_vec past[3];             /* how far they lie past the first texel: the weights */
	wide_ivec first[3];           /* the first texel */
	wide_ivec wrap[3], last[3];   /* what a texel's place is and'ed with, and the level's last texel */
};

/* Scale each lane's coordinates to texels and find each axis' wrap and last texel. When all lanes share a level
   (SAME), its numbers are broadcast instead of loaded per lane. */
PORT_W_INLINE void PORT_W(in_texels)(struct port_plan_level const *const levels[], int same, int volume,
	struct PORT_W(spots) *spot)
{
	struct port_plan_level const *l = levels[0];
	if (same)
	{
		spot->at[0] *= port_w_splat(l->scale_and_wrap[0]);
		spot->at[1] *= port_w_splat(l->scale_and_wrap[1]);
		spot->wrap[0] = port_w_splati(l->wrap_u);
		spot->wrap[1] = port_w_splati(l->wrap_v);
		spot->last[0] = port_w_splati(l->limits_and_wrap_w[0]);
		spot->last[1] = port_w_splati(l->limits_and_wrap_w[1]);
		if (volume)
		{
			spot->at[2] *= port_w_splat(l->depth_scale[0]);
			spot->last[2] = port_w_splati(l->limits_and_wrap_w[2]);
			spot->wrap[2] = port_w_splati(l->limits_and_wrap_w[3]);
		}
	}
	else
	{
		wide_vec n[4];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, scale_and_wrap), n);
		spot->at[0] *= n[0];
		spot->at[1] *= n[1];
		spot->wrap[0] = (wide_ivec)n[2];
		spot->wrap[1] = (wide_ivec)n[3];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, limits_and_wrap_w), n);
		spot->last[0] = (wide_ivec)n[0];
		spot->last[1] = (wide_ivec)n[1];
		if (volume)
		{
			spot->last[2] = (wide_ivec)n[2];
			spot->wrap[2] = (wide_ivec)n[3];
			PORT_W(turn)(levels, offsetof(struct port_plan_level, depth_scale), n);
			spot->at[2] *= n[0];
		}
	}
}

/* Find each lane's first texel and its weights. For lanes marked in LINEAR and LINEAR_BITS,
   subtract half a texel from each coordinate before finding the first texel and testing the range.
   Other lanes give their neighbors no weight. Return a bit for each lane where any value tested
   is NaN or at least MOST away from zero. These lanes need separate reads. SPOT keeps the original
   coordinates because separate reads apply the half texel themselves. */
PORT_W_INLINE int PORT_W(first_texels)(struct port_plan_texture const *t, wide_ivec linear, int linear_bits, int volume,
	struct PORT_W(spots) *spot)
{
	/* PORT_W(floor) works well beyond 2^23, where every float is whole. */
	wide_vec const most = port_w_splat(volume || (t->edges & 4) ? 8388608.0f :
		PORT_WIDE_LANES == 8 ? __builtin_inff() : 2147483648.0f);
	wide_vec const half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
	wide_ivec inside = port_w_splati(-1);
	int axis;
	for (axis = 0; axis < 2 + volume; axis++)
	{
		wide_vec const from = linear_bits ? spot->at[axis] - half : spot->at[axis];
		inside &= (wide_vec)((wide_ivec)from & 0x7fffffff) < most;
		/* The low bits wrap a power-of-two size. */
		spot->first[axis] = PORT_W(floor)(from, &spot->past[axis]) & spot->wrap[axis];
		if (linear_bits != PORT_W_ALL)
			spot->past[axis] = (wide_vec)((wide_ivec)spot->past[axis] & linear);
	}
	return port_w_bits(inside) ^ PORT_W_ALL;
}

/* Find the texels' places in a level without a border: wrapped (PORT_W(first_texels)), or held at the level's edges.
   Any valid place will do for a lane whose separate read replaces the result. */
PORT_W_INLINE void PORT_W(places_held)(struct PORT_W(spots) const *spot, int volume, struct port_wide_places *at)
{
	DWORD *const first[3] = { at->x0, at->y0, at->z0 }, *const next[3] = { at->x1, at->y1, at->z1 };
	int axis;
	for (axis = 0; axis < 2 + volume; axis++)
	{
		*(wide_ivec *)first[axis] = PORT_W(hold)(spot->first[axis], spot->last[axis]);
		*(wide_ivec *)next[axis] = PORT_W(hold)((spot->first[axis] + 1) & spot->wrap[axis], spot->last[axis]);
	}
}

/* Find safe texel positions in a level with a border and mark the
   corners that need the border color. CORNER_MASK gives PORT_W(border_in)
   a mask of lanes for each corner. The first four masks cover the
   first slice and the next four cover a volume's second slice.
   Return a bit for each lane with any corner past a border.
   Set a bit in NOTHING for each lane that needs no texel. When
   WEIGHS_ANY is zero, only the first corner needs to be past a border.
   Otherwise all the lane's corners must be past a border. */
PORT_W_INLINE int PORT_W(places_bordered)(struct PORT_W(spots) const *spot, int edges, int volume, int weighs_any,
	struct port_wide_places *at, wide_ivec corner_mask[8], int *nothing)
{
	DWORD *const places[3][2] = { { at->x0, at->x1 }, { at->y0, at->y1 }, { at->z0, at->z1 } };
	wide_ivec out_of[3][2], any, all;
	int axis, part;
	for (axis = 0; axis < 2 + volume; axis++)
	{
		wide_ivec const on = port_w_splati(-(axis == 2 ? edges >> 3 : edges >> axis & 1));
		for (part = 0; part < 2; part++)
		{
			wide_ivec const to = (spot->first[axis] + part) & spot->wrap[axis], held = PORT_W(hold)(to, spot->last[axis]);
			*(wide_ivec *)places[axis][part] = held;
			out_of[axis][part] = (held != to) & on;
		}
	}
	for (part = 0; part < 4; part++)
		corner_mask[part] = out_of[0][part & 1] | out_of[1][part >> 1];
	any = corner_mask[0] | corner_mask[1] | corner_mask[2] | corner_mask[3];
	all = corner_mask[0] & corner_mask[1] & corner_mask[2] & corner_mask[3];
	if (volume)
	{
		for (part = 0; part < 4; part++)
		{
			corner_mask[4 + part] = corner_mask[part] | out_of[2][1];
			corner_mask[part] |= out_of[2][0];
		}
		any |= out_of[2][0] | out_of[2][1];
		all |= out_of[2][0] & out_of[2][1];
	}
	*nothing = port_w_bits(weighs_any ? all : corner_mask[0]);
	return port_w_bits(any);
}

/* Find texel positions for mirrored wrapping or a size that is not
   a power of two. Only lanes that reach an edge need the full address
   calculation. The others keep their positions. port_wide_edges gives
   ODD lanes position 0 because they are read separately.
   Return eight bits per lane, one for each corner that takes the border
   color. The first four bits cover the first slice. */
PORT_W_INLINE unsigned long long PORT_W(places_by_lane)(struct port_plan_level const *const levels[],
	struct PORT_W(spots) const *spot, int volume, int odd, struct port_wide_places *at)
{
	DWORD *const first[3] = { at->x0, at->y0, at->z0 }, *const next[3] = { at->x1, at->y1, at->z1 };
	wide_ivec inside = port_w_splati(-1);
	int axis, out_of;
	for (axis = 0; axis < 2 + volume; axis++)
	{
		*(wide_ivec *)first[axis] = spot->first[axis];
		*(wide_ivec *)next[axis] = spot->first[axis] + 1;
		inside &= (spot->first[axis] > -1) & (spot->first[axis] < spot->last[axis]);
	}
	out_of = port_w_bits(inside) ^ PORT_W_ALL;
	return out_of | odd ? port_wide_edges(levels, at, (unsigned)(out_of | odd), (unsigned)odd, volume) : 0;
}

/* Fetch the lanes' texels at their places, one vector per corner in WORDS. The eight-lane row reader fills WORDS
   directly; the others group the texels by lane in TEXELS first. A volume's second slice stays there, from
   PORT_WIDE_MOST_LANES on. BORDER has port_wide_edges' bits. */
PORT_W_INLINE void PORT_W(words_of)(struct port_wide_read const *r, struct port_plan_level const *const levels[],
	int same, int volume, struct port_wide_places const *at, int weighs_any, unsigned long long border,
	uint32_t texels[][4], wide_vec words[4])
{
	struct port_plan_texture const *t = r->texture;
	int bit;
#if PORT_WIDE_LANES == 8
	if (!volume && same && t->rows_words && PORT_W(beside)(levels[0], *(__m256i const *)(void const *)at->x0,
			*(__m256i const *)(void const *)at->x1, *(__m256i const *)(void const *)at->y0,
			*(__m256i const *)(void const *)at->y1, !weighs_any, t->rows_words, words))
		return;
#endif
	if (volume)
		t->fetch_volume(t, levels, at, !weighs_any, texels, PORT_WIDE_LANES);
	else
		t->fetch(levels, at, !weighs_any | same << 1, r->tiles, texels, PORT_WIDE_LANES);
	/* port_wide_edges packs eight border bits per lane. The low two
	   bits of the bit index select the corner and bit 2 selects the slice. */
	if (__builtin_expect(border != 0, 0))
		for (bit = 0; bit < 8 * PORT_WIDE_LANES; bit++)
			if ((border >> bit) & 1)
				texels[(bit >> 3) + (bit & 4 ? PORT_WIDE_MOST_LANES : 0)][bit & 3] = levels[bit >> 3]->s.border;
	PORT_W(turn_texels)((uint32_t const (*)[4])texels, words);
}

/* Put the border's word in place of a slice's masked corners (PORT_W(places_bordered)). */
PORT_W_INLINE void PORT_W(border_in)(wide_vec words[4], wide_ivec const corner_mask[4], DWORD border)
{
	int part;
	for (part = 0; part < 4; part++)
		words[part] = (wide_vec)(((wide_ivec)words[part] & ~corner_mask[part]) |
			(port_w_splati((int)border) & corner_mask[part]));
}

/* Split one word per lane into its four parts. SIGNS marks the signed ones. */
PORT_W_INLINE void PORT_W(parts_of)(wide_ivec word, int signs, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		out[part] = PORT_W(part_of)(word, part, signs);
}

/* The lanes' values from their corners' WORDS: all four weighed, or the first one's when no lane filters. */
PORT_W_INLINE void PORT_W(values_of)(struct port_plan_texture const *t, wide_vec const words[4],
	struct PORT_W(spots) const *spot, int weighs_any, int signs, wide_vec out[4])
{
	if (weighs_any)
		PORT_W(weigh)(t, words, spot->past[0], spot->past[1], signs, out);
	else
		PORT_W(parts_of)((wide_ivec)words[0], signs, out);
}

/* Read the lanes of ODD, each by itself. */
PORT_W_INLINE void PORT_W(level_alone)(struct port_plan_level const *const levels[], struct PORT_W(spots) const *spot,
	int odd, int linear_bits, int volume, wide_vec out[4])
{
	int lane, part;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		if (odd & (1 << lane))
		{
			struct port_plan_level const *own = levels[lane];
			float const u = spot->at[0][lane], v = spot->at[1][lane];
			int const weighs = (linear_bits >> lane) & 1;
			float got[4];
			if (volume)
				port_sample3(&own->s, u, v, spot->at[2][lane], weighs, got);
			else
				port_sample(&own->s, u, v, weighs, got);
			for (part = 0; part < 4; part++)
				out[part][lane] = got[part];
		}
}

/* Sample one level per lane into OUT, one vector per needed color channel.
   U and V are fractions of the level's size or distances in texels.
   W is a fraction of the volume's depth. LINEAR and LINEAR_BITS mark
   the same lanes, as a vector mask and a bit set. These lanes filter
   four texels, or eight across two slices for a volume. The others
   take the nearest texel. Return a bit for each lane that fails the
   range test in PORT_W(first_texels). Reading all lanes separately
   because the texture has no vector reader sets no extra bits. */
PORT_W_INLINE int PORT_W(level)(struct port_wide_read const *r, struct port_plan_level const *const levels[],
	wide_vec u, wide_vec v, wide_vec w, wide_ivec linear, int linear_bits, wide_vec out[4], int volume)
{
	struct port_plan_texture const *t = r->texture;
	struct PORT_W(spots) spot;
	struct port_wide_places at;
	uint32_t __attribute__((aligned(32))) texels[2 * PORT_WIDE_MOST_LANES][4];
	DWORD const border_word = levels[0]->s.border;
	unsigned long long border = 0;
	wide_ivec corner_mask[8];
	wide_vec words[4], next[4];
	int odd, part, lane, same, border_lanes = 0, nothing = 0, weighs_any = linear_bits;
	size_t differ = 0;
	for (lane = 1; lane < PORT_WIDE_LANES; lane++)
		differ |= (size_t)levels[lane] ^ (size_t)levels[0];
	same = !differ;
	spot.at[0] = u;
	spot.at[1] = v;
	spot.at[2] = w;
	PORT_W(in_texels)(levels, same, volume, &spot);
	odd = PORT_W(first_texels)(t, linear, linear_bits, volume, &spot);
	if (__builtin_expect(t->apart, 0))
	{
		PORT_W(level_alone)(levels, &spot, PORT_W_ALL, linear_bits, volume, out);
		return odd;
	}
	/* A pixel-for-pixel copy lands on texel centers. If every weight
	   is zero, fetch only the first texel. Test only the 32-bit rows
	   these copies use to spare other meshes the cost. Separate reads
	   still use LINEAR_BITS and weigh all four texels when requested. */
	if (!volume && t->rows_words && weighs_any &&
		PORT_W(none)((wide_vec)((wide_ivec)spot.past[0] | (wide_ivec)spot.past[1])))
		weighs_any = 0;
	if (__builtin_expect(!t->edges, 1))
		PORT_W(places_held)(&spot, volume, &at);
	else if (!(t->edges & 4))
		border_lanes = PORT_W(places_bordered)(&spot, t->edges, volume, weighs_any, &at, corner_mask, &nothing);
	else
		border = PORT_W(places_by_lane)(levels, &spot, volume, odd, &at);
	/* Skip the fetch if every corner we need is border. Blending
	   identical border colors gives that same color. */
	if (border_lanes && (nothing | odd) == PORT_W_ALL)
		PORT_W(parts_of)(port_w_splati((int)border_word), 0, out);
	else
	{
		PORT_W(words_of)(r, levels, same, volume, &at, weighs_any, border, texels, words);
		if (border_lanes)
			PORT_W(border_in)(words, corner_mask, border_word);
		/* (asked once here, not at every part: hardly a texture has signed parts) */
		if (__builtin_expect(t->signs, 0))
			PORT_W(values_of)(t, (wide_vec const *)words, &spot, weighs_any, t->signs, out);
		else
			PORT_W(values_of)(t, (wide_vec const *)words, &spot, weighs_any, 0, out);
		if (volume && weighs_any)
		{
			/* Filter the second slice too and blend the two by the depth's weight. */
			PORT_W(turn_texels)((uint32_t const (*)[4])texels + PORT_WIDE_MOST_LANES, words);
			if (border_lanes)
				PORT_W(border_in)(words, corner_mask + 4, border_word);
			PORT_W(weigh)(t, (wide_vec const *)words, spot.past[0], spot.past[1], 0, next);
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					out[part] = out[part] + (next[part] - out[part]) * spot.past[2];
			for (part = 1; part < t->grey; part++)
				out[part] = out[0];
		}
	}
	/* Replace just the lanes outside the vector reader's range. */
	if (__builtin_expect(odd, 0))
		PORT_W(level_alone)(levels, &spot, odd, linear_bits, volume, out);
	return odd;
}

struct PORT_W(level_filter)
{
	wide_ivec linear, first;
	wide_vec rest;
	int linear_bits;
};

/* Choose the filter, first level and weight of the next level for each lane.
   Return 0 when every lane magnifies and the caller can use level 0 directly.
   F then holds the filter alone. Its first levels and weights are not set. */
PORT_W_INLINE int PORT_W(choose_filter)(struct port_sampler const *s, wide_vec lod, struct PORT_W(level_filter) *f)
{
	wide_ivec minified = lod > port_w_splat(0.0f), none = port_w_splati(0), last;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	if (!bits)
	{
		f->linear = mag ? port_w_splati(-1) : none;
		f->linear_bits = mag ? PORT_W_ALL : 0;
		return 0;
	}
	f->linear = (min ? minified : none) | (mag ? ~minified : none);
	f->linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	f->first = port_w_whole(lod);
	last = port_w_splati(s->mip_levels - 1);
	/* The last level has no successor. */
	f->rest = s->mip_filter == D3DTEXF_LINEAR ?
		(wide_vec)((wide_ivec)(lod - port_w_float(f->first)) & (f->first < last)) : port_w_splat(0.0f);
#if PORT_WIDE_LANES == 8
	f->first = (wide_ivec)PORT_M(min_epi32)((__m256i)f->first, (__m256i)last);
#else
	f->first = (f->first & (f->first < last)) | (last & ~(f->first < last));
#endif
	return 1;
}

/* Select each lane's filter and mip levels from LOD. BASE points to
   level 0 of each lane's texture or cube face. Blend the next level
   where the mip filter calls for it. Only LIVE lanes count toward
   the statistics. Return a bit for each lane whose coordinates fall
   outside the vector reader's range at either level. Reading all lanes
   separately because the texture has no vector reader does not itself
   set these bits. A flat read ignores W, so PORT_W(sample) passes V twice. */
PORT_W_INLINE int PORT_W(sample_of)(struct port_wide_read const *r, struct port_plan_level const *const base[],
	wide_vec u, wide_vec v, wide_vec w, wide_vec lod, int live, wide_vec out[4], int volume)
{
	struct port_plan_texture const *t = r->texture;
	struct PORT_W(level_filter) filter;
	int weighed, part, lane, odd;
	struct port_plan_level const *levels[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) at[PORT_WIDE_LANES];
	if (!PORT_W(choose_filter)(r->sampler, lod, &filter))
		return PORT_W(level)(r, base, u, v, w, filter.linear, filter.linear_bits, out, volume);
	*(wide_ivec *)at = filter.first;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		levels[lane] = base[lane] + at[lane];
	odd = PORT_W(level)(r, levels, u, v, w, filter.linear, filter.linear_bits, out, volume);
	weighed = port_w_bits(filter.rest > port_w_splat(0.0f));
	if (weighed)
	{
		wide_vec next[4];
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			levels[lane] += (weighed >> lane) & 1;
		odd |= PORT_W(level)(r, levels, u, v, w, filter.linear, filter.linear_bits, next, volume);
		for (part = 0; part < 4; part++)
			if ((t->held >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * filter.rest;
		r->state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
	return odd;
}

static __attribute__((noinline)) int PORT_W(sample)(struct port_wide_read const *r,
	struct port_plan_level const *const base[], wide_vec const place[3], wide_vec const *lod, int live, wide_vec out[4])
{
	return PORT_W(sample_of)(r, base, place[0], place[1], place[1], *lod, live, out, 0);
}

static __attribute__((noinline)) int PORT_W(sample_volume)(struct port_wide_read const *r,
	struct port_plan_level const *const base[], wide_vec const place[3], wide_vec const *lod, int live, wide_vec out[4])
{
	r->state->counts->volume_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return PORT_W(sample_of)(r, base, place[0], place[1], place[2], *lod, live, out, 1);
}
