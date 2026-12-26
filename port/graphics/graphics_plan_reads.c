/* port/graphics/graphics_plan_reads.c: sample textures for one pixel using
   the draw's plan. port_plan_readers_of chooses the point and bilinear
   readers for each texture level once per draw. port_plan_textures runs
   the stages and puts their colours in the pixel's registers.
   graphics_wide.c handles several pixels at once where it can. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

/* a number's low 8 bits spread to the even bits (port_spread_bits' value) */
static unsigned short port_plan_spread8[256];

__attribute__((constructor)) static void port_plan_tables(void)
{
	DWORD i;
	for (i = 0; i < 256; i++)
		port_plan_spread8[i] = (unsigned short)port_spread_bits(i);
}

/* port_spread_bits for a number below 65536 */
static inline __attribute__((always_inline)) DWORD port_plan_spread(DWORD v)
{
	return (DWORD)port_plan_spread8[v & 0xff] | ((DWORD)port_plan_spread8[(v >> 8) & 0xff] << 16);
}

/* ---- the plan's texture reads: port_sample_lod's for a flat texture ---- */

/* port_texel_bytes' values, as a vector */
static inline __attribute__((always_inline)) port_vec port_plan_texel_bytes(struct port_sampler const *s, int kind,
	BYTE const *p)
{
	unsigned v;
	float g;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
	{
		port_vec out;
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		out[0] = port_over_255[(v >> 16) & 0xff];
		out[1] = port_over_255[(v >> 8) & 0xff];
		out[2] = port_over_255[v & 0xff];
		out[3] = kind == PORT_TEXEL_XRGB8888 ? 1.0f : port_over_255[v >> 24];
		return out;
	}
	case PORT_TEXEL_ARGB4444:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		return out;
	}
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		return out;
	}
	case PORT_TEXEL_RGB565:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 11) & 31];
		out[1] = port_over_63[(v >> 5) & 63];
		out[2] = port_over_31[v & 31];
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_AY8:
		return port_vsplat(port_over_255[p[0]]);
	case PORT_TEXEL_A8:
	{
		port_vec out = port_vsplat(1.0f);
		out[3] = port_over_255[p[0]];
		return out;
	}
	case PORT_TEXEL_A8Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = port_over_255[p[1]];
		return out;
	}
	default:
	{
		float out[4];
		port_texel_bytes(s, p, out);
		return port_vload(out);
	}
	}
}

/* Build the block's four colours as port_block_texel does. Colours 2 and 3
   are one third and two thirds of the way from c0 to c1. For DXT1 with
   c0 <= c1 they are the midpoint and transparent black.
   Keep this out of line so the block readers stay short. */
static __attribute__((noinline)) void port_plan_palette_of(struct port_plan_palette *p, int kind, unsigned c0,
	unsigned c1)
{
	unsigned a[3], b[3];
	port_565(c0, a);
	port_565(c1, b);
	p->colors[0][0] = port_over_255[a[0] & 255];
	p->colors[0][1] = port_over_255[a[1] & 255];
	p->colors[0][2] = port_over_255[a[2] & 255];
	p->colors[0][3] = port_over_255[255];
	p->colors[1][0] = port_over_255[b[0] & 255];
	p->colors[1][1] = port_over_255[b[1] & 255];
	p->colors[1][2] = port_over_255[b[2] & 255];
	p->colors[1][3] = port_over_255[255];
	if (kind != PORT_TEXEL_DXT1 || c0 > c1)
	{
		p->colors[2][0] = port_over_255[((2 * a[0] + b[0]) / 3) & 255];
		p->colors[2][1] = port_over_255[((2 * a[1] + b[1]) / 3) & 255];
		p->colors[2][2] = port_over_255[((2 * a[2] + b[2]) / 3) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[((a[0] + 2 * b[0]) / 3) & 255];
		p->colors[3][1] = port_over_255[((a[1] + 2 * b[1]) / 3) & 255];
		p->colors[3][2] = port_over_255[((a[2] + 2 * b[2]) / 3) & 255];
		p->colors[3][3] = port_over_255[255];
	}
	else
	{
		p->colors[2][0] = port_over_255[((a[0] + b[0]) / 2) & 255];
		p->colors[2][1] = port_over_255[((a[1] + b[1]) / 2) & 255];
		p->colors[2][2] = port_over_255[((a[2] + b[2]) / 2) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[0];
		p->colors[3][1] = port_over_255[0];
		p->colors[3][2] = port_over_255[0];
		p->colors[3][3] = port_over_255[0];
	}
	p->ends = c0 | (c1 << 16);
	p->valid = 1;
}

/* an interpolated alpha's eight values from its two end bytes, each code's
   value in its own line: six values a seventh apart, or four a fifth
   apart, then 0 and 255. Out of line, as the palette. */
static __attribute__((noinline)) void port_plan_alphas_of(struct port_plan_alphas *p, unsigned a0, unsigned a1)
{
	p->values[0] = port_over_255[a0 & 255];
	p->values[1] = port_over_255[a1 & 255];
	if (a0 > a1)
	{
		p->values[2] = port_over_255[((6 * a0 + a1) / 7) & 255];
		p->values[3] = port_over_255[((5 * a0 + 2 * a1) / 7) & 255];
		p->values[4] = port_over_255[((4 * a0 + 3 * a1) / 7) & 255];
		p->values[5] = port_over_255[((3 * a0 + 4 * a1) / 7) & 255];
		p->values[6] = port_over_255[((2 * a0 + 5 * a1) / 7) & 255];
		p->values[7] = port_over_255[((a0 + 6 * a1) / 7) & 255];
	}
	else
	{
		p->values[2] = port_over_255[((4 * a0 + a1) / 5) & 255];
		p->values[3] = port_over_255[((3 * a0 + 2 * a1) / 5) & 255];
		p->values[4] = port_over_255[((2 * a0 + 3 * a1) / 5) & 255];
		p->values[5] = port_over_255[((a0 + 4 * a1) / 5) & 255];
		p->values[6] = port_over_255[0];
		p->values[7] = port_over_255[255];
	}
	p->ends = a0 | (a1 << 8);
	p->valid = 1;
}

/* port_block_texel's values, as a vector, with the block's palette kept
   by the drawing thread (b: the thread's, stage: the stage read) */
static inline __attribute__((always_inline)) port_vec port_plan_block_texel(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3,
		slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	port_vec out;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out = p->colors[index];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned nibble = (block[(y & 3) * 2 + (x & 3) / 2] >> (4 * (x & 1))) & 15;
		out[3] = port_over_255[(nibble * 17) & 255];
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the texel's three bits from its row's 32-bit word, as
		   port_plan_block_quad reads them: row r's 12 bits start at bit 12r
		   of the index bytes, four bits into byte (3r >> 1) on an odd row,
		   and the word ends by the block's tenth byte at most (what is past
		   the six index bytes is the block's own, read and masked off) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3;
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[3] = alphas->values[(word >> (3 * (x & 3))) & 7];
	}
	return out;
}

/* port_plan_block_texel's values at x, y and its three neighbours across
   and down (x + 1, y + 1) where all four lie in the same block (x and y
   not the last of their four): the block's ends, its palette and its alpha
   values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_quad(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned shift = 2 * (x & 3), row0 = colors[4 + (y & 3)], row1 = colors[5 + (y & 3)];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out[0] = p->colors[(row0 >> shift) & 3];
	out[1] = p->colors[(row0 >> (shift + 2)) & 3];
	out[2] = p->colors[(row1 >> shift) & 3];
	out[3] = p->colors[(row1 >> (shift + 2)) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned k;
		for (k = 0; k < 4; k++)
		{
			DWORD tx = x + (k & 1), ty = y + (k >> 1);
			unsigned nibble = (block[(ty & 3) * 2 + (tx & 3) / 2] >> (4 * (tx & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the two rows' 24 bits of the index bytes from one 32-bit word (row
		   r's 12 bits start at bit 12r, four bits into byte (3r >> 1) on an
		   odd row; the word ends by the block's ninth byte at most): a
		   64-bit number from the six bytes is one the 32-bit host shifts in
		   pieces */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + 3)) & 7];
		out[2][3] = alphas->values[(word >> (shift + 12)) & 7];
		out[3][3] = alphas->values[(word >> (shift + 15)) & 7];
	}
}

