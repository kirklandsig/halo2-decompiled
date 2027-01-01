/* port/graphics/graphics_texel_reads.c decodes texture data and filters samples for one pixel at a time.
   Start at port_texel for one texture element (texel) of any supported format or port_sampler_decode
   for a whole level of a flat texture, a cube face or a volume slice.

   For filtered reads, start at port_sample_flat, port_sample_volume, port_sample_cube or port_sample_shadow.
   The last compares depth texels with a reference. graphics_samplers.c sets up the samplers.
   These reads provide the reference for graphics_wide.c. */

#include <math.h>
#include <string.h>

#include "graphics_plan.h"
#include "graphics_shader_internal.h"   /* PORT_LOD_FIELDS and PORT_SHADER_COMPARE_LESS */

/* ---- a channel's steps as values ---- */

/* Tables that turn a channel's whole number into its value: a channel of
   n + 1 steps is divided by n. Each step is divided once, ahead (the same
   single-precision division, so the same values) */
float port_over_255[256], port_over_63[64], port_over_31[32], port_over_15[16];

__attribute__((constructor)) static void port_pixel_tables(void)
{
	int i;
	for (i = 0; i < 256; i++)
		port_over_255[i] = (float)i / 255.0f;
	for (i = 0; i < 64; i++)
		port_over_63[i] = (float)i / 63.0f;
	for (i = 0; i < 32; i++)
		port_over_31[i] = (float)i / 31.0f;
	for (i = 0; i < 16; i++)
		port_over_15[i] = (float)i / 15.0f;
}

/* ---- a texel ---- */

/* the offset of a texel in a swizzled level (bitmap_get_swizzled_offsets's order;
   graphics_target.c's swizzled targets use it too) */
DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height)
{
	/* Each dimension has a four-bit exponent in the texture header, so even the
	   longer side needs at most 15 bits. Interleave the bits common to both
	   sides (x even, y odd), then append the longer side's remaining bits. */
	DWORD const wbits = port_size_bits(width), hbits = port_size_bits(height);
	DWORD const common = wbits < hbits ? wbits : hbits;
	DWORD const mask = (1u << common) - 1u, out = 2 * common;
	DWORD offset = port_spread_bits(x & mask) | (port_spread_bits(y & mask) << 1);
	if (wbits > common)
		offset |= (x >> common) << out;
	else if (hbits > common)
		offset |= (y >> common) << out;
	return offset;
}

/* Copy a row from the swizzled image to pixels, or write pixels back into the image when back is set. */
void port_swizzled_row(DWORD *image, DWORD row, DWORD width, DWORD height, DWORD *pixels, int back)
{
	/* SIDE has the bits a column's number is spread over: a subtraction of it
	   under that mask goes on to the next column */
	DWORD *const at = image + port_swizzle(0, row, width, height), side = port_swizzle(width - 1, 0, width, height);
	DWORD column, across = 0;
	for (column = 0; column < width; column++, across = (across - side) & side)
		if (back)
			at[across] = pixels[column];
		else
			pixels[column] = at[across];
}

/* the offset of a texel in a swizzled volume level, as the public
   descriptions of the graphics unit's texture layout give it: the bits of
   x, y and z dealt in turn from the lowest, each dimension dropping out
   when its bits run out (so a volume one slice deep is port_swizzle's
   order). The game's own volumes are swizzled in its maps' data; the one
   it makes itself (placeholder_textures_create's 4 x 4 x 4) it fills word by word with
   two colors in turn. */
DWORD port_swizzle3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
{
	DWORD offset = 0, bit, out = 0;
	DWORD const wbits = port_size_bits(width), hbits = port_size_bits(height), dbits = port_size_bits(depth);
	for (bit = 0; bit < wbits || bit < hbits || bit < dbits; bit++)
	{
		if (bit < wbits)
			offset |= ((x >> bit) & 1u) << out++;
		if (bit < hbits)
			offset |= ((y >> bit) & 1u) << out++;
		if (bit < dbits)
			offset |= ((z >> bit) & 1u) << out++;
	}
	return offset;
}

