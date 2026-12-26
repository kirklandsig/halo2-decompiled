/* port/graphics/graphics_samplers.c: the textures of a draw's four stages, as the
   software drawing reads them: a texture's format, size, levels and the stage's
   states made one record (struct port_sampler), a texel of any format, and the
   filtered reads: a flat texture, a volume, a cube map, a depth map through the
   shadow compare. One pixel at a time: the plain way, which graphics_plan_reads.c
   and graphics_wide.c are held against.

   What the game's code shows:
   - The loading text (text_draw_characters through interface_quad_set_material) sets its font
     on stage 0: the 256 x 256 bitmap font_render_cache_initialize makes (bitmap format 9,
     flags 0x810: linear), which g_texture_hardware_format_table makes device format 0x1d, 16 bits
     a pixel (g_bitmap_bits_per_pixel_table). font_render_cache_add_character writes each glyph into it through
     the lock, row after row at the pitch the lock gives, with a border of
     0x0fff words around it: a transparent white, so the top four bits are
     the alpha and the other three groups of four the colour.
   - A linear texture's coordinates are in texels and a swizzled one's in
     fractions of its size: interface_quad_set_material scales the vertex program's
     texture coordinates by 1 when the bitmap's flags have 0x10 (linear)
     and by one over the width and height when not (text_draw_characters's
     material +0x40 and +0x44; the program's register 85).
   - A swizzled texture's texels are in the order bitmap_get_swizzled_offsets gives: the
     column's bits on the even bits of the offset, the row's on the odd
     ones, as far as the shorter side's bits go, then the longer side's
     remaining bits above them.
   - The stage states the game sets (interface_quad_set_material): the address modes
     1 (wrap) or 3 (clamp), the filters 1 (point) or 2 (linear).
   - A cube map's header has bit 2 of the format word set
     (texture_cache_bitmap_build_texture: 0xd for bitmap type 2); the
     game makes its own cube maps with texture_build_cubemap and locks a face
     and a level. In the whole game a few draws have a
     cube map on a stage whose mode reads a flat texture, with a program
     that takes the stage's texel: read as the first face (a choice,
     port_sampler_setup).
   - The mip levels: texture_cache_bitmap_build_texture gives a map's
     texture one level more than bitmap_get_mipmap_count's number, over
     the map's pixel data, where the levels follow one another with
     nothing between (bitmap_locate_pixel finds a level's pixel by adding up
     the levels before it, each half the size of the one before and never
     below one texel, or one block of four for a compressed bitmap).
     texture_stage_set_sampler_flags sets the mip filter with the other two (1 point or 2
     linear), render_filter_depth_of_field and light_transfer_set_section_offsets's draws set it to 0 (no
     levels), and the level bias and the largest level are 0 wherever the
     code gives a value (shader_state_apply_samplers passes a material's own).

   What each format code's channels hold, and a cube map's faces, follow the public,
   open-source descriptions of the graphics unit and the public texture
   specifications, said here in the port's own words; every value above agrees with
   them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

struct port_pixel_counts port_pixel_counts;
struct port_pixel_unread port_pixel_unread;

/* ---- the same numbers in fewer steps ---- */

/* (the largest whole number not above x is graphics_pixel.h's port_floorf) */

/* a channel of n + 1 steps to its value: the division by n, once for
   each step (the same single-precision division, so the same values) */
float port_over_255[256], port_over_63[64], port_over_31[32], port_over_15[16];

/* 1 when a byte as a float divided by 255 in the SSE unit's four-lane
   division gives port_over_255's value for every byte, checked once below
   (the table is made at start-up in the start's rounding to the nearest,
   and one division of the same two numbers in that rounding gives the same
   quotient). The 8888 texels' four parts are then worked out at once
   (port_plan_bytes_four) in a draw whose SSE unit rounds to the nearest
   too */
int port_bytes_four_exact;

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
	port_bytes_four_exact = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 256; i += 4)
	{
		float q[4];
		_mm_storeu_ps(q, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(i, i + 1, i + 2, i + 3)), _mm_set1_ps(255.0f)));
		if (memcmp(q, &port_over_255[i], sizeof(q)) != 0)
			port_bytes_four_exact = 0;
	}
}

/* ---- texture formats ---- */

static enum port_texel_kind port_texel_kind(DWORD format)
{
	switch (format)
	{
	case 0x06: case 0x12: return PORT_TEXEL_ARGB8888;
	case 0x07: case 0x1e: return PORT_TEXEL_XRGB8888;
	case 0x04: case 0x1d: return PORT_TEXEL_ARGB4444;
	case 0x02: case 0x10: return PORT_TEXEL_ARGB1555;
	case 0x03: case 0x1c: return PORT_TEXEL_XRGB1555;
	case 0x05: case 0x11: return PORT_TEXEL_RGB565;
	case 0x00: case 0x13: return PORT_TEXEL_Y8;
	case 0x01: case 0x1b: return PORT_TEXEL_AY8;
	case 0x19: case 0x1f: return PORT_TEXEL_A8;
	case 0x1a: case 0x20: return PORT_TEXEL_A8Y8;
	case 0x0b: return PORT_TEXEL_P8;
	case PORT_SHADOW_FORMAT: return PORT_TEXEL_DEPTH24;
	case 0x28: case 0x17: return PORT_TEXEL_PAIR;
	case 0x0c: return PORT_TEXEL_DXT1;
	case 0x0e: return PORT_TEXEL_DXT3;
	case 0x0f: return PORT_TEXEL_DXT5;
	}
	return PORT_TEXEL_NONE;
}

/* how a format is read, for a sampler made by hand (a test's) */
int port_sampler_kind_of(DWORD format)
{
	return port_texel_kind(format);
}

/* the offset of a texel in a swizzled level (bitmap_get_swizzled_offsets's order;
   graphics_target.c's swizzled targets use it too) */
DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height)
{
	DWORD offset, out;
	DWORD wbits = port_size_bits(width), hbits = port_size_bits(height), common;
	common = wbits < hbits ? wbits : hbits;
	/* the shorter side's bits from each, x on the even bits and y on the
	   odd ones, spread at once rather than bit by bit */
	if (common <= 16)
	{
		DWORD mask = (1u << common) - 1u;
		offset = port_spread_bits(x & mask) | (port_spread_bits(y & mask) << 1);
		out = 2 * common;
	}
	else
	{
		DWORD bit;
		offset = 0;
		out = 0;
		for (bit = 0; bit < common; bit++)
		{
			offset |= ((x >> bit) & 1u) << out++;
			offset |= ((y >> bit) & 1u) << out++;
		}
	}
	if (wbits > common)
		offset |= (x >> common) << out;
	else if (hbits > common)
		offset |= (y >> common) << out;
	return offset;
}

/* the offset of a texel in a swizzled volume level, as the public
   descriptions of the graphics unit's texture layout give it: the bits of
   x, y and z dealt in turn from the lowest, each dimension dropping out
   when its bits run out (so a volume one slice deep is port_swizzle's
   order). The game's own volumes are swizzled in its maps' data; the one
   it makes itself (placeholder_textures_create's 4 x 4 x 4) it fills word by word with
   two colours in turn. */
DWORD port_swizzle3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
{
	DWORD offset = 0, bit, out = 0, wbits = 0, hbits = 0, dbits = 0;
	while ((1u << wbits) < width)
		wbits++;
	while ((1u << hbits) < height)
		hbits++;
	while ((1u << dbits) < depth)
		dbits++;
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

/* a texel of a compressed level: the 4 x 4 block holding it, decoded as the
   public block formats give it */
static void port_block_texel(struct port_sampler const *s, DWORD x, DWORD y, float out[4])
{
	DWORD block_bytes = s->kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = s->kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3;
	unsigned a[3], b[3], rgb[3], alpha = 255, i;
	port_565(c0, a);
	port_565(c1, b);
	for (i = 0; i < 3; i++)
	{
		if (index == 0)
			rgb[i] = a[i];
		else if (index == 1)
			rgb[i] = b[i];
		else if (s->kind != PORT_TEXEL_DXT1 || c0 > c1)
			rgb[i] = index == 2 ? (2 * a[i] + b[i]) / 3 : (a[i] + 2 * b[i]) / 3;
		else
			rgb[i] = index == 2 ? (a[i] + b[i]) / 2 : 0;
	}
	if (s->kind == PORT_TEXEL_DXT1 && c0 <= c1 && index == 3)
		alpha = 0;
	else if (s->kind == PORT_TEXEL_DXT3)
	{
		unsigned nibble = (block[(y & 3) * 2 + (x & 3) / 2] >> (4 * (x & 1))) & 15;
		alpha = nibble * 17;
	}
	else if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1], bitpos = 3 * ((y & 3) * 4 + (x & 3));
		unsigned long long bits = 0;
		unsigned code;
		for (i = 0; i < 6; i++)
			bits |= (unsigned long long)block[2 + i] << (8 * i);
		code = (unsigned)(bits >> bitpos) & 7;
		if (code == 0)
			alpha = a0;
		else if (code == 1)
			alpha = a1;
		else if (a0 > a1)
			alpha = ((8 - code) * a0 + (code - 1) * a1) / 7;
		else if (code == 6)
			alpha = 0;
		else if (code == 7)
			alpha = 255;
		else
			alpha = ((6 - code) * a0 + (code - 1) * a1) / 5;
	}
	out[0] = port_over_255[rgb[0] & 255];
	out[1] = port_over_255[rgb[1] & 255];
	out[2] = port_over_255[rgb[2] & 255];
	out[3] = port_over_255[alpha & 255];
}

/* the shadow compare of a depth texel: the texel's 24-bit depth against
   the read's reference, under D3DRS_SHADOWFUNC's function (the public
   OpenGL numbers, as the game's other compare states: 0x200 never to 0x207
   always; any other value never), 1 where it holds. The texel's depth is
   on the left: the game draws its shadow map with the depth cleared to
   1.0, the largest depth, and a depth offset of 550 and a slope of 2
   (shadow_map_states_begin), and reads it in the light's pass (render mode 11,
   which adds the light) under 0x204, greater: so a place nothing stands in
   front of, where the texel holds the clear or the offset depth of the
   place itself, gives 1, lit (a choice the game's own passes support; see
   the README) */
static int port_shadow_test(DWORD function, DWORD depth, float reference)
{
	float d = (float)depth;
	switch (function)
	{
	case 0x201: return d < reference;
	case 0x202: return d == reference;
	case 0x203: return d <= reference;
	case 0x204: return d > reference;
	case 0x205: return d != reference;
	case 0x206: return d >= reference;
	case 0x207: return 1;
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

/* one texel's bytes at p (a format that is not compressed) */
void port_texel_bytes(struct port_sampler const *s, BYTE const *p, float out[4])
{
	unsigned v;
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		port_word_color(v, out);
		if (s->kind == PORT_TEXEL_XRGB8888)
			out[3] = 1.0f;
		break;
	case PORT_TEXEL_ARGB4444:
		v = p[0] | (p[1] << 8);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		break;
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = s->kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		break;
	case PORT_TEXEL_RGB565:
		v = p[0] | (p[1] << 8);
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
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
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
			unsigned is_signed = (unsigned)s->kind - PORT_TEXEL_PAIR;
			out[0] = is_signed & 2 ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[1] = is_signed & 4 ? port_pair_part(p[1]) : port_over_255[p[1]];
			out[2] = is_signed & 8 ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[3] = is_signed & 1 ? port_pair_part(p[1]) : port_over_255[p[1]];
			break;
		}
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	}
}