/* port_plan_block_texel's values at x0 and x1 on rows y0 and y1 (out: x0
   y0, x1 y0, x0 y1, x1 y1), all four in one block (a level's edge, where
   the address modes bring them together): the block's ends, palette and
   alpha values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_four(struct port_sampler const *s, int kind,
	DWORD x0, DWORD x1, DWORD y0, DWORD y1, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y0 / 4) * s->pitch + (x0 / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[4], ty[4];
	unsigned slot = slots + (((x0 >> 2) & 1) | (((y0 >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = tx[2] = x0;
	tx[1] = tx[3] = x1;
	ty[0] = ty[1] = y0;
	ty[2] = ty[3] = y1;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 4; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 4; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1];
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		for (k = 0; k < 4; k++)
		{
			unsigned bitpos = 3 * ((ty[k] & 3) * 4 + (tx[k] & 3));
			unsigned pair = block[2 + (bitpos >> 3)] | ((unsigned)block[3 + (bitpos >> 3)] << 8);
			out[k][3] = alphas->values[(pair >> (bitpos & 7)) & 7];
		}
	}
}

/* port_plan_block_texel's values at x, y and at its neighbour across (down
   0: x + 1, y) or down (down 1: x, y + 1), where both lie in the same
   block: the block's ends, its palette and its alpha values looked at
   once, each texel's index and alpha read as port_plan_block_texel reads
   them */
static inline __attribute__((always_inline)) void port_plan_block_pair(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, int down, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[2])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[2], ty[2];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = x;
	ty[0] = y;
	tx[1] = x + (down ? 0 : 1);
	ty[1] = y + (down ? 1 : 0);
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 2; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 2; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* both texels' three bits from the first one's row's 32-bit word
		   (port_plan_block_texel's): the second is three bits on across, or
		   twelve on down (the first row is then above the block's last:
		   the word holds at least 28 bits from row r's start, so both rows) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + (down ? 12 : 3))) & 7];
	}
}

/* ---- the 8888 texels' four parts at once ----

   Divide all four bytes by 255 in one vector. The level's bytes_four
   flag requires rounding to nearest and an exact match with port_over_255
   for every byte (port_bytes_four_exact).
   Keep the bytes in memory order (blue, green, red, alpha) through
   bilinear filtering, then swap red and blue once. XRGB has alpha 1. */
/* one texel's word as its four parts' values, in the word's order */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_four(BYTE const *p, int kind)
{
	__m128i const zero = _mm_setzero_si128();
	uint32_t v;
	port_vec out;
	memcpy(&v, p, sizeof(v));
	out = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v), zero),
		zero)), _mm_set1_ps(255.0f));
	if (kind == PORT_TEXEL_XRGB8888)
		out[3] = 1.0f;
	return out;
}

/* two texels side by side in memory (x and x + 1 of a row), each in the
   word's order */