/* Read a little-endian color or depth word without assuming alignment. */
static inline __attribute__((always_inline)) unsigned port_texel_u32(BYTE const *p)
{
	return port_word16(p) | (port_word16(p + 2) << 16);
}

/* Locate a 4 by 4 block of compressed texels. DXT3 and DXT5 put eight bytes of alpha before the colors. */
static inline __attribute__((always_inline)) BYTE const *port_dxt_block(struct port_sampler const *s, DWORD bx, DWORD by)
{
	DWORD const bytes = port_wide_block_bytes(s->kind);
	return s->bits + by * s->pitch + bx * bytes;
}

struct port_dxt_palette
{
	unsigned a[3], b[3];
	int four_colors;
};

/* Expand the two endpoints and return the four rows of color indices. */
static inline __attribute__((always_inline)) BYTE const *port_dxt_endpoints(BYTE const *block, int kind,
	struct port_dxt_palette *palette)
{
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned const c0 = port_word16(colors), c1 = port_word16(colors + 2);
	port_565(c0, palette->a);
	port_565(c1, palette->b);
	palette->four_colors = kind != PORT_TEXEL_DXT1 || c0 > c1;
	return colors + 4;
}

/* Decode one color index. In three-color DXT1 blocks the last index is transparent black. */
static inline __attribute__((always_inline)) void port_dxt_color(struct port_dxt_palette const *palette,
	unsigned index, unsigned rgb[3])
{
	unsigned const *a = palette->a, *b = palette->b;
	unsigned i;
	for (i = 0; i < 3; i++)
	{
		if (index == 0)
			rgb[i] = a[i];
		else if (index == 1)
			rgb[i] = b[i];
		else if (palette->four_colors)
			rgb[i] = index == 2 ? (2 * a[i] + b[i]) / 3 : (a[i] + 2 * b[i]) / 3;
		else
			rgb[i] = index == 2 ? (a[i] + b[i]) / 2 : 0;
	}
}

/* Expand the texel's four alpha bits to a byte. */
static inline __attribute__((always_inline)) unsigned port_dxt3_alpha(BYTE const *block, unsigned x, unsigned y)
{
	return ((block[y * 2 + x / 2] >> (4 * (x & 1))) & 15) * 17;
}

/* Read the sixteen three-bit alpha codes, starting just past the two endpoints. */
static inline __attribute__((always_inline)) uint64_t port_dxt5_codes(BYTE const *block)
{
	uint64_t bits = 0;
	unsigned i;
	for (i = 0; i < 6; i++)
		bits |= (uint64_t)block[2 + i] << (8 * i);
	return bits;
}

/* Decode a DXT5 alpha code. Endpoint order selects sevenths or fifths with explicit transparent and opaque values. */
static inline __attribute__((always_inline)) unsigned port_dxt5_alpha(unsigned a0, unsigned a1, unsigned code)
{
	if (code == 0)
		return a0;
	if (code == 1)
		return a1;
	if (a0 > a1)
		return ((8 - code) * a0 + (code - 1) * a1) / 7;
	if (code == 6)
		return 0;
	if (code == 7)
		return 255;
	return ((6 - code) * a0 + (code - 1) * a1) / 5;
}

/* Convert the decoded RGB and alpha bytes to four fractions of 255. */
static inline __attribute__((always_inline)) void port_dxt_channels(unsigned const rgb[3], unsigned alpha, float out[4])
{
	out[0] = port_over_255[rgb[0] & 255];
	out[1] = port_over_255[rgb[1] & 255];
	out[2] = port_over_255[rgb[2] & 255];
	out[3] = port_over_255[alpha & 255];
}

