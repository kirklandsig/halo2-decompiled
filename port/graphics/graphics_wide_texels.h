/* port/graphics/graphics_wide_texels.h: texels as words for four or eight
   pixels at once, each from a level of its own: compressed blocks through a
   band's tiles, rows, the swizzled order and volumes. A part of
   graphics_wide.c, which hands a stage's reader to the lanes
   (port_wide_fetch_of at the end: start there). The readers that take eight pixels of one level
   together are in graphics_pixel_lanes_reads.h. */

/* Each band keeps two tiles per stage, one for even levels and one for
   odd levels. The low bits of a block's column and row select its slot
   in a 32 by 4 tile. The first column is repeated after the last so a
   pair of adjacent texels can be read across the edge.

   A slot holds the decoded texels, the format and the original bytes
   (DXT1 uses eight bytes padded with zeros). Matching the format and
   bytes lets us reuse a slot across draws, even if the game rewrites
   the texture. A format of 0 marks an empty slot.

   Eight-pixel reads keep a window on one level, starting at left, top.
   Each bit of valid marks a block already checked in that window.
   Replacing a block clears its bit. Moving the window keeps only the
   bits in the overlap. Each band starts a draw with no level selected. */
#define PORT_WIDE_TILE_COLUMNS 32
#define PORT_WIDE_TILE_ROWS 4
#define PORT_WIDE_TILE_ROW (4 * PORT_WIDE_TILE_COLUMNS + 4)
#define PORT_WIDE_TILE_PLACES (PORT_WIDE_TILE_COLUMNS * PORT_WIDE_TILE_ROWS)
struct __attribute__((aligned(64))) port_wide_tile
{
	uint32_t valid[PORT_WIDE_TILE_ROWS];
	struct port_plan_level const *level;
	int left, top;
	/* A load can start two texels before the first row. Align the row itself so the
	   pointer size cannot move the rows or the saved blocks off their vector boundary. */
	uint32_t before[2];
	uint32_t __attribute__((aligned(64))) texels[4 * PORT_WIDE_TILE_ROWS][PORT_WIDE_TILE_ROW];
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

/* Save the block and format for the next comparison. DXT1 fills only the low half of the slot. */
static inline __attribute__((always_inline)) uint32_t const *port_wide_save_block(struct port_wide_tile *p,
	unsigned place, BYTE const *block, int kind)
{
	uint32_t *bytes = p->bytes[place];
	memcpy(bytes, block, port_wide_block_bytes(kind));
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	return bytes;
}

/* a place filled from the block at BLOCK */
static __attribute__((noinline)) void port_wide_block_fill(struct port_wide_tile *p, unsigned place, BYTE const *block,
	int kind)
{
	uint32_t __attribute__((aligned(16))) texels[16];
	port_wide_save_block(p, place, block, kind);
	port_wide_block_texels(texels, block, kind, PORT_BLUE_FIRST);
	port_wide_tile_put(p, place, texels);
}

#if PORT_WIDE_AVX2
/* Decode the block at BLOCK into PLACE of the tile as port_wide_block_fill does, but eight texels at a time with AVX2.
   A DXT3 block goes to port_wide_block_fill. */
__attribute__((noinline, target("avx2"))) static void port_wide_block_fill_eight(struct port_wide_tile *p,
	unsigned place, BYTE const *block, int kind)
{
	struct port_wide_parts parts;
	uint32_t __attribute__((aligned(32))) texels[16];
	uint32_t const *bytes;
	__m256i two = _mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14), first, second;
	__m256 colors;
	uint32_t bits;
	if (kind == PORT_TEXEL_DXT3)
	{
		port_wide_block_fill(p, place, block, kind);
		return;
	}
	bytes = port_wide_save_block(p, place, block, kind);
	port_wide_colors_of(&parts, bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2], kind);
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	colors = _mm256_broadcast_ps((__m128 const *)(void const *)parts.colors);
	/* Each half of bits holds eight two-bit indices into the four colors. */
	first = _mm256_castps_si256(_mm256_permutevar_ps(colors,
		_mm256_srlv_epi32(_mm256_set1_epi32((int)bits), two)));
	second = _mm256_castps_si256(_mm256_permutevar_ps(colors,
		_mm256_srlv_epi32(_mm256_set1_epi32((int)(bits >> 16)), two)));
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

/* Decode a block into its place by port_wide_block_fill_eight where eight pixels go in one AVX2 vector, else by
   port_wide_block_fill. */