/* the colour sign of a texture that is not a pair (D3DTSS_COLORSIGN's top
   four bits, the alpha's the lowest, then the red's, the green's and the
   blue's): which parts of its texel are signed numbers. Public tests on the
   console's hardware, for each kind of format the game has, the compressed
   ones too: each bit changes its own part alone, after the format is
   decoded and before the filter; and a part the format does not hold (an
   alpha that is always 1, the white of an alpha alone) is the byte 255 and
   so read as -1 over 127.5. A depth stays as it is (not tested there, and
   the game sets no sign for one). A map's material asks for it: the water's
   sets the sign for its ripples, which are a pair, and draws a few times
   under it with a compressed texture in their place while the level is new */
static unsigned port_sampler_signs(int kind, DWORD sign)
{
	return kind == PORT_TEXEL_DEPTH24 ? 0 : sign >> 28;
}

/* those parts of a texel read as signed numbers, each by its byte as a
   pair's are (a part of fewer bits by the byte it stands for) */
static __attribute__((noinline)) void port_texel_signs(unsigned signs, float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
		if (signs & (c == 3 ? 1u : 2u << c))
			out[c] = port_pair_part((BYTE)lrintf(out[c] * 255.0f));
}

/* one texel, at whole texel x and y (already inside the level) */
void port_texel(struct port_sampler const *s, DWORD x, DWORD y,
	float out[4])
{
	/* a swizzled volume read as a flat texture: its first slice, in the
	   volume's order */
	if (s->kind >= PORT_TEXEL_DXT1)
		port_block_texel(s, x, y, out);
	else
		port_texel_bytes(s, s->bits + (s->swizzled ? (s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height,
			s->depth) : port_swizzle(x, y, s->width, s->height)) * s->bytes : y * s->pitch + x * s->bytes), out);
	if (s->signs)
		port_texel_signs(s->signs, out);
}

/* one texel of a volume, at whole texel x, y and slice z (already inside
   the level): a swizzled level in port_swizzle3's order, a compressed one
   as slices of blocks one after the other (graphics_memory.c's shape) */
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

/* the texture at a coordinate in texels (u, v): the nearest texel (point)
   or the four around it weighed (linear), texel centres at the half */
static void port_sample(struct port_sampler const *s, float u, float v, int linear, float out[4])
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
		port_vec top, bottom, weighed;
		port_texel_at(s, i, j, t00);
		port_texel_at(s, i + 1, j, t10);
		port_texel_at(s, i, j + 1, t01);
		port_texel_at(s, i + 1, j + 1, t11);
		/* the four parts at once: top = t00 + (t10 - t00) * a, bottom the same
		   below, then top + (bottom - top) * b */
		top = port_vload(t00) + (port_vload(t10) - port_vload(t00)) * port_vsplat(a);
		bottom = port_vload(t01) + (port_vload(t11) - port_vload(t01)) * port_vsplat(a);
		weighed = top + (bottom - top) * port_vsplat(b);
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
		port_texel3_at(s, port_texel_whole(port_floorf(u)), port_texel_whole(port_floorf(v)), port_texel_whole(port_floorf(w)), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f, fw = w - 0.5f;
		float iu = port_floorf(fu), iv = port_floorf(fv), iw = port_floorf(fw);
		float a = fu - iu, b = fv - iv, d = fw - iw;
		float slices[2][4];
		long i = port_texel_whole(iu), j = port_texel_whole(iv), k = port_texel_whole(iw);
		int c, n;
		for (n = 0; n < 2; n++)
		{
			float t00[4], t10[4], t01[4], t11[4];
			port_texel3_at(s, i, j, k + n, t00);
			port_texel3_at(s, i + 1, j, k + n, t10);
			port_texel3_at(s, i, j + 1, k + n, t01);
			port_texel3_at(s, i + 1, j + 1, k + n, t11);
			for (c = 0; c < 4; c++)
			{
				float top = t00[c] + (t10[c] - t00[c]) * a;
				float bottom = t01[c] + (t11[c] - t01[c]) * a;
				slices[n][c] = top + (bottom - top) * b;
			}
		}
		for (c = 0; c < 4; c++)
			out[c] = slices[0][c] + (slices[1][c] - slices[0][c]) * d;
	}
}

/* from one face of a cube map to the next. A cube map the device made
   has the device's own layout (graphics_memory.c). One the game made over
   its map's pixel data (texture_cache_bitmap_build_texture) has the
   graphics unit's, as the public descriptions of it give it: a face's
   levels one after the other with nothing between, the face rounded up
   to 128 bytes. */
static DWORD port_face_bytes(struct D3DPixelContainer const *texture)
{
	struct port_level level;
	DWORD levels = (texture->Format >> 16) & 0xf, bytes = 0, i;
	if (port_resource_lookup(texture))
		return port_container_level(texture, 1, 0, &level) ? level.offset : 0;
	if (levels == 0)
		levels = 1;
	for (i = 0; i < levels; i++)
		if (port_container_level(texture, 0, i, &level))
			bytes += level.size;
	return (bytes + 127u) & ~127u;
}

/* ---- a texture's levels, worked out once a shape ----

   Each draw's state asks for the shape and the place of every level of
   every stage's texture (port_sampler_setup below), and each of those is
   a walk over the levels before it (graphics_memory.c), on the device's
   thread. For a texture with no size word (swizzled or compressed) all of
   it follows from the header's format word, whether the device made the
   texture and whether the mode reads a cube map; only the test against the
   memory's end reads the texture's place. So the levels are worked out the
   first time such a shape is met, by the same calls, and copied after
   that. The furthest byte the levels reach, kept with them, tells whether
   the memory ends inside them; then, and for a linear texture, they are
   worked out anew.

   HALO2_PORT_PIXEL_LEVELS: unset or 1, this; 0, worked out at every draw;
   check, both, compared byte for byte, the counts on the error output. */