static inline __attribute__((always_inline)) void port_plan_bytes_pair(BYTE const *p, int kind, port_vec *first,
	port_vec *second)
{
	__m128i const zero = _mm_setzero_si128();
	__m128i words = _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i const *)p), zero);
	__m128 const scale = _mm_set1_ps(255.0f);
	*first = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(words, zero)), scale);
	*second = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpackhi_epi16(words, zero)), scale);
	if (kind == PORT_TEXEL_XRGB8888)
	{
		(*first)[3] = 1.0f;
		(*second)[3] = 1.0f;
	}
}

/* a vector in the word's order (blue, green, red, alpha) in the parts'
   order (red, green, blue, alpha) */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_turn(port_vec v)
{
	return __builtin_shufflevector(v, v, 2, 1, 0, 3);
}

/* The reader fixes the layout and format. The band keeps the palettes
   for the stage being sampled. */
struct port_plan_source
{
	struct port_plan_band *band;
	DWORD stage;
	int read, kind;
};

/* Read one texel whose coordinates are already inside the level. */
static inline __attribute__((always_inline)) port_vec port_plan_fetch(struct port_plan_level const *l,
	struct port_plan_source source, DWORD x, DWORD y)
{
	int kind = source.kind;
	switch (source.read)
	{
	case PORT_PLAN_READ_ROWS:
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + (y * l->s.pitch + x * l->s.bytes));
	case PORT_PLAN_READ_SWIZZLED:
	{
		DWORD offset = port_plan_spread(x & l->swizzle_mask) | (port_plan_spread(y & l->swizzle_mask) << 1);
		if (l->swizzle_extra == 1)
			offset |= (x >> l->swizzle_common) << l->swizzle_out;
		else if (l->swizzle_extra == 2)
			offset |= (y >> l->swizzle_common) << l->swizzle_out;
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + offset * l->s.bytes);
	}
	case PORT_PLAN_READ_BLOCKS:
		return port_plan_block_texel(&l->s, kind < 0 ? l->s.kind : kind, x, y, source.band, source.stage, l->slots);
	default:
	{
		float out[4];
		port_texel(&l->s, x, y, out);
		return port_vload(out);
	}
	}
}

/* Apply the address modes to whole texel coordinates. Return the border
   colour if either coordinate lands on the border. */
static inline __attribute__((always_inline)) port_vec port_plan_texel_at(struct port_plan_level const *l,
	struct port_plan_source source, long i, long j)
{
	DWORD x, y;
	if (!port_address(l->s.address_u, i, l->s.width, &x) || !port_address(l->s.address_v, j, l->s.height, &y))
		return l->border;
	return port_plan_fetch(l, source, x, y);
}

/* Read the nearest texel as port_sample does for point filtering. */
static inline __attribute__((always_inline)) port_vec port_plan_point_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_source source)
{
	/* As in port_plan_split_coordinate, above 0 truncation gives the floor. */
	long i = u > 0.0f && u < 8388608.0f ? (long)u : port_texel_whole(port_floorf(u));
	long j = v > 0.0f && v < 8388608.0f ? (long)v : port_texel_whole(port_floorf(v));
	return port_plan_texel_at(l, source, i, j);
}

struct port_plan_weights
{
	float a, b;   /* across, then down */
};

/* Find the whole texel coordinate and its floating-point floor.
   Between 0 and 2^23 truncation gives the floor in one conversion, so
   the texel address need not wait for the conversion back to float. */
static inline __attribute__((always_inline)) long port_plan_split_coordinate(float f, float *whole)
{
	if (f > 0.0f && f < 8388608.0f)
	{
		long i = (long)f;
		*whole = (float)i;
		return i;
	}
	*whole = port_floorf(f);
	return port_texel_whole(*whole);
}

/* Weigh each row across, then weigh the two rows down as port_sample does. */
static inline __attribute__((always_inline)) port_vec port_plan_weigh_four(struct port_plan_weights w,
	port_vec t00, port_vec t10, port_vec t01, port_vec t11)
{
	port_vec top = t00 + (t10 - t00) * port_vsplat(w.a);
	port_vec bottom = t01 + (t11 - t01) * port_vsplat(w.a);
	return top + (bottom - top) * port_vsplat(w.b);
}

/* Read and weigh four neighbouring texels from a single block. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_one_block(struct port_plan_level const *l,
	struct port_plan_source source, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec quad[4], t00;
	port_plan_block_quad(&l->s, source.kind, x, y, source.band, source.stage, l->slots, quad);
	t00 = quad[0];
	if (w.a == 0.0f || w.b == 0.0f)
	{
		if (w.a == 0.0f)
		{
			if (w.b == 0.0f)
				return t00;
			return t00 + (quad[2] - t00) * port_vsplat(w.b);
		}
		return t00 + (quad[1] - t00) * port_vsplat(w.a);
	}
	return port_plan_weigh_four(w, t00, quad[1], quad[2], quad[3]);
}

/* Read a pair from each side of a block boundary and weigh the texels.
   Skip the second pair if its weight is zero. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_two_blocks(struct port_plan_level const *l,
	struct port_plan_source source, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	port_vec pair[2];
	if ((x & 3) != 3)
	{
		/* The last row of a block and the first row of the next. */
		port_plan_block_pair(&l->s, source.kind, x, y, 0, source.band, source.stage, l->slots, pair);
		t00 = pair[0];
		t10 = pair[1];
		if (w.b == 0.0f)
			return w.a == 0.0f ? t00 : t00 + (t10 - t00) * port_vsplat(w.a);
		port_plan_block_pair(&l->s, source.kind, x, y + 1, 0, source.band, source.stage, l->slots, pair);
		t01 = pair[0];
		t11 = pair[1];
		if (w.a == 0.0f)
			return t00 + (t01 - t00) * port_vsplat(w.b);
	}
	else
	{
		/* The last column of a block and the first column of the next. */
		port_plan_block_pair(&l->s, source.kind, x, y, 1, source.band, source.stage, l->slots, pair);
		t00 = pair[0];
		t01 = pair[1];
		if (w.a == 0.0f)
			return w.b == 0.0f ? t00 : t00 + (t01 - t00) * port_vsplat(w.b);
		port_plan_block_pair(&l->s, source.kind, x + 1, y, 1, source.band, source.stage, l->slots, pair);
		t10 = pair[0];
		t11 = pair[1];
		if (w.b == 0.0f)
			return t00 + (t10 - t00) * port_vsplat(w.a);
	}
	return port_plan_weigh_four(w, t00, t10, t01, t11);
}