static inline __attribute__((always_inline)) void port_wide_block_fill_in_form(struct port_wide_tile *p, unsigned place,
	BYTE const *block, int kind)
{
#if PORT_WIDE_AVX2
	if (port_form() == PORT_FORM_EIGHT)
	{
		port_wide_block_fill_eight(p, place, block, kind);
		return;
	}
#endif
	port_wide_block_fill(p, place, block, kind);
}

/* the block at BLOCK in its PLACE of the tile, worked out again where the
   place holds another's */
static inline __attribute__((always_inline)) void port_wide_block_at(BYTE const *block, int kind, unsigned place,
	struct port_wide_tile *p)
{
	__m128i own = kind == PORT_TEXEL_DXT1 ? _mm_loadl_epi64((__m128i const *)(void const *)block) :
		_mm_loadu_si128((__m128i const *)(void const *)block);
	if (__builtin_expect(_mm_movemask_epi8(_mm_cmpeq_epi32(own, _mm_load_si128((__m128i const *)(void const *)
			p->bytes[place]))) != 0xffff || p->kinds[place] != kind, 0))
		port_wide_block_fill_in_form(p, place, block, kind);
}

/* Returns a pointer to the first texel of the decoded block at BLOCK.
   X and Y locate a texel in that block within its level and select the block's slot in the tile.
   The rows lie PORT_WIDE_TILE_ROW words apart. The pointer stays valid only until another
   block takes the same slot. */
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

/* Applies the texture address modes to the lanes marked in out_of.
   These include lanes with texels outside their levels and all lanes
   marked in odd. The latter get zero coordinates because they are read separately later.
   Returns eight bits per lane, starting at bit 8 * lane. A set bit
   selects the border color for that texel. Within a lane, the low
   bit of the texel index selects x0 or x1, the next selects y0 or y1,
   and the third selects z0 or z1 for a volume. */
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

/* Load two adjacent texel words from each row, with the upper pair first. */
static inline __attribute__((always_inline)) __m128i port_wide_two_pairs(void const *above, void const *below)
{
	__m128i top = _mm_loadl_epi64((__m128i const *)above);
	return _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(top), (__m64 const *)below));
}

/* Read each lane's texels from its own level of compressed blocks, as words into T: those at x0 y0, x1 y0, x0 y1 and
   x1 y1, or the first alone if POINT is set. The places in AT must lie inside the levels. port_wide_fetch_rows and
   port_wide_fetch_swizzled do the same for their layouts. */
static inline __attribute__((always_inline)) void port_wide_fetch_blocks(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD block_bytes = port_wide_block_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD x0 = at->x0[lane], x1 = at->x1[lane], y0 = at->y0[lane], y1 = at->y1[lane];
		struct port_wide_tile *own = tiles + l->tile;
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
			_mm_store_si128((__m128i *)(void *)t[lane], port_wide_two_pairs(p + k, p + k + PORT_WIDE_TILE_ROW));
			continue;
		}
		/* The pairs may cross blocks or repeat a texel. Save each word
		   before looking up another block that may share its place. */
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
			__m128i four = port_wide_two_pairs(row + x0, below + x0);
			if (kind == PORT_TEXEL_XRGB8888)
				four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u));
			_mm_store_si128((__m128i *)(void *)t[lane], four);
			continue;
		}
		port_wide_quad(t[lane], port_wide_word(s, kind, row + x0), port_wide_word(s, kind, row + x1),
			port_wide_word(s, kind, below + x0), port_wide_word(s, kind, below + x1));
	}
}

/* The bits of a coordinate as they lie in the place of a swizzled texel, AXIS 0 for x and 1 for y. The first COMMON bits of
   both sides (MASK) take turns. The bits that only the longer side has go above them: bit COMMON moves to bit 2 * COMMON,
   and the ones after it follow. */
static inline __attribute__((always_inline)) DWORD port_wide_swizzled_place(DWORD at, DWORD mask, DWORD common, int axis)
{
	return port_wide_spread[at & mask] << axis | (at & ~mask) << common;
}

struct port_wide_corner_bits
{
	DWORD x0, x1, y0, y1;
};