struct port_level_chain
{
	DWORD format;                 /* the header's format word */
	int key;                      /* 0 empty; else 1 with 2 for a cube map read, 4 for a texture the device made */
	DWORD face_bytes;             /* port_face_bytes, for a cube map read as one */
	DWORD mip_levels;
	unsigned long long reach;     /* the bytes from the texture's place to the furthest end of a level after level 0 */
	struct port_level first;      /* level 0 */
	struct port_sampler_level mips[PORT_SAMPLER_LEVELS];   /* from level 1 (level 0's are the sampler's own) */
};

#define PORT_LEVEL_CHAINS 128
static struct port_level_chain port_level_chains[PORT_LEVEL_CHAINS];
static int port_level_chain_mode = -1;
/* the check's: samplers compared, and those that differed */
static unsigned long port_level_chain_checked, port_level_chain_different;

static __attribute__((noinline)) int port_level_chain_read(void)
{
	char const *asked = getenv("HALO2_PORT_PIXEL_LEVELS");
	port_level_chain_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	return port_level_chain_mode;
}

/* the chain of a texture with no size word, made the first time its shape
   is met (the device's thread alone asks); NULL when it has no level 0 */
static struct port_level_chain const *port_level_chain_of(struct D3DPixelContainer const *texture, int cube, int own)
{
	int key = 1 | (cube ? 2 : 0) | (own ? 4 : 0);
	DWORD format = texture->Format;
	DWORD hash = (format ^ (DWORD)key << 4) * 0x9e3779b1u;
	struct port_level_chain *c = &port_level_chains[(hash >> 16) % PORT_LEVEL_CHAINS];
	int volume_texture = ((format >> 4) & 0xf) == 3, faces_apart = cube && !volume_texture &&
		(format & PORT_FORMAT_CUBEMAP) != 0;
	DWORD levels = (format >> 16) & 0xf, after, i, before = cube ? 5 : 0;
	if (c->key == key && c->format == format)
		return c;
	c->key = 0;
	if (!port_container_level(texture, 0, 0, &c->first) || !c->first.width || !c->first.height)
		return NULL;
	c->format = format;
	c->face_bytes = faces_apart ? port_face_bytes(texture) : 0;
	c->mip_levels = 1;
	c->reach = 0;
	memset(c->mips, 0, sizeof(c->mips));
	c->mips[0].width = c->first.width;
	c->mips[0].height = c->first.height;
	c->mips[0].depth = volume_texture ? c->first.depth : 1;
	/* (port_sampler_setup's own steps, without its test of the memory's
	   end: REACH stands for it. A volume read whole or not, level 0's
	   bytes are the container's here: a flat texture read as a volume is
	   left to port_sampler_setup's steps) */
	after = c->first.size;
	for (i = 1; i < levels && i < PORT_SAMPLER_LEVELS; i++)
	{
		struct port_level next;
		unsigned long long end;
		DWORD at;
		if (c->mips[i - 1].width == 1 && c->mips[i - 1].height == 1 && c->mips[i - 1].depth <= 1)
			break;
		if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
			break;
		at = own ? next.offset - c->first.offset : after;
		after += next.size;
		if (faces_apart && (unsigned long long)at + next.size > c->face_bytes)
			break;
		end = c->first.offset + (unsigned long long)before * c->face_bytes + at + next.size;
		if (end > c->reach)
			c->reach = end;
		c->mips[i].offset = at;
		c->mips[i].width = next.width;
		c->mips[i].height = next.height;
		c->mips[i].pitch = next.pitch;
		c->mips[i].size = next.size;
		c->mips[i].depth = volume_texture ? next.depth : 1;
		c->mips[i].slice = next.slice;
		c->mip_levels = i + 1;
	}
	c->key = key;
	return c;
}

/* ---- the anisotropic filter ----

   A pixel that sees a texture at a slant covers a long, narrow strip of
   its texels. The linear filter goes by the longer side alone: it takes a
   level so small that the strip is one texel long, and what lies across it
   is blurred away. A material's stage can ask for more (shader_state_apply_samplers
   passes its record's numbers on): the filter 3 with a largest count of
   reads, 4 in every map. (No stage record of any map has a filter value of
   4.) The device then reads several times along the longer side, at the
   level the shorter one asks for, and takes the mean.

   How many and where follows the public description of anisotropic
   filtering. With A and B the texels a pixel's step across and its step
   down go, the longer and the shorter of the two:
     - reads: longer over shorter, rounded up, the largest count at most;
       one where the longer is no more than a texel;
     - the level: that of the shorter, or of the longer over the largest
       count where that is more, by the stage's rule (port_stage_lod);
     - the places: along the longer step, read I of N at I / (N + 1) less a
       half of it (I from 1).
   What the console's own unit does beyond that is not described anywhere
   public; the numbers here are the port's choice where that says nothing.

   The mean is the first read plus the others' differences from it over the
   count, so reads of one colour give that colour's own bits. Every way
   here takes the same steps: one pixel (port_spread_of: port_pixel_shade
   and the plan's reads), and four or eight side by side (PORT_W(lods),
   PORT_W(spread)). port/speed/host/several_reads_test.c holds them against the
   rule in double. HALO2_PORT_PIXEL_SPREAD=0: one read (for a comparison). */
#define PORT_FILTER_SPREAD 3

/* read I's place along the step for a count of N ([I][N]), and one over it */
float const __attribute__((aligned(32))) port_spread_at[PORT_SPREAD_READS][8] = {
	{ 0.0f, 0.0f, -1.0f / 6.0f, -0.25f, -0.3f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f / 6.0f, 0.0f, -0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.25f, 0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f }
};
float const __attribute__((aligned(32))) port_spread_over[8] = {
	1.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f, 1.0f, 1.0f
};