/* Read adjacent 8888 texels in pairs and weigh them in memory order.
   Swap red and blue only once, after filtering. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_rows_8888(struct port_plan_level const *l,
	int kind, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	BYTE const *row = l->s.bits + (y * l->s.pitch + x * l->s.bytes);
	if (w.a == 0.0f || w.b == 0.0f)
	{
		if (w.a == 0.0f)
		{
			t00 = port_plan_bytes_four(row, kind);
			if (w.b == 0.0f)
				return port_plan_bytes_turn(t00);
			t01 = port_plan_bytes_four(row + l->s.pitch, kind);
			return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(w.b));
		}
		port_plan_bytes_pair(row, kind, &t00, &t10);
		return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(w.a));
	}
	port_plan_bytes_pair(row, kind, &t00, &t10);
	port_plan_bytes_pair(row + l->s.pitch, kind, &t01, &t11);
	return port_plan_bytes_turn(port_plan_weigh_four(w, t00, t10, t01, t11));
}

struct port_plan_swizzle
{
	DWORD x0, x1, y0, y1, bytes;
	BYTE const *bits;
};

/* Spread the bits once per column and row for the four swizzled offsets.
   Calling port_plan_fetch for each texel would repeat both spreads. */
static inline __attribute__((always_inline)) struct port_plan_swizzle port_plan_spread_offsets(
	struct port_plan_level const *l, DWORD x, DWORD y)
{
	DWORD mask = l->swizzle_mask, bytes = l->s.bytes;
	DWORD sx0 = port_plan_spread(x & mask), sx1 = port_plan_spread((x + 1) & mask);
	DWORD sy0 = port_plan_spread(y & mask) << 1, sy1 = port_plan_spread((y + 1) & mask) << 1;
	BYTE const *bits = l->s.bits;
	if (l->swizzle_extra == 1)
	{
		sx0 |= (x >> l->swizzle_common) << l->swizzle_out;
		sx1 |= ((x + 1) >> l->swizzle_common) << l->swizzle_out;
	}
	else if (l->swizzle_extra == 2)
	{
		sy0 |= (y >> l->swizzle_common) << l->swizzle_out;
		sy1 |= ((y + 1) >> l->swizzle_common) << l->swizzle_out;
	}
	return (struct port_plan_swizzle){ sx0, sx1, sy0, sy1, bytes, bits };
}

/* Weigh swizzled 8888 texels in memory order and then swap red and blue. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_swizzled_8888(struct port_plan_level const *l,
	int kind, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	struct port_plan_swizzle s = port_plan_spread_offsets(l, x, y);
	t00 = port_plan_bytes_four(s.bits + (s.x0 | s.y0) * s.bytes, kind);
	if (w.a == 0.0f || w.b == 0.0f)
	{
		if (w.a == 0.0f)
		{
			if (w.b == 0.0f)
				return port_plan_bytes_turn(t00);
			t01 = port_plan_bytes_four(s.bits + (s.x0 | s.y1) * s.bytes, kind);
			return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(w.b));
		}
		t10 = port_plan_bytes_four(s.bits + (s.x1 | s.y0) * s.bytes, kind);
		return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(w.a));
	}
	t10 = port_plan_bytes_four(s.bits + (s.x1 | s.y0) * s.bytes, kind);
	t01 = port_plan_bytes_four(s.bits + (s.x0 | s.y1) * s.bytes, kind);
	t11 = port_plan_bytes_four(s.bits + (s.x1 | s.y1) * s.bytes, kind);
	return port_plan_bytes_turn(port_plan_weigh_four(w, t00, t10, t01, t11));
}

/* Decode each swizzled texel with a nonzero weight and blend the colours. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_swizzled(struct port_plan_level const *l,
	int kind, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	struct port_plan_swizzle s = port_plan_spread_offsets(l, x, y);
	t00 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x0 | s.y0) * s.bytes);
	if (w.a == 0.0f || w.b == 0.0f)
	{
		if (w.a == 0.0f)
		{
			if (w.b == 0.0f)
				return t00;
			t01 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x0 | s.y1) * s.bytes);
			return t00 + (t01 - t00) * port_vsplat(w.b);
		}
		t10 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x1 | s.y0) * s.bytes);
		return t00 + (t10 - t00) * port_vsplat(w.a);
	}
	t10 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x1 | s.y0) * s.bytes);
	t01 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x0 | s.y1) * s.bytes);
	t11 = port_plan_texel_bytes(&l->s, kind, s.bits + (s.x1 | s.y1) * s.bytes);
	return port_plan_weigh_four(w, t00, t10, t01, t11);
}

/* Fetch and weigh individual texels inside the level. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_inside(struct port_plan_level const *l,
	struct port_plan_source source, DWORD x, DWORD y, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	t00 = port_plan_fetch(l, source, x, y);
	/* The byte and block readers give finite values and never -0.
	   With a zero weight, (t10 - t00) * 0 adds zero to t00, so we
	   can skip the texel that contributes nothing. */
	if (source.read != PORT_PLAN_READ_TEXEL && source.kind >= 0 && (w.a == 0.0f || w.b == 0.0f))
	{
		if (w.a == 0.0f)
		{
			if (w.b == 0.0f)
				return t00;
			t01 = port_plan_fetch(l, source, x, y + 1);
			return t00 + (t01 - t00) * port_vsplat(w.b);
		}
		t10 = port_plan_fetch(l, source, x + 1, y);
		return t00 + (t10 - t00) * port_vsplat(w.a);
	}
	t10 = port_plan_fetch(l, source, x + 1, y);
	t01 = port_plan_fetch(l, source, x, y + 1);
	t11 = port_plan_fetch(l, source, x + 1, y + 1);
	return port_plan_weigh_four(w, t00, t10, t01, t11);
}