/* Read four corners in row order. The slice bits are zero for a flat texture. */
static inline __attribute__((always_inline)) void port_wide_read_slice(struct port_sampler const *s, int kind,
	struct port_wide_corner_bits xy, DWORD z, uint32_t out[4])
{
	DWORD const bytes = port_wide_bytes(kind);
	port_wide_quad(out, port_wide_word(s, kind, s->bits + (xy.x0 | xy.y0 | z) * bytes),
		port_wide_word(s, kind, s->bits + (xy.x1 | xy.y0 | z) * bytes),
		port_wide_word(s, kind, s->bits + (xy.x0 | xy.y1 | z) * bytes),
		port_wide_word(s, kind, s->bits + (xy.x1 | xy.y1 | z) * bytes));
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
		DWORD const x0 = port_wide_swizzled_place(at->x0[lane], mask, common, 0);
		DWORD const y0 = port_wide_swizzled_place(at->y0[lane], mask, common, 1);
		DWORD x1, y1;
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (x0 | y0) * bytes);
			continue;
		}
		x1 = port_wide_swizzled_place(at->x1[lane], mask, common, 0);
		y1 = port_wide_swizzled_place(at->y1[lane], mask, common, 1);
		port_wide_read_slice(s, kind, (struct port_wide_corner_bits){ x0, x1, y0, y1 }, 0, t[lane]);
	}
}

/* Reads each lane's texels from a swizzled volume.
   The four corners at z0 go in t[lane] and those at z1 in t[PORT_WIDE_MOST_LANES + lane].
   If POINT is set, only the texel at x0, y0, z0 goes in t[lane][0].
   The texture's tables supply each coordinate's address bits (port_wide_volume_of). */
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
		struct port_wide_corner_bits const xy = { x0, x1, y0, y1 };
		port_wide_read_slice(s, kind, xy, z0, t[lane]);
		port_wide_read_slice(s, kind, xy, z1, t[PORT_WIDE_MOST_LANES + lane]);
	}
}

/* The readers below choose between reading one texel per lane and reading all the corners.
   In HOW, bit 0 selects one texel per lane and bit 1 says all lanes read the same level.
   Each reader calls its fetch once. The two branches pass 1 or 0 as a constant for POINT
   so the compiler can build a copy for each case. */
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

/* Each uncompressed format listed below has readers for rows, swizzled textures and volume slices. */
#define PORT_WIDE_FORMATS(reader) \
	reader(argb8888, PORT_TEXEL_ARGB8888) \
	reader(xrgb8888, PORT_TEXEL_XRGB8888) \
	reader(argb4444, PORT_TEXEL_ARGB4444) \
	reader(y8, PORT_TEXEL_Y8) \
	reader(ay8, PORT_TEXEL_AY8) \
	reader(a8, PORT_TEXEL_A8) \
	reader(a8y8, PORT_TEXEL_A8Y8) \
	reader(p8, PORT_TEXEL_P8) \
	reader(pair, PORT_TEXEL_PAIR)
PORT_WIDE_FORMATS(PORT_WIDE_TEXELS)
#undef PORT_WIDE_TEXELS
#undef PORT_WIDE_BLOCKS

/* the readers for eight pixels, or none */
#define PORT_WIDE_FETCH(form) static port_wide_fetch port_wide##form##_fetch_of(int read, int kind);
PORT_EACH_FORM_OF_EIGHT(PORT_WIDE_FETCH)
#undef PORT_WIDE_FETCH

/* Return the reader of a level for eight pixels at once. Return NULL where pixels go by four or no such reader is there for this
   layout and kind. port_wide_fetch_of then looks among the readers for any number of pixels. */
static port_wide_fetch port_wide_fetch_of_eight(int read, int kind)
{
#if PORT_WIDE_EIGHT
	if (port_form() != PORT_FORM_FOUR)
		return PORT_FORM_OF_EIGHT(fetch_of)(read, kind);
#endif
	(void)read, (void)kind;
	return NULL;
}

/* a level's reader of words, or none */
static port_wide_fetch port_wide_fetch_of(int read, int kind)
{
	port_wide_fetch const eight = port_wide_fetch_of_eight(read, kind);
	if (eight)
		return eight;
	if (read == PORT_PLAN_READ_BLOCKS)
		return kind == PORT_TEXEL_DXT1 ? port_wide_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ? port_wide_blocks_dxt3 :
			port_wide_blocks_dxt5;
	if (read != PORT_PLAN_READ_ROWS && read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (port_wide_kind(kind))
	{
#define PORT_WIDE_READER(name, format) \
	case format: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_##name : port_wide_swizzled_##name;
	PORT_WIDE_FORMATS(PORT_WIDE_READER)
#undef PORT_WIDE_READER
	default: return NULL;
	}
}