static int port_pixel_spread_value = -1;

/* whether eight pixels' several reads of a flat stage are taken together:
   the level and its filters worked out once, for they are the same in each
   read, and the sums kept in the texels' larger scale (port_wide8_flat_spread).
   HALO2_PORT_PIXEL_SPREAD_TOGETHER: unset or 1, so; 0, a read at a time.
   The bits are the same */
static int port_pixel_together_value = -1;

int port_pixel_spread_together(void)
{
	if (port_pixel_together_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD_TOGETHER");
		port_pixel_together_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_together_value;
}

static void port_sampler_spread_set(struct port_sampler *s, DWORD most)
{
	if (port_pixel_spread_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD");
		port_pixel_spread_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (s->kind != PORT_TEXEL_DEPTH24 && port_pixel_spread_value)
		s->spread = most < PORT_SPREAD_READS ? most : PORT_SPREAD_READS;
}

/* the stages (a bit each) whose pixels may take several reads: flat
   textures at their own coordinates. Their level, count and step are
   always worked out at the pixel (graphics_raster.c asks for their planes) */
unsigned port_pixel_spreads(struct port_pixel_state const *state)
{
	unsigned stage, spreads = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &state->samplers[stage];
		if (state->texture_modes[stage] == 1 && s->on && !s->cube && !s->volume && port_sampler_spread(s) > 1)
			spreads |= 1u << stage;
	}
	return spreads;
}

/* a state gathered ahead of its draw (port_pixel_begin_ahead): it may
   never be drawn, so it says nothing */
int port_pixel_ahead;

void port_pixel_note(char const *message)
{
	if (!port_pixel_ahead)
		port_graphics_note(message);
}

/* the levels after level 0, for a texture whose format word gives more than
   one (a linear texture has one): in a texture the device made at the device's
   own places (graphics_memory.c), in one the game made over its map's pixel
   data one after the other with nothing between (bitmap_locate_pixel's sum);
   as far as the memory goes and down to one texel. A cube map's levels lie so
   within each of its faces (port_face_bytes), so a level starts the same
   number of bytes after its face's first byte in all six. OWN: made by the
   device. FACES: 6, or 1 where one image is all the mode reads */
static void port_sampler_setup_mips(struct port_sampler *s, struct D3DPixelContainer const *texture,
	struct port_level_chain const *chain, struct port_level const *level, int volume_texture, int own, DWORD faces)
{
	s->mips[0].width = level->width;
	s->mips[0].height = level->height;
	s->mips[0].pitch = level->pitch;
	s->mips[0].size = level->size;
	s->mips[0].depth = s->depth;
	s->mips[0].slice = level->slice;
	s->mip_levels = 1;
	if (chain && texture->Data + chain->reach <= PORT_VIDEO_PHYSICAL_END)
	{
		if (chain->mip_levels > 1)
			memcpy(&s->mips[1], &chain->mips[1], (chain->mip_levels - 1) * sizeof(s->mips[0]));
		s->mip_levels = chain->mip_levels;
	}
	else if (!texture->Size)
	{
		DWORD after = level->size, i;
		for (i = 1; i < s->levels && i < PORT_SAMPLER_LEVELS; i++)
		{
			struct port_level next;
			DWORD at;
			if (s->mips[i - 1].width == 1 && s->mips[i - 1].height == 1 && s->mips[i - 1].depth <= 1)
				break;
			if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
				break;
			at = own ? next.offset - level->offset : after;
			/* a volume's whole level comes before the next */
			after += next.size;
			if ((unsigned long long)texture->Data + level->offset + (unsigned long long)(faces - 1) * s->face_bytes +
				at + next.size > PORT_VIDEO_PHYSICAL_END)
				break;
			if (faces > 1 && (unsigned long long)at + next.size > s->face_bytes)
				break;
			s->mips[i].offset = at;
			s->mips[i].width = next.width;
			s->mips[i].height = next.height;
			s->mips[i].pitch = next.pitch;
			s->mips[i].size = next.size;
			s->mips[i].depth = volume_texture ? next.depth : 1;
			s->mips[i].slice = next.slice;
			s->mip_levels = i + 1;
		}
	}
}

/* a stage's address modes and filters; COUNTED: a bias it does not know
   counts */
static void port_sampler_setup_filters(struct port_sampler *s, DWORD stage, unsigned long counted)
{
	s->address_u = D3D__TextureState[stage][D3DTSS_ADDRESSU];
	s->address_v = D3D__TextureState[stage][D3DTSS_ADDRESSV];
	/* the map data gives 3 (the anisotropic filter) with an anisotropy of 4:
	   each of its reads is the linear one's, and how many a pixel takes at most
	   goes with the sampler (the part headed "the anisotropic filter") */
	s->mag_filter = D3D__TextureState[stage][D3DTSS_MAGFILTER];
	if (s->mag_filter > D3DTEXF_LINEAR)
		s->mag_filter = D3DTEXF_LINEAR;
	s->min_filter = D3D__TextureState[stage][D3DTSS_MINFILTER];
	if (s->min_filter > D3DTEXF_LINEAR)
	{
		if (s->min_filter == PORT_FILTER_SPREAD)
			port_sampler_spread_set(s, D3D__TextureState[stage][D3DTSS_MAXANISOTROPY]);
		s->min_filter = D3DTEXF_LINEAR;
	}
	s->border = D3D__TextureState[stage][D3DTSS_BORDERCOLOR];
	s->mip_filter = D3D__TextureState[stage][D3DTSS_MIPFILTER];
	s->max_level = D3D__TextureState[stage][D3DTSS_MAXMIPLEVEL];
	/* the level bias: a float's bits in the state's word, as the public
	   description of that state gives it (0 is 0 either way) */
	memcpy(&s->lod_bias, &D3D__TextureState[stage][D3DTSS_MIPMAPLODBIAS], sizeof(float));
	if (!(fabsf(s->lod_bias) < 16.0f))
	{
		s->lod_bias = 0.0f;
		port_pixel_counts.lod_biases_unknown += counted;
	}
}

/* A texture of another kind than the stage's mode reads, counted. A cube map on
   a stage whose mode reads a flat texture (the whole game draws so, with a
   program whose combiners take the stage's texel) is read as the flat texture
   its header describes without the cube bit, which is its first face and that
   face's levels. A choice: the game's code shows no value for it. The other ways
   round are choices by the same rule: a flat texture where the mode reads a cube
   map is every face of it (the faces no bytes apart); a volume where the mode
   reads a flat texture is its first slice, with each level's first slice; a flat
   texture where the mode reads a volume is a volume one slice deep (a cube map
   there: its first face so); a volume where the mode reads a cube map is its
   first slice on every face (each level's first slice). Whether one image stands
   for all six faces */
static int port_sampler_other_kind(struct D3DPixelContainer const *texture, int kind, int volume_texture,
	unsigned long counted)
{
	int const cube_map = (texture->Format & PORT_FORMAT_CUBEMAP) != 0;
	if (kind != 1 && cube_map)
		port_pixel_counts.cube_faces_flat += counted;
	if (kind == 0 && volume_texture)
		port_pixel_counts.volume_as_flat += counted;
	if (kind == 2 && !volume_texture && ((texture->Format >> 8) & 0xff) != PORT_SHADOW_FORMAT)
		port_pixel_counts.flat_as_volume += counted;
	if (kind != 1 || (cube_map && !volume_texture))
		return 0;
	if (volume_texture)
		port_pixel_counts.volume_as_cube += counted;
	else
		port_pixel_counts.flat_as_cube += counted;
	return 1;
}

/* how the texture's texels lie and what they hold, from its header, its first LEVEL
   and the stage's states */
static void port_sampler_setup_format(struct port_sampler *s, DWORD stage, struct D3DPixelContainer const *texture,
	struct port_level const *level, unsigned long counted)
{
	DWORD const format = (texture->Format >> 8) & 0xff;
	s->format = format;
	/* a pair's parts are signed where the stage's colour sign says so (one
	   device format serves the game's bitmap formats 22 and 23,
	   port_format_table) */
	if (s->kind == PORT_TEXEL_PAIR)
		s->kind += (int)(D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28);
	else
		s->signs = port_sampler_signs(s->kind, D3D__TextureState[stage][D3DTSS_COLORSIGN]);
	s->width = level->width;
	s->height = level->height;
	s->pitch = level->pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->size = level->size;
	s->levels = (texture->Format >> 16) & 0xf;
	s->linear = port_format_linear(format);
	/* a depth texture: linear where its header has a size word, as entry
	   9's (render_target_create sets it for a linear surface alone; texture_pack_format
	   gives the format to both kinds); its coordinates are then in texels
	   (the light's vertex constants scale them by the map's 512,
	   shadow_map_fit_window). One level, and the shadow function the stage reads
	   it under */
	if (s->kind == PORT_TEXEL_DEPTH24)
	{
		s->linear = texture->Size != 0;
		s->levels = 1;
		s->shadow_function = D3D__RenderState[D3DRS_SHADOWFUNC];
		port_pixel_counts.shadow_draws += counted;
	}
	s->swizzled = !s->linear && s->kind < PORT_TEXEL_DXT1;
	if (s->kind == PORT_TEXEL_P8)
	{
		struct D3DPalette const *palette = port_graphics.palettes[stage];
		if (palette && palette->Data >= 0x61000u && (unsigned long long)palette->Data + 1024 <= PORT_VIDEO_PHYSICAL_END)
			s->palette = (DWORD const *)port_video_pointer(palette->Data);
	}
}

/* the sampler of a stage: the texture set on it, its levels, the
   stage's address modes and filters; kind: what the mode reads, 0 a flat
   texture, 1 a cube map, 2 a volume. MODE 0 works the levels out itself,
   1 takes them from the shape's chain (above), -1 does as 0 and counts
   nothing (the check's: the drawing threads add to the same counts
   meanwhile, so they can't be put back after it) */
static void port_sampler_setup_by(DWORD stage, struct port_sampler *s, int kind, int mode)
{
	struct D3DPixelContainer const *texture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
	struct port_level level;
	int volume_texture, one_face, own = 0;
	DWORD format, faces;
	struct port_level_chain const *chain = NULL;
	unsigned long counted = mode >= 0;
	memset(s, 0, sizeof(*s));
	if (!texture || !texture->Data)
		return;
	format = (texture->Format >> 8) & 0xff;
	s->kind = port_texel_kind(format);
	if (s->kind == PORT_TEXEL_NONE)
	{
		port_pixel_counts.formats_unknown += counted;
		port_pixel_unread.formats[format] += counted;
		port_pixel_note("graphics: a texture format the pixel stage does not read yet: counted, read as 0");
		return;
	}
	/* the header's dimensions: 3 a volume (graphics_resources.c's
	   creation, the game's bitmaps of type 1) */
	volume_texture = ((texture->Format >> 4) & 0xf) == 3;
	one_face = port_sampler_other_kind(texture, kind, volume_texture, counted);
	faces = kind == 1 && !one_face ? 6 : 1;
	/* the levels of a texture with no size word from its shape's chain (a
	   flat texture read as a volume aside, whose level 0 is cut to one
	   slice below) */
	if (!texture->Size)
	{
		own = port_resource_lookup(texture) != NULL;
		if (mode > 0 && kind != 2)
			chain = port_level_chain_of(texture, kind == 1, own);
	}
	if (chain)
		level = chain->first;
	else if (!port_container_level(texture, 0, 0, &level) || !level.width || !level.height)
		return;
	/* a volume's depth, also where its first slice is read as a flat
	   texture: a swizzled volume's slices are interleaved in its order
	   (port_texel reads slice 0 in it), so its whole bytes are read */
	s->depth = volume_texture ? level.depth : 1;
	s->slice = level.slice;
	/* a depth texture under mode 2 is the shadow compare's flat read, not a
	   volume (port_sample_shadow) */
	if (kind == 2 && format != PORT_SHADOW_FORMAT)
	{
		s->volume = 1;
		s->address_w = D3D__TextureState[stage][D3DTSS_ADDRESSW];
		if (!volume_texture)
			level.size = level.slice;
	}
	if (kind == 1)
	{
		s->cube = 1;
		s->face_bytes = one_face ? 0 : chain ? chain->face_bytes : port_face_bytes(texture);
		if (!one_face && s->face_bytes < level.size)
			return;
	}
	/* the data word is a physical address: the device's own memory or
	   the game's (0x61000 up, physical_memory_reserve_game_range), both read at | 0x80000000
	   (the end worked out in 64 bits, so a stray word cannot wrap round) */
	if (texture->Data < 0x61000u || (unsigned long long)texture->Data + level.offset +
		(unsigned long long)(faces - 1) * s->face_bytes + level.size > PORT_VIDEO_PHYSICAL_END)
		return;
	/* a texture the device draws into as well (a render target the game
	   reads back as a texture): with the drawing backend on, its image
	   holds the pixels; the backend reads that image as it is, and the
	   software path brings it to the memory first (graphics_target_draw.c) */
	s->physical = texture->Data + level.offset;
	s->bits = (BYTE const *)port_video_pointer(texture->Data + level.offset);
	port_sampler_setup_format(s, stage, texture, &level, counted);
	port_sampler_setup_mips(s, texture, chain, &level, volume_texture, own, faces);
	port_sampler_setup_filters(s, stage, counted);
	s->mip_reads = s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE;
	s->on = 1;
}

void port_sampler_setup(DWORD stage, struct port_sampler *s, int kind)
{
	int mode = port_level_chain_mode < 0 ? port_level_chain_read() : port_level_chain_mode;
	port_sampler_setup_by(stage, s, kind, mode != 0);
	if (mode == 2)
	{
		/* the check: the sampler worked out without the chain as well */
		static struct port_sampler plain;
		port_sampler_setup_by(stage, &plain, kind, -1);
		port_level_chain_checked++;
		if (memcmp(&plain, s, sizeof(plain)) != 0 && ++port_level_chain_different <= 20)
			fprintf(stderr, "pixel levels check: stage %lu: the levels from the shape's chain differ\n",
				(unsigned long)stage);
		if (!(port_level_chain_checked & (port_level_chain_checked - 1)) || !(port_level_chain_checked & 0xfffff))
			fprintf(stderr, "pixel levels check: %lu samplers compared, %lu different\n", port_level_chain_checked,
				port_level_chain_different);
	}
}

/* one level of a sampler's texture as a sampler of its own (the level
   table left out: nothing that reads a texel needs it) */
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

/* a compressed block's 16 texels at once, port_block_texel's steps for
   each (its colours and alphas worked out once for the block, by the same
   sums), row by row: the same numbers */
static void port_block_texels(struct port_sampler const *s, DWORD bx, DWORD by, float out[16][4])
{
	DWORD block_bytes = s->kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + by * s->pitch + bx * block_bytes;
	BYTE const *colors = s->kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned a[3], b[3], rgb[4][3], alphas[8], i, t;
	unsigned long long bits = 0;
	port_565(c0, a);
	port_565(c1, b);
	for (t = 0; t < 4; t++)
		for (i = 0; i < 3; i++)
		{
			if (t == 0)
				rgb[t][i] = a[i];
			else if (t == 1)
				rgb[t][i] = b[i];
			else if (s->kind != PORT_TEXEL_DXT1 || c0 > c1)
				rgb[t][i] = t == 2 ? (2 * a[i] + b[i]) / 3 : (a[i] + 2 * b[i]) / 3;
			else
				rgb[t][i] = t == 2 ? (a[i] + b[i]) / 2 : 0;
		}
	if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1], code;
		for (i = 0; i < 6; i++)
			bits |= (unsigned long long)block[2 + i] << (8 * i);
		for (code = 0; code < 8; code++)
		{
			if (code == 0)
				alphas[code] = a0;
			else if (code == 1)
				alphas[code] = a1;
			else if (a0 > a1)
				alphas[code] = ((8 - code) * a0 + (code - 1) * a1) / 7;
			else if (code == 6)
				alphas[code] = 0;
			else if (code == 7)
				alphas[code] = 255;
			else
				alphas[code] = ((6 - code) * a0 + (code - 1) * a1) / 5;
		}
	}
	for (t = 0; t < 16; t++)
	{
		unsigned x = t & 3, y = t >> 2, index = (colors[4 + y] >> (2 * x)) & 3, alpha = 255;
		if (s->kind == PORT_TEXEL_DXT1 && c0 <= c1 && index == 3)
			alpha = 0;
		else if (s->kind == PORT_TEXEL_DXT3)
			alpha = ((block[y * 2 + x / 2] >> (4 * (x & 1))) & 15) * 17;
		else if (s->kind == PORT_TEXEL_DXT5)
			alpha = alphas[(unsigned)(bits >> (3 * (y * 4 + x))) & 7];
		out[t][0] = port_over_255[rgb[index][0] & 255];
		out[t][1] = port_over_255[rgb[index][1] & 255];
		out[t][2] = port_over_255[rgb[index][2] & 255];
		out[t][3] = port_over_255[alpha & 255];
	}
}