/* Decode just the requested texel of a compressed block. */
static void port_block_texel(struct port_sampler const *s, DWORD x, DWORD y, float out[4])
{
	BYTE const *block = port_dxt_block(s, x / 4, y / 4);
	struct port_dxt_palette palette;
	BYTE const *indices = port_dxt_endpoints(block, s->kind, &palette);
	unsigned const index = (indices[y & 3] >> (2 * (x & 3))) & 3;
	unsigned rgb[3], alpha = 255;
	port_dxt_color(&palette, index, rgb);
	if (!palette.four_colors && index == 3)
		alpha = 0;
	else if (s->kind == PORT_TEXEL_DXT3)
		alpha = port_dxt3_alpha(block, x & 3, y & 3);
	else if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned const bit = 3 * ((y & 3) * 4 + (x & 3));
		unsigned const code = (unsigned)(port_dxt5_codes(block) >> bit) & 7;
		alpha = port_dxt5_alpha(block[0], block[1], code);
	}
	port_dxt_channels(rgb, alpha, out);
}

/* the shadow compare of a depth texel: the texel's 24-bit depth against
   the read's reference, under D3DRS_SHADOWFUNC's function (the public
   OpenGL numbers, as the game's other compare states: 0x200 never to 0x207
   always; any other value never), 1 where it holds. The texel's depth is
   on the left: the game draws its shadow map with the depth cleared to
   1.0, the largest depth, and a depth offset of 550 and a slope of 2
   (shadow_map_states_begin), and reads it in the shadow receivers' pass (render mode 11,
   before the light adds its color) under 0x204, greater. The clear or
   offset depth gives 1, lit, only if it exceeds the reference. The game's
   own passes support this choice (see docs/picture_rules.md). */
static int port_shadow_test(DWORD function, DWORD depth, float reference)
{
	float d = (float)depth;
	switch (function)
	{
	case PORT_SHADER_COMPARE_LESS: return d < reference;
	case D3DCMP_EQUAL: return d == reference;
	case D3DCMP_LESSEQUAL: return d <= reference;
	case D3DCMP_GREATER: return d > reference;
	case D3DCMP_NOTEQUAL: return d != reference;
	case D3DCMP_GREATEREQUAL: return d >= reference;
	case D3DCMP_ALWAYS: return 1;
	}
	return 0;
}

/* a byte as a signed number: two's complement, and twice the value over 255
   (public tests on the console's hardware read 2, 128 and 254 of 255 for
   the bytes 1, 0x40 and 0x7f), so 0x7f is a little short of 1 and 0x80 a
   little below -1 */
static inline float port_pair_part(BYTE byte)
{
	int value = byte >= 128 ? (int)byte - 256 : (int)byte;
	return (float)(2 * value) / 255.0f;
}

/* Map an RGBA channel index to the four bits taken from the top of D3DTSS_COLORSIGN.
   The sampler puts alpha in the lowest bit, followed by red, green and blue. */
static inline __attribute__((always_inline)) unsigned port_texel_sign_bit(int channel)
{
	return channel == 3 ? 1u : 2u << channel;
}

/* Decode one uncompressed texel at p into four floats in out, in red,
   green, blue, alpha order. For a pair of bytes, s->kind includes the
   sign bits and this function applies them. The caller applies s->signs
   after this read. */