/* Apply the address modes once per column and row and weigh the four colours.
   Use the border colour for any texel outside either address range. Read
   the texels together if the address modes bring them into one block. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_edge(struct port_plan_level const *l,
	struct port_plan_source source, long i, long j, struct port_plan_weights w)
{
	port_vec t00, t10, t01, t11;
	DWORD x0 = 0, x1 = 0, y0 = 0, y1 = 0;
	int in_x0 = port_address(l->s.address_u, i, l->s.width, &x0);
	int in_x1 = port_address(l->s.address_u, i + 1, l->s.width, &x1);
	int in_y0 = port_address(l->s.address_v, j, l->s.height, &y0);
	int in_y1 = port_address(l->s.address_v, j + 1, l->s.height, &y1);
	if (source.read == PORT_PLAN_READ_BLOCKS && source.kind >= 0 && in_x0 && in_x1 && in_y0 && in_y1 &&
		(x0 >> 2) == (x1 >> 2) && (y0 >> 2) == (y1 >> 2))
	{
		port_vec four[4];
		port_plan_block_four(&l->s, source.kind, x0, x1, y0, y1, source.band, source.stage, l->slots, four);
		t00 = four[0];
		t10 = four[1];
		t01 = four[2];
		t11 = four[3];
	}
	else
	{
		t00 = in_x0 && in_y0 ? port_plan_fetch(l, source, x0, y0) : l->border;
		t10 = in_x1 && in_y0 ? port_plan_fetch(l, source, x1, y0) : l->border;
		t01 = in_x0 && in_y1 ? port_plan_fetch(l, source, x0, y1) : l->border;
		t11 = in_x1 && in_y1 ? port_plan_fetch(l, source, x1, y1) : l->border;
	}
	return port_plan_weigh_four(w, t00, t10, t01, t11);
}

/* Choose how to read and weigh the four texels around (u, v).
   Inside the level port_address leaves all four coordinates unchanged,
   so only a pair that crosses an edge needs the address modes. */
static inline __attribute__((always_inline)) port_vec port_plan_bilinear_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_source source)
{
	float fu = u - 0.5f, fv = v - 0.5f, iu, iv;
	long i = port_plan_split_coordinate(fu, &iu);
	long j = port_plan_split_coordinate(fv, &iv);
	struct port_plan_weights w;
	int read = source.read, kind = source.kind;
	w.a = fu - iu;
	w.b = fv - iv;
	/* For a power-of-two size, wrapping keeps the low bits (port_address).
	   Wrap the first texel here so an adjacent pair can use the inside
	   path. A pair that crosses the edge still needs both addresses.
	   Leave NaN weights to the original path to preserve its arithmetic. */
	if (w.a == w.a && w.b == w.b)
	{
		if (l->s.address_u == 1 && !(l->s.width & (l->s.width - 1)))
			i = (long)((DWORD)i & (l->s.width - 1));
		if (l->s.address_v == 1 && !(l->s.height & (l->s.height - 1)))
			j = (long)((DWORD)j & (l->s.height - 1));
	}
	if ((unsigned long)i < l->s.width - 1 && (unsigned long)j < l->s.height - 1)
	{
		DWORD x = (DWORD)i, y = (DWORD)j;
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && (x & 3) != 3 && (y & 3) != 3)
			return port_plan_sample_one_block(l, source, x, y, w);
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && ((x & 3) != 3 || (y & 3) != 3))
			return port_plan_sample_two_blocks(l, source, x, y, w);
		if (read == PORT_PLAN_READ_ROWS && (kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) &&
			l->bytes_four)
			return port_plan_sample_rows_8888(l, kind, x, y, w);
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0 &&
			(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->bytes_four)
			return port_plan_sample_swizzled_8888(l, kind, x, y, w);
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0)
			return port_plan_sample_swizzled(l, kind, x, y, w);
		return port_plan_sample_inside(l, source, x, y, w);
	}
	return port_plan_sample_edge(l, source, i, j, w);
}

#define PORT_PLAN_READERS(name, read, kind) \
	static port_vec port_plan_point_##name(struct port_plan_level const *l, float u, float v, struct port_plan_band *b, \
		DWORD stage) \
	{ \
		return port_plan_point_of(l, u, v, (struct port_plan_source){ b, stage, read, kind }); \
	} \
	static port_vec port_plan_bilinear_##name(struct port_plan_level const *l, float u, float v, \
		struct port_plan_band *b, DWORD stage) \
	{ \
		return port_plan_bilinear_of(l, u, v, (struct port_plan_source){ b, stage, read, kind }); \
	}