/* HALO2_PORT_PIXEL_DECODE=0: a compressed level decoded a texel at a time
   (port_block_texel), and no level straight to bytes (port_sampler_bytes);
   else a block at a time, and to bytes where that is asked for; check, both */
int port_decode_blocks(void)
{
	static int value = -1;
	if (value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DECODE");
		value = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	}
	return value;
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
	if (s.kind >= PORT_TEXEL_DXT1 && s.kind <= PORT_TEXEL_DXT5 && !s.signs && port_decode_blocks())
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

/* the counts of the texture kinds read as another kind and of the volume
   reads, for the tests: flat as a cube map, a volume as flat, flat as a
   volume, pixels read from a volume, a volume as a cube map, and the draws
   and pixels that read a depth texture through the shadow compare */
void port_pixel_kind_counts(unsigned long counts[7])
{
	counts[0] = port_pixel_counts.flat_as_cube;
	counts[1] = port_pixel_counts.volume_as_flat;
	counts[2] = port_pixel_counts.flat_as_volume;
	counts[3] = port_pixel_counts.volume_lookups;
	counts[4] = port_pixel_counts.volume_as_cube;
	counts[5] = port_pixel_counts.shadow_draws;
	counts[6] = port_pixel_counts.shadow_lookups;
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

/* a texture at u, v through a level of detail: a flat texture, or one
   face of a cube map. u and v are in texels for a linear texture and in
   fractions of the size otherwise. The level of detail (a triangle's or a
   pixel's on the stage: port_pixel_lods, port_pixel_lods_at,
   port_lookup_lod) says how: 0 the magnifying filter on level 0; above 0
   the minifying filter, on the level the whole part names and, with the
   linear mip filter and a part left over, on the level after it too, the
   two weighed by that part */
void port_sample_lod(struct port_pixel_state const *state, struct port_sampler const *s, size_t face_offset,
	float u, float v, float lod, float out[4])
{
	struct port_sampler level;
	struct port_sampler const *from = s;
	if (!(lod > 0.0f))
	{
		if (s->cube)
		{
			port_sampler_face_level(s, 0, face_offset, &level);
			from = &level;
		}
		if (!s->linear)
		{
			u *= (float)s->width;
			v *= (float)s->height;
		}
		port_sample(from, u, v, s->mag_filter == D3DTEXF_LINEAR, out);
		return;
	}
	{
		int linear = s->min_filter == D3DTEXF_LINEAR;
		DWORD first = (DWORD)lod;
		float part = lod - (float)first;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
		if (first || s->cube)
		{
			port_sampler_face_level(s, first, face_offset, &level);
			from = &level;
		}
		if (s->linear)
			port_sample(from, u, v, linear, out);
		else
			port_sample(from, u * (float)from->width, v * (float)from->height, linear, out);
		if (part > 0.0f)
		{
			float next[4];
			int c;
			port_sampler_face_level(s, first + 1, face_offset, &level);
			port_sample(&level, u * (float)level.width, v * (float)level.height, linear, next);
			for (c = 0; c < 4; c++)
				out[c] = out[c] + (next[c] - out[c]) * part;
			state->counts->mip_weighed++;
		}
	}
}

/* a depth texture read through the shadow compare: at the first two
   coordinates over q (in texels for a linear map, as entry 9 is) through
   the stage's filter and address modes, each texel compared with the third
   coordinate over q (port_shadow_test), on a copy of the sampler that
   carries it (one level). The game reads its maps so under mode 2 (its
   light passes' programs, PSTextureModes 0x22); mode 1 reads them the
   same */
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
	int linear = s->mag_filter == D3DTEXF_LINEAR, c;
	if (lod > 0.0f)
	{
		linear = s->min_filter == D3DTEXF_LINEAR;
		first = (DWORD)lod;
		part = lod - (float)first;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
	}
	port_sampler_level_of(s, first, &level);
	port_sample3(&level, s->linear ? u : u * (float)level.width, s->linear ? v : v * (float)level.height,
		w * (float)level.depth, linear, out);
	if (part > 0.0f)
	{
		float next[4];
		port_sampler_level_of(s, first + 1, &level);
		port_sample3(&level, u * (float)level.width, v * (float)level.height, w * (float)level.depth, linear, next);
		for (c = 0; c < 4; c++)
			out[c] = out[c] + (next[c] - out[c]) * part;
		state->counts->mip_weighed++;
	}
	state->counts->volume_lookups++;
}

/* a cube map at a direction, as the public cube map rules give it: the
   face is the direction's largest part and its sign (the faces in the
   order +x, -x, +y, -y, +z, -z, D3DCUBEMAP_FACES' numbers 0 to 5:
   placeholder_textures_create's face loop locks them in that order); the other two
   parts over the largest give the place on the face, from -1 to 1, which
   becomes 0 to 1 across the face (graphics_lod.h's cube_place, which the
   drawing backend's shader takes too). Within a face the texels are read
   as a flat texture's with the edges clamped, at the read's level of
   detail. */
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

/* a flat stage's read at the pixel, or the mean of its reads */
void port_sample_flat(struct port_pixel_state const *state, struct port_sampler const *s, DWORD stage, float u,
	float v, float out[4])
{
	float numbers[8], lod, step[2], sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, next[4];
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
	port_sample_lod(state, s, 0, u + step[0] * port_spread_at[0][count], v + step[1] * port_spread_at[0][count], lod, out);
	if (count < 2)
		return;
	for (i = 1; i < count; i++)
	{
		port_sample_lod(state, s, 0, u + step[0] * port_spread_at[i][count], v + step[1] * port_spread_at[i][count], lod, next);
		for (c = 0; c < 4; c++)
			sum[c] = sum[c] + (next[c] - out[c]);
	}
	for (c = 0; c < 4; c++)
		out[c] = out[c] + sum[c] * port_spread_over[count];
}