void port_texel_bytes(struct port_sampler const *s, BYTE const *p, float out[4])
{
	unsigned v;
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
		v = port_texel_u32(p);
		port_word_color(v, out);
		if (s->kind == PORT_TEXEL_XRGB8888)
			out[3] = 1.0f;
		break;
	case PORT_TEXEL_ARGB4444:
		v = port_word16(p);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		break;
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
		v = port_word16(p);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = s->kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		break;
	case PORT_TEXEL_RGB565:
		v = port_word16(p);
		out[0] = port_over_31[(v >> 11) & 31];
		out[1] = port_over_63[(v >> 5) & 63];
		out[2] = port_over_31[v & 31];
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_Y8:
		out[0] = out[1] = out[2] = port_over_255[p[0]];
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_AY8:
		out[0] = out[1] = out[2] = out[3] = port_over_255[p[0]];
		break;
	case PORT_TEXEL_A8:
		out[0] = out[1] = out[2] = 1.0f;
		out[3] = port_over_255[p[0]];
		break;
	case PORT_TEXEL_A8Y8:
		out[0] = out[1] = out[2] = port_over_255[p[0]];
		out[3] = port_over_255[p[1]];
		break;
	case PORT_TEXEL_DEPTH24:
		v = port_texel_u32(p);
		/* the drawing backend's image: the depth itself (24 bits: a float
		   holds it whole), which its shaders compare */
		if (s->shadow_function == PORT_SHADOW_RAW)
			out[0] = out[1] = out[2] = out[3] = (float)(v >> 8);
		else
			out[0] = out[1] = out[2] = out[3] = port_shadow_test(s->shadow_function, v >> 8, s->shadow_reference) ?
				1.0f : 0.0f;
		break;
	case PORT_TEXEL_P8:
		if (s->palette)
			port_word_color(s->palette[p[0]], out);
		else
			out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	default:
		if (s->kind >= PORT_TEXEL_PAIR && s->kind < PORT_TEXEL_DXT1)
		{
			unsigned signed_parts = (unsigned)s->kind - PORT_TEXEL_PAIR;
			out[0] = signed_parts & port_texel_sign_bit(0) ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[1] = signed_parts & port_texel_sign_bit(1) ? port_pair_part(p[1]) : port_over_255[p[1]];
			out[2] = signed_parts & port_texel_sign_bit(2) ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[3] = signed_parts & port_texel_sign_bit(3) ? port_pair_part(p[1]) : port_over_255[p[1]];
			break;
		}
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	}
}

/* Turns the parts named in signs into signed numbers, each by its byte as a
   pair's are (a part of fewer bits by the byte it stands for). The bits: 1
   the alpha, 2 the red, 4 the green, 8 the blue */
static __attribute__((noinline)) void port_texel_signs(unsigned signs, float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
		if (signs & port_texel_sign_bit(c))
			out[c] = port_pair_part((BYTE)lrintf(out[c] * 255.0f));
}

/* one texel, at whole texel x and y (already inside the level) */
void port_texel(struct port_sampler const *s, DWORD x, DWORD y,
	float out[4])
{
	if (s->kind >= PORT_TEXEL_DXT1)
		port_block_texel(s, x, y, out);
	else
	{
		DWORD const offset = s->swizzled ? port_swizzled_texel_offset(s, x, y) * s->bytes :
			y * s->pitch + x * s->bytes;
		port_texel_bytes(s, s->bits + offset, out);
	}
	if (s->signs)
		port_texel_signs(s->signs, out);
}

/* one texel of a volume, at whole texel x, y and slice z (already inside
   the level): a swizzled level in port_swizzle3's order, a compressed one
   as consecutive slices of blocks (port_level_shape in graphics_formats.c) */
static void port_texel3(struct port_sampler const *s, DWORD x, DWORD y, DWORD z, float out[4])
{
	if (s->kind >= PORT_TEXEL_DXT1 || !s->swizzled)
	{
		struct port_sampler slice;
		memcpy(&slice, s, offsetof(struct port_sampler, mips));
		slice.bits += (size_t)z * s->slice;
		port_texel(&slice, x, y, out);
		return;
	}
	port_texel_bytes(s, s->bits + port_swizzle3(x, y, z, s->width, s->height, s->depth) * s->bytes, out);
	if (s->signs)
		port_texel_signs(s->signs, out);
}

static inline __attribute__((always_inline)) void port_texel_at(struct port_sampler const *s, long i, long j,
	float out[4])
{
	DWORD x, y;
	if (!port_address(s->address_u, i, s->width, &x) || !port_address(s->address_v, j, s->height, &y))
	{
		port_word_color(s->border, out);
		return;
	}
	port_texel(s, x, y, out);
}