PORT_PLAN_READERS(rows_argb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(rows_xrgb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(rows_argb4444, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(rows_argb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(rows_xrgb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(rows_rgb565, PORT_PLAN_READ_ROWS, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(rows_y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_Y8)
PORT_PLAN_READERS(rows_ay8, PORT_PLAN_READ_ROWS, PORT_TEXEL_AY8)
PORT_PLAN_READERS(rows_a8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8)
PORT_PLAN_READERS(rows_a8y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(rows_other, PORT_PLAN_READ_ROWS, -1)
PORT_PLAN_READERS(swizzled_argb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(swizzled_xrgb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(swizzled_argb4444, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(swizzled_argb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(swizzled_xrgb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(swizzled_rgb565, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(swizzled_y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_Y8)
PORT_PLAN_READERS(swizzled_ay8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_AY8)
PORT_PLAN_READERS(swizzled_a8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8)
PORT_PLAN_READERS(swizzled_a8y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(swizzled_other, PORT_PLAN_READ_SWIZZLED, -1)
PORT_PLAN_READERS(blocks_dxt1, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT1)
PORT_PLAN_READERS(blocks_dxt3, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT3)
PORT_PLAN_READERS(blocks_dxt5, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT5)
PORT_PLAN_READERS(texel, PORT_PLAN_READ_TEXEL, -1)

/* Chooses a texture level's point and bilinear readers by layout and
   texel format. The general readers use the sampler's format in
   port_plan_fetch. Compressed blocks have their own readers. */
void port_plan_readers_of(struct port_plan_level *l)
{
	static port_plan_reader const rows[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_rows_other, port_plan_point_rows_argb8888, port_plan_point_rows_xrgb8888,
		  port_plan_point_rows_argb4444, port_plan_point_rows_argb1555, port_plan_point_rows_xrgb1555,
		  port_plan_point_rows_rgb565, port_plan_point_rows_y8, port_plan_point_rows_ay8, port_plan_point_rows_a8,
		  port_plan_point_rows_a8y8, port_plan_point_rows_other, port_plan_point_rows_other },
		{ port_plan_bilinear_rows_other, port_plan_bilinear_rows_argb8888, port_plan_bilinear_rows_xrgb8888,
		  port_plan_bilinear_rows_argb4444, port_plan_bilinear_rows_argb1555, port_plan_bilinear_rows_xrgb1555,
		  port_plan_bilinear_rows_rgb565, port_plan_bilinear_rows_y8, port_plan_bilinear_rows_ay8,
		  port_plan_bilinear_rows_a8, port_plan_bilinear_rows_a8y8, port_plan_bilinear_rows_other,
		  port_plan_bilinear_rows_other } };
	static port_plan_reader const swizzled[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_swizzled_other, port_plan_point_swizzled_argb8888, port_plan_point_swizzled_xrgb8888,
		  port_plan_point_swizzled_argb4444, port_plan_point_swizzled_argb1555, port_plan_point_swizzled_xrgb1555,
		  port_plan_point_swizzled_rgb565, port_plan_point_swizzled_y8, port_plan_point_swizzled_ay8,
		  port_plan_point_swizzled_a8, port_plan_point_swizzled_a8y8, port_plan_point_swizzled_other,
		  port_plan_point_swizzled_other },
		{ port_plan_bilinear_swizzled_other, port_plan_bilinear_swizzled_argb8888,
		  port_plan_bilinear_swizzled_xrgb8888, port_plan_bilinear_swizzled_argb4444,
		  port_plan_bilinear_swizzled_argb1555, port_plan_bilinear_swizzled_xrgb1555,
		  port_plan_bilinear_swizzled_rgb565, port_plan_bilinear_swizzled_y8, port_plan_bilinear_swizzled_ay8,
		  port_plan_bilinear_swizzled_a8, port_plan_bilinear_swizzled_a8y8, port_plan_bilinear_swizzled_other,
		  port_plan_bilinear_swizzled_other } };
	int kind = l->s.kind;
	/* the 8888 texels' parts at once (port_plan_bytes_four), where the
	   table's values match the vector division and the draw's
	   unit rounds to the nearest (its control word is the one the plan
	   begins in and the bands draw in) */
	l->bytes_four = port_bytes_four_exact && !(_mm_getcsr() & 0x6000) &&
		(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->s.bytes == 4 &&
		(l->read == PORT_PLAN_READ_ROWS || l->read == PORT_PLAN_READ_SWIZZLED);
	switch (l->read)
	{
	case PORT_PLAN_READ_ROWS:
	case PORT_PLAN_READ_SWIZZLED:
	{
		port_plan_reader const (*table)[PORT_TEXEL_DXT1] = l->read == PORT_PLAN_READ_ROWS ? rows : swizzled;
		int at = kind > 0 && kind < PORT_TEXEL_P8 ? kind : 0;
		l->point = table[0][at];
		l->bilinear = table[1][at];
		return;
	}
	case PORT_PLAN_READ_BLOCKS:
		l->point = kind == PORT_TEXEL_DXT1 ? port_plan_point_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_point_blocks_dxt3 : port_plan_point_blocks_dxt5;
		l->bilinear = kind == PORT_TEXEL_DXT1 ? port_plan_bilinear_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_bilinear_blocks_dxt3 : port_plan_bilinear_blocks_dxt5;
		return;
	default:
		l->point = port_plan_point_texel;
		l->bilinear = port_plan_bilinear_texel;
		return;
	}
}

/* port_sample's */
static inline __attribute__((always_inline)) port_vec port_plan_sample(struct port_plan_level const *l, float u,
	float v, int linear, struct port_plan_band *bb, DWORD stage)
{
	return linear ? l->bilinear(l, u, v, bb, stage) : l->point(l, u, v, bb, stage);
}

/* Sample a flat texture or one face of a cube map. The caller supplies
   that face's levels. u and v are in texels for a linear texture and
   fractions of the size otherwise. A linear mip filter blends adjacent
   levels by the fractional part of lod. */
static inline __attribute__((always_inline)) port_vec port_plan_sample_levels(struct port_pixel_state const *state,
	struct port_plan_level const *levels, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	struct port_plan_level const *l = &levels[0];
	struct port_sampler const *s = &l->s;
	if (!(lod > 0.0f))
	{
		if (!s->linear)
		{
			u *= l->width;
			v *= l->height;
		}
		return port_plan_sample(l, u, v, s->mag_filter == D3DTEXF_LINEAR, bb, stage);
	}
	{
		int linear = s->min_filter == D3DTEXF_LINEAR;
		DWORD first = (DWORD)lod;
		float part = lod - (float)first;
		port_vec out;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
		l = &levels[first];
		if (s->linear)
			out = port_plan_sample(l, u, v, linear, bb, stage);
		else
			out = port_plan_sample(l, u * l->width, v * l->height, linear, bb, stage);
		if (part > 0.0f)
		{
			struct port_plan_level const *n = &levels[first + 1];
			port_vec next = port_plan_sample(n, u * n->width, v * n->height, linear, bb, stage);
			out = out + (next - out) * port_vsplat(part);
			state->counts->mip_weighed++;
		}
		return out;
	}
}

static inline __attribute__((always_inline)) port_vec port_plan_sample_lod(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	return port_plan_sample_levels(state, t->level, u, v, lod, bb, stage);
}

/* a flat stage's read, or the mean of its reads (port_sample_flat's steps
   through the plan's levels) */
static __attribute__((noinline)) port_vec port_plan_sample_spread(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, struct port_plan_band *bb, DWORD stage)
{
	float lod, step[2];
	unsigned count = port_spread_of(state, stage, t->numbers, t->most, &lod, step), i;
	port_vec first = port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[0][count],
		v + step[1] * port_spread_at[0][count], lod, bb, stage), sum = port_vsplat(0.0f);
	if (count < 2)
		return first;
	for (i = 1; i < count; i++)
		sum = sum + (port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[i][count],
			v + step[1] * port_spread_at[i][count], lod, bb, stage) - first);
	return first + sum * port_vsplat(port_spread_over[count]);
}

/* ---- a cube map's place and level of detail in the plan: graphics_lod.h's
   cube_place and cube_rho with their products side by side, a product a
   lane: each lane takes the steps the scalar code takes, on the same
   numbers in the same order (a lane that repeats another's product gives
   the same bits) ---- */

#pragma STDC FP_CONTRACT OFF

/* port_lodc_cube_place's: the two products in one */
static inline __attribute__((always_inline)) void port_plan_cube_place(float const d[3], float *index, float *u,
	float *v, int *valid)
{
	struct port_lodc_face face;
	float parts[3];
	port_vec place;
	port_lodc_face_of(d, &face);
	port_lodc_face_parts(&face, d, parts);
	*index = face.is_x ? (face.plus_x ? 0.0f : 1.0f) : face.is_y ? (face.plus_y ? 2.0f : 3.0f) :
		(face.plus_z ? 4.0f : 5.0f);
	place = ((port_vec){ parts[0], parts[1], parts[0], parts[1] } * port_vsplat(1.0f / face.safe) + port_vsplat(1.0f)) *
		port_vsplat(0.5f);
	*u = place[0];
	*v = place[1];
	*valid = face.valid;
}

/* Returns the larger squared change in cube face coordinates across or
   down one pixel, measured in texels squared. point holds the direction,
   then its changes in x and y. */
float port_plan_cube_rho(float const point[3][4], float width, float height)
{
	struct port_lodc_face face;
	float parts[3], change[2][3];
	port_vec over, place, across, along, half, texels;
	port_lodc_face_of(point[0], &face);
	port_lodc_face_parts(&face, point[0], parts);
	port_lodc_face_parts(&face, point[1], change[0]);
	port_lodc_face_parts(&face, point[2], change[1]);
	over = port_vsplat(1.0f / face.safe);
	place = (port_vec){ parts[0], parts[1], parts[0], parts[1] } * over;
	across = (port_vec){ change[0][0], change[0][1], change[1][0], change[1][1] };
	along = (port_vec){ change[0][2], change[0][2], change[1][2], change[1][2] };
	half = (port_vec){ width * 0.5f, height * 0.5f, width * 0.5f, height * 0.5f };
	texels = ((across - place * along) * over) * half;
	return port_lodc_rho(texels[0], texels[1], texels[2], texels[3]);
}

/* Calculates the cube map's level of detail at a pixel and updates the
   same counts as port_lookup_lod_with. It uses the squared change and
   half its logarithm already calculated for the pixel or span. */
static float port_plan_cube_lod(struct port_pixel_state const *state, struct port_plan_band const *bb, DWORD stage,
	float const numbers[8])
{
	float lod;
	if (!state->point_set)
		return 0.0f;
	lod = port_stage_lod(bb->cube_rho[stage], bb->cube_half[stage], numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

#pragma STDC FP_CONTRACT DEFAULT

/* port_sample_cube's, through the face's levels (a face number past the
   sixth, which the place never gives, through port_sample_cube itself) */
static void port_plan_cube(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const direction[3], float lod, struct port_plan_band *bb, float out[4])
{
	float index, u, v;
	int valid;
	port_vec got;
	/* port_lodc_cube_place's steps, its products side by side */
	port_plan_cube_place(direction, &index, &u, &v, &valid);
	if (!valid)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	if ((DWORD)index >= 6)
	{
		port_sample_cube(state, stage, direction, lod, out);
		return;
	}
	got = port_plan_sample_levels(state, pt->faces[(DWORD)index], u, v, lod, bb, stage);
	memcpy(out, &got, 4 * sizeof(float));
	state->counts->cube_lookups++;
}

/* port_plan_textures for a draw whose stages are all flat textures through
   the plan's reads (plan->flat): each stage's mode 1 path alone, the same
   steps (the coordinates over q unless q is 0 or 1, the read at the stage's
   level of detail), without the loop's mode tests and its frame */
void port_plan_textures_flat(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
		float tu = texture[stage][0], tv = texture[stage][1];
		if (q != 1.0f)
		{
			float over = 1.0f / q;
			tu *= over;
			tv *= over;
		}
		if (plan->textures[stage].most > 1)
			r[PORT_REG_T0 + stage] = port_plan_sample_spread(state, &plan->textures[stage], tu, tv, bb, stage);
		else
			r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, &plan->textures[stage], tu, tv, state->lods[stage], bb,
				stage);
	}
}

/* ---- the texture stages: port_pixel_shade's, by their modes ----

   Each stage function below gives a stage's register what its mode reads for the pixel;
   NOW is what the register holds, which stays where a stage reads nothing. */

/* Return 1/q for the stage's fourth coordinate q. A zero q counts as 1. */
static inline float port_plan_over(float const place[4])
{
	return place[3] != 0.0f ? 1.0f / place[3] : 1.0f;
}

/* mode 1: a flat texture, or a light's depth map, at the stage's coordinates */
static port_vec port_plan_flat_stage(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const place[4], struct port_plan_band *bb, port_vec now)
{
	struct port_sampler const *s = &state->samplers[stage];
	float const over = port_plan_over(place);
	float t[4];
	if (pt->fast)
	{
		/* a product with 1 gives back what it multiplies, whatever
		   its value, so a q of 1 skips it */
		float u = place[0], v = place[1];
		if (over != 1.0f)
		{
			u *= over;
			v *= over;
		}
		return pt->most > 1 ? port_plan_sample_spread(state, pt, u, v, bb, stage) :
			port_plan_sample_lod(state, pt, u, v, state->lods[stage], bb, stage);
	}
	memcpy(t, &now, sizeof(t));
	if (s->kind == PORT_TEXEL_DEPTH24)
		port_sample_shadow(state, s, place, state->lods[stage], t);
	else
		port_sample_flat(state, s, stage, place[0] * over, place[1] * over, t);
	return port_vload(t);
}

/* mode 2: a volume, or a light's depth map */
static port_vec port_plan_volume_stage(struct port_pixel_state const *state, DWORD stage, float const place[4], port_vec now)
{
	struct port_sampler const *s = &state->samplers[stage];
	float const over = port_plan_over(place);
	float t[4];
	memcpy(t, &now, sizeof(t));
	if (s->kind == PORT_TEXEL_DEPTH24)
		port_sample_shadow(state, s, place, state->lods[stage], t);
	else
		port_sample_volume(state, s, place[0] * over, place[1] * over, place[2] * over, state->lods[stage], t);
	return port_vload(t);
}

/* a cube map at a DIRECTION (modes 3, 11 and 12) */
static port_vec port_plan_cube_stage(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const direction[3], float lod, struct port_plan_band *bb, port_vec now)
{
	float t[4];
	memcpy(t, &now, sizeof(t));
	if (pt->cube_fast)
		port_plan_cube(state, pt, stage, direction, lod, bb, t);
	else
		port_sample_cube(state, stage, direction, lod, t);
	return port_vload(t);
}

/* a flat texture at the place U, V (modes 6 and 9) */
static port_vec port_plan_placed_stage(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float u, float v, float lod, struct port_plan_band *bb, port_vec now)
{
	float t[4];
	if (pt->fast)
		return port_plan_sample_lod(state, pt, u, v, lod, bb, stage);
	memcpy(t, &now, sizeof(t));
	port_sample_lod(state, &state->samplers[stage], 0, u, v, lod, t);
	return port_vload(t);
}

/* modes 17, 9, 11 and 12 (port_dot_place) */
static port_vec port_plan_dot_stage(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const texture[4][4], struct port_plan_band *bb, port_vec const *r, struct port_dots *dots)
{
	DWORD const mode = state->texture_modes[stage];
	port_vec const now = r[PORT_REG_T0 + stage];
	float texel[4], third[4], place[3], lod;
	memcpy(texel, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(texel));
	memcpy(third, &r[PORT_REG_T0 + state->input_textures[3]], sizeof(third));
	if (!port_dot_place(state, stage, texture, texel, third, dots, place))
		return now;
	lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])dots->vector, pt->numbers);
	return mode == 9 ? port_plan_placed_stage(state, pt, stage, place[0], place[1], lod, bb, now) :
		port_plan_cube_stage(state, pt, stage, place, lod, bb, now);
}

/* a pixel's texture stages, into the registers */
void port_plan_textures(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	struct port_dots dots;
	DWORD u;
	if (plan->looks_up)
		memset(&dots, 0, sizeof(dots));
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD const stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *pt = &plan->textures[stage];
		float const *place = texture[stage];
		port_vec *into = &r[PORT_REG_T0 + stage];
		if (mode == 4)
			*into = port_vclamp(port_vload(place), 0.0f, 1.0f);
		else if (mode > 6)
			*into = port_plan_dot_stage(state, pt, stage, texture, bb, r, &dots);
		else if (!state->samplers[stage].on)
			continue;
		else if (mode == 1)
			*into = port_plan_flat_stage(state, pt, stage, place, bb, *into);
		else if (mode == 2)
			*into = port_plan_volume_stage(state, stage, place, *into);
		else if (mode == 3)
			/* (its level: port_lookup_lod_with's steps, rho and half its logarithm from
			   port_pixel_plan_lods_at or port_pixel_plan_span_lods) */
			*into = port_plan_cube_stage(state, pt, stage, place, port_plan_cube_lod(state, bb, stage, pt->numbers), bb, *into);
		else if (mode == 6)
		{
			float source[4], moved[2];
			memcpy(source, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(source));
			port_pixel_push(stage, place, source, moved);
			*into = port_plan_placed_stage(state, pt, stage, moved[0], moved[1], state->lods[stage], bb, *into);
		}
	}
}