/* Blend two texels across each row and then down between rows, one vector for all four channels. */
static inline __attribute__((always_inline)) port_vec port_filter_four(float const t00[4], float const t10[4],
	float const t01[4], float const t11[4], float across, float down)
{
	port_vec const top = port_vload(t00) + (port_vload(t10) - port_vload(t00)) * port_vsplat(across);
	port_vec const bottom = port_vload(t01) + (port_vload(t11) - port_vload(t01)) * port_vsplat(across);
	return top + (bottom - top) * port_vsplat(down);
}

/* the texture at a coordinate in texels (u, v): the nearest texel (point)
   or the four around it weighed (linear), texel centers at the half */
void port_sample(struct port_sampler const *s, float u, float v, int linear, float out[4])
{
	if (!linear)
	{
		port_texel_at(s, port_texel_whole(port_floorf(u)), port_texel_whole(port_floorf(v)), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f;
		float iu = port_floorf(fu), iv = port_floorf(fv);
		float a = fu - iu, b = fv - iv;
		float t00[4], t10[4], t01[4], t11[4];
		long i = port_texel_whole(iu), j = port_texel_whole(iv);
		port_vec weighed;
		port_texel_at(s, i, j, t00);
		port_texel_at(s, i + 1, j, t10);
		port_texel_at(s, i, j + 1, t01);
		port_texel_at(s, i + 1, j + 1, t11);
		weighed = port_filter_four(t00, t10, t01, t11, a, b);
		memcpy(out, &weighed, sizeof(weighed));
	}
}

static void port_texel3_at(struct port_sampler const *s, long i, long j, long k, float out[4])
{
	DWORD x, y, z;
	if (!port_address(s->address_u, i, s->width, &x) || !port_address(s->address_v, j, s->height, &y) ||
		!port_address(s->address_w, k, s->depth, &z))
	{
		port_word_color(s->border, out);
		return;
	}
	port_texel3(s, x, y, z, out);
}

/* a volume at a coordinate in texels (u, v, w): the nearest texel
   (point), or the eight around it weighed (linear): in each of the two
   slices as port_sample weighs four, then the two slices by the third
   part */
void port_sample3(struct port_sampler const *s, float u, float v, float w, int linear, float out[4])
{
	if (!linear)
	{
		port_texel3_at(s, port_texel_whole(port_floorf(u)), port_texel_whole(port_floorf(v)),
			port_texel_whole(port_floorf(w)), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f, fw = w - 0.5f;
		float iu = port_floorf(fu), iv = port_floorf(fv), iw = port_floorf(fw);
		float a = fu - iu, b = fv - iv, d = fw - iw;
		port_vec slices[2], weighed;
		long i = port_texel_whole(iu), j = port_texel_whole(iv), k = port_texel_whole(iw);
		int n;
		for (n = 0; n < 2; n++)
		{
			float t00[4], t10[4], t01[4], t11[4];
			port_texel3_at(s, i, j, k + n, t00);
			port_texel3_at(s, i + 1, j, k + n, t10);
			port_texel3_at(s, i, j + 1, k + n, t01);
			port_texel3_at(s, i + 1, j + 1, k + n, t11);
			slices[n] = port_filter_four(t00, t10, t01, t11, a, b);
		}
		weighed = slices[0] + (slices[1] - slices[0]) * port_vsplat(d);
		memcpy(out, &weighed, sizeof(weighed));
	}
}

/* ---- a whole level's texels ---- */

/* Set up out to read texels from one level of sampler. Use level zero
   if the requested level is outside the table. The copy keeps the level
   count but omits the table because texel reads do not need it.
   Use the original sampler to select another level. */
void port_sampler_level_of(struct port_sampler const *sampler, DWORD level, struct port_sampler *out)
{
	memcpy(out, sampler, offsetof(struct port_sampler, mips));
	if (level && level < sampler->mip_levels)
	{
		out->bits += sampler->mips[level].offset;
		out->width = sampler->mips[level].width;
		out->height = sampler->mips[level].height;
		out->pitch = sampler->mips[level].pitch;
		out->size = sampler->mips[level].size;
		out->depth = sampler->mips[level].depth;
		out->slice = sampler->mips[level].slice;
	}
}

/* Decode sixteen texels in row order, computing the color and DXT5 alpha tables once per block. */
static void port_block_texels(struct port_sampler const *s, DWORD bx, DWORD by, float out[16][4])
{
	BYTE const *block = port_dxt_block(s, bx, by);
	struct port_dxt_palette palette;
	BYTE const *indices = port_dxt_endpoints(block, s->kind, &palette);
	unsigned rgb[4][3], alphas[8], t;
	uint64_t bits = 0;
	for (t = 0; t < 4; t++)
		port_dxt_color(&palette, t, rgb[t]);
	if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned code;
		bits = port_dxt5_codes(block);
		for (code = 0; code < 8; code++)
			alphas[code] = port_dxt5_alpha(block[0], block[1], code);
	}
	for (t = 0; t < 16; t++)
	{
		unsigned x = t & 3, y = t >> 2, index = (indices[y] >> (2 * x)) & 3, alpha = 255;
		if (!palette.four_colors && index == 3)
			alpha = 0;
		else if (s->kind == PORT_TEXEL_DXT3)
			alpha = port_dxt3_alpha(block, x, y);
		else if (s->kind == PORT_TEXEL_DXT5)
			alpha = alphas[(unsigned)(bits >> (3 * t)) & 7];
		port_dxt_channels(rgb[index], alpha, out[t]);
	}
}

void port_sampler_decode(struct port_sampler const *sampler, DWORD level, DWORD face, float *out)
{
	struct port_sampler s;
	DWORD x, y;
	port_sampler_level_of(sampler, level, &s);
	if (s.volume)
	{
		/* a volume's slice face of the level */
		for (y = 0; y < s.height; y++)
			for (x = 0; x < s.width; x++, out += 4)
				port_texel3(&s, x, y, face, out);
		return;
	}
	s.bits += (size_t)face * s.face_bytes;
	if (s.kind >= PORT_TEXEL_DXT1 && s.kind <= PORT_TEXEL_DXT5 && !s.signs && port_decode_mode())
	{
		/* each block once, its texels inside the level put in their places
		   (the rows of WIDTH texels, as below) */
		float texels[16][4];
		DWORD bx, by, i, j;
		for (by = 0; by < (s.height + 3) / 4; by++)
			for (bx = 0; bx < (s.width + 3) / 4; bx++)
			{
				port_block_texels(&s, bx, by, texels);
				for (j = 0; j < 4 && by * 4 + j < s.height; j++)
					for (i = 0; i < 4 && bx * 4 + i < s.width; i++)
						memcpy(out + 4 * ((size_t)(by * 4 + j) * s.width + bx * 4 + i), texels[j * 4 + i],
							sizeof(texels[0]));
			}
		return;
	}
	for (y = 0; y < s.height; y++)
		for (x = 0; x < s.width; x++, out += 4)
			port_texel(&s, x, y, out);
}

/* ---- a level's and a texture's filtered reads ---- */

/* one level of a sampler's texture, or of one face of a cube map
   (face_offset bytes after the first face, its edges clamped), as a
   sampler of its own */
void port_sampler_face_level(struct port_sampler const *s, DWORD level, size_t face_offset,
	struct port_sampler *out)
{
	port_sampler_level_of(s, level, out);
	if (s->cube)
	{
		out->bits += face_offset;
		out->address_u = out->address_v = D3DTADDRESS_CLAMP;
	}
}

/* For a positive level of detail, return the first mip level and the weight of the next.
   Each mip level halves the texture dimensions down to a minimum of one texel.
   At the last level or without linear mip filtering the first level supplies the whole sample. */
static inline __attribute__((always_inline)) DWORD port_first_mip(struct port_sampler const *s, float lod, float *part)
{
	DWORD first = (DWORD)lod;
	if (first >= s->mip_levels)
		first = s->mip_levels - 1;
	*part = s->mip_filter == D3DTEXF_LINEAR && first + 1 < s->mip_levels ? lod - (float)first : 0.0f;
	return first;
}

/* Blend the next smaller mip level into the first sample and count the blend. */
static inline __attribute__((always_inline)) void port_blend_mips(struct port_pixel_state const *state,
	float out[4], float const next[4], float part)
{
	int c;
	for (c = 0; c < 4; c++)
		out[c] = out[c] + (next[c] - out[c]) * part;
	state->counts->mip_weighed++;
}

/* Read the selected level of a flat texture or cube face. Only linear layouts already use texel units.
   A flat texture at level zero needs no copy of the sampler. */
static inline __attribute__((always_inline)) void port_sample_face(struct port_sampler const *s, size_t face_offset,
	DWORD first, float u, float v, int weigh_four, float out[4])
{
	struct port_sampler level;
	struct port_sampler const *from = s;
	if (first || s->cube)
	{
		port_sampler_face_level(s, first, face_offset, &level);
		from = &level;
	}
	if (!s->linear)
	{
		u *= (float)from->width;
		v *= (float)from->height;
	}
	port_sample(from, u, v, weigh_four, out);
}

/* Reads a texture at u, v through a level of detail: a flat texture, or one
   face of a cube map. u and v are in texels for a linear texture (s->linear)
   and in fractions of the size otherwise. The linear filter is another
   thing: it weighs four texels. A linear texture has one level, so no
   second level is weighed in for it. The level of detail (a triangle's or a
   pixel's on the stage: port_pixel_lods, port_pixel_lods_at,
   port_lookup_lod) says how: at 0 or below, or for NaN, the magnifying
   filter on level 0. Above 0, the minifying filter on the level the whole
   part names, at most the last. With linear mip filtering, weigh in the
   next level by the fraction left over if there is a next level. */
void port_sample_lod(struct port_pixel_state const *state, struct port_sampler const *s, size_t face_offset,
	float u, float v, float lod, float out[4])
{
	DWORD first;
	float part;
	int weigh_four;
	/* Magnification (also for NaN) never needs a second level. */
	if (!(lod > 0.0f))
	{
		port_sample_face(s, face_offset, 0, u, v, s->mag_filter == D3DTEXF_LINEAR, out);
		return;
	}
	weigh_four = s->min_filter == D3DTEXF_LINEAR;
	first = port_first_mip(s, lod, &part);
	port_sample_face(s, face_offset, first, u, v, weigh_four, out);
	if (part > 0.0f)
	{
		/* A second level always takes fractional coordinates. Linear layouts have one level. */
		struct port_sampler level;
		float next[4];
		port_sampler_face_level(s, first + 1, face_offset, &level);
		port_sample(&level, u * (float)level.width, v * (float)level.height, weigh_four, next);
		port_blend_mips(state, out, next, part);
	}
}

/* Reads a depth texture through the shadow compare. The place is the first
   two coordinates over q, in texels for a linear map, as the game's own
   shadow map is (its render target entry 9, PORT_SHADOW_FORMAT). The read
   goes through the stage's filter and address modes, and each texel is
   compared with the third coordinate over q (port_shadow_test), which a copy
   of the sampler carries (one level). When q is zero, all three
   coordinates stay unchanged. The game reads its maps so under
   texture mode 2 (its light passes' programs, PSTextureModes 0x22); mode 1
   reads them the same */
void port_sample_shadow(struct port_pixel_state const *state, struct port_sampler const *s,
	float const coordinates[4], float lod, float out[4])
{
	struct port_sampler compare;
	float over = coordinates[3] != 0.0f ? 1.0f / coordinates[3] : 1.0f;
	memcpy(&compare, s, offsetof(struct port_sampler, mips));
	compare.mip_levels = 1;
	compare.shadow_reference = coordinates[2] * over;
	port_sample_lod(state, &compare, 0, coordinates[0] * over, coordinates[1] * over, lod, out);
	state->counts->shadow_lookups++;
}

/* a volume at u, v, w (fractions of its size; u and v in texels for a
   linear texture) through the stage's level of detail, as port_sample_lod
   reads a flat texture: the level of detail is the flat texture's, from
   the changes of the first two coordinates alone (a choice: the game's
   code shows no rule for a volume's level), and each level is its own
   depth deep (half the one before, one slice at least) */
void port_sample_volume(struct port_pixel_state const *state, struct port_sampler const *s, float u, float v,
	float w, float lod, float out[4])
{
	struct port_sampler level;
	DWORD first = 0;
	float part = 0.0f;
	int weigh_eight = s->mag_filter == D3DTEXF_LINEAR;
	if (lod > 0.0f)
	{
		weigh_eight = s->min_filter == D3DTEXF_LINEAR;
		first = port_first_mip(s, lod, &part);
	}
	port_sampler_level_of(s, first, &level);
	port_sample3(&level, s->linear ? u : u * (float)level.width, s->linear ? v : v * (float)level.height,
		w * (float)level.depth, weigh_eight, out);
	if (part > 0.0f)
	{
		float next[4];
		port_sampler_level_of(s, first + 1, &level);
		port_sample3(&level, u * (float)level.width, v * (float)level.height, w * (float)level.depth, weigh_eight, next);
		port_blend_mips(state, out, next, part);
	}
	state->counts->volume_lookups++;
}

/* a cube map at a direction, as the public cube map rules give it: the
   face follows the largest absolute component and its sign (the faces in the
   order +x, -x, +y, -y, +z, -z, D3DCUBEMAP_FACES' numbers 0 to 5:
   placeholder_textures_create's face loop locks them in that order); the other two
   parts over the largest give the place on the face, from -1 to 1, which
   becomes 0 to 1 across the face (graphics_lod.h's cube_place, which the
   drawing backend's shader takes too). Within a face the texels are read
   as a flat texture's with the edges clamped, at the read's level of
   detail. A zero direction gives four zeros. */
void port_sample_cube(struct port_pixel_state const *state, DWORD stage, float const direction[3], float lod,
	float out[4])
{
	struct port_sampler const *s = &state->samplers[stage];
	float index, u, v;
	int valid;
	port_lodc_cube_place(direction, &index, &u, &v, &valid);
	if (!valid)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	port_sample_lod(state, s, (size_t)(DWORD)index * s->face_bytes, u, v, lod, out);
	state->counts->cube_lookups++;
}

/* Samples a flat texture at the pixel. With a limit of one sample, use the stage's level of detail.
   Otherwise port_spread_of supplies the sample count, level of detail and step in u and v.
   Average the samples at the offsets in port_spread_at along that step. */
void port_sample_flat(struct port_pixel_state const *state, struct port_sampler const *s, DWORD stage, float u,
	float v, float out[4])
{
	float numbers[PORT_LOD_FIELDS], lod, step[2], sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, next[4];
	DWORD most = s->cube || s->volume ? 1 : port_sampler_spread(s);
	unsigned count, i;
	int c;
	if (most < 2)
	{
		port_sample_lod(state, s, 0, u, v, state->lods[stage], out);
		return;
	}
	port_stage_lod_numbers(s, numbers);
	count = port_spread_of(state, stage, numbers, most, &lod, step);
	port_sample_lod(state, s, 0, u + step[0] * port_spread_at[0][count],
		v + step[1] * port_spread_at[0][count], lod, out);
	if (count < 2)
		return;

	/* Sum differences from the first read so a uniform color keeps its exact value. */
	for (i = 1; i < count; i++)
	{
		port_sample_lod(state, s, 0, u + step[0] * port_spread_at[i][count],
			v + step[1] * port_spread_at[i][count], lod, next);
		for (c = 0; c < 4; c++)
			sum[c] = sum[c] + (next[c] - out[c]);
	}
	for (c = 0; c < 4; c++)
		out[c] = out[c] + sum[c] * port_spread_over[count];
}
