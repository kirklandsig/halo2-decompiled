/* port/graphics/graphics_pixel.c: the pixel stage of the software drawing, one
   pixel at a time: the textures set on the four stages read at a pixel's
   texture coordinates, the game's pixel program (the register combiners its
   D3DDevice_SetPixelShaderProgram words describe), the alpha test, the depth
   test's state and compare (the rasteriser weighs the depth,
   graphics_raster.c) and the blend with the target's pixel. This is the plain
   way: graphics_plan.c does the same for several pixels at once, and is held
   against it.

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
   - The pixel program: interface_quad_set_material's words for the text (two stages:
     the texture times a constant, then times the vertex colour; the final
     combiner takes the result), with its constants packed by
     pack_color4f (alpha in the top byte, then red, green, blue).
     PSTextureModes holds 5 bits a stage (interface_quad_set_material builds it), 1 for
     a stage that reads a 2D texture.
   - Blending: render_state_set_blend_mode's tables give the source factor (g_render_blend_source_factor_table),
     the destination factor (g_render_blend_destination_factor_table) and the operation (g_render_blend_operation_table) of
     each blend mode; mode 0, the text's, is the source alpha, one minus
     the source alpha, added. The values are the public OpenGL
     specification's numbers for those factors and operations, which the
     graphics unit takes as they are.

   - The texture modes: light_transfer_set_section_offsets's own program (PSTextureModes
     0x2621, PSDotMapping 0x11) reads a flat texture on stage 0, takes a
     dot product on stage 1 (mode 17) and reads stage 2 at two dot
     products (mode 9), both mapping the texel as signed values (mapping
     1: the flat normal the game clears a normal map's target to,
     0x8080ff, is then 0, 0, 1). So the modes are 5 bits a stage and the
     mappings 4 bits a stage from stage 1. The game's map programs use
     the cube map mode (3) and the reflection modes (11 and 12) with it.
   - A cube map's header has bit 2 of the format word set
     (texture_cache_bitmap_build_texture: 0xd for bitmap type 2); the
     game makes its own cube maps with texture_build_cubemap and locks a face
     and a level. In the whole game a few draws have a
     cube map on a stage whose mode reads a flat texture, with a program
     that takes the stage's texel: read as the first face (a choice,
     port_sampler_setup).
   - The stencil test: render_state_set_stencil_mode's modes (always or equal or not
     equal to a reference through a mask, keep or replace, a write mask)
     and render_queue.cpp's (always, replace).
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

   The meaning of the format codes (which channels a texel holds), the
   pixel program's words (inputs, mappings, outputs, the final combiner,
   the texture modes and dot mappings), the register combiners'
   arithmetic, a cube map's faces and the reflection modes' arithmetic
   follow the public, open-source descriptions of the graphics unit and
   the public register combiner, texture shader and cube map
   specifications, said here in the port's own words; every value above
   agrees with them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics.h"
#include "graphics_plan.h"

struct port_pixel_counts port_pixel_counts;
struct port_pixel_unread port_pixel_unread;

/* ---- the same numbers in fewer steps ---- */

/* (the largest whole number not above x is graphics.h's port_floorf) */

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
	DWORD blocks_across = (s->width + 3) / 4;
	DWORD block_bytes = s->kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = s->kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3;
	unsigned a[3], b[3], rgb[3], alpha = 255, i;
	(void)blocks_across;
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
   PORT_W(spread)). port/speed/host/spread_test.c holds them against the
   rule in double. HALO2_PORT_PIXEL_SPREAD=0: one read (for a comparison).

   graphics.h's sampler has no field for the count: it goes in the word of
   the shadow compare, which nothing reads for a texture that is no depth
   texture (port_sampler_most is the one place that knows). */
#define PORT_FILTER_SPREAD 3

/* read I's place along the step for a count of N ([I][N]), and one over it */
float const __attribute__((aligned(32))) port_spread_at[PORT_SPREAD_MOST][8] = {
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

static void port_sampler_most_set(struct port_sampler *s, DWORD most)
{
	if (port_pixel_spread_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD");
		port_pixel_spread_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (s->kind != PORT_TEXEL_DEPTH24 && port_pixel_spread_value)
		s->shadow_function = most < PORT_SPREAD_MOST ? most : PORT_SPREAD_MOST;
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
		if (state->texture_modes[stage] == 1 && s->on && !s->cube && !s->volume && port_sampler_most(s) > 1)
			spreads |= 1u << stage;
	}
	return spreads;
}

/* a state gathered ahead of its draw (port_pixel_begin_ahead): it may
   never be drawn, so it says nothing */
static int port_pixel_ahead;

static void port_pixel_note(char const *message)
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
			port_sampler_most_set(s, D3D__TextureState[stage][D3DTSS_MAXANISOTROPY]);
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
	   software path brings it to the memory first (graphics_target.c) */
	s->physical = texture->Data + level.offset;
	s->bits = (BYTE const *)port_video_pointer(texture->Data + level.offset);
	s->format = format;
	/* a pair's parts are signed where the stage's colour sign says so (one
	   device format serves the game's bitmap formats 22 and 23,
	   port_format_table) */
	if (s->kind == PORT_TEXEL_PAIR)
		s->kind += (int)(D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28);
	else
		s->signs = port_sampler_signs(s->kind, D3D__TextureState[stage][D3DTSS_COLORSIGN]);
	s->width = level.width;
	s->height = level.height;
	s->pitch = level.pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->size = level.size;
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
	port_sampler_setup_mips(s, texture, chain, &level, volume_texture, own, faces);
	port_sampler_setup_filters(s, stage, counted);
	s->mip_reads = s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE;
	s->on = 1;
}

static void port_sampler_setup(DWORD stage, struct port_sampler *s, int kind)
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

int port_pixel_mode_looks_up(DWORD mode)
{
	return mode == 3 || mode == 9 || mode == 11 || mode == 12;
}

DWORD port_pixel_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES], DWORD reads)
{
	DWORD needs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(reads & (1u << stage)))
			continue;
		switch (modes[stage])
		{
		case 3: needs |= 1u << stage; break;
		case 9: needs |= 6u; break;
		case 11: case 12: needs |= 14u; break;
		default: break;
		}
	}
	return needs;
}

/* ---- the draw's state ---- */

/* the device's near and far clip planes as the depth test reads them
   (port_pixel_begin below: depth_range_apply_parameters sets them); 1 when they are a
   pair it takes (the far one past the near one, the near one not below 0),
   0 when it keeps its own (no near plane, the largest depth word as the
   far one). A call of its own so that the cull at the assembly
   (graphics_triangles.c, port_assemble) knows the near plane a draw on w will
   be cut at from the same reads and the same test. */
int port_pixel_clip_planes(float *near_plane, float *far_plane)
{
	if (!port_graphics.device)
		return 0;
	memcpy(near_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_NEAR, sizeof(float));
	memcpy(far_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_FAR, sizeof(float));
	return *far_plane > *near_plane && *near_plane >= 0.0f;
}

/* whether a stage's mode reads a texel (0 none, 4 the coordinates
   themselves, 17 a dot product alone) */
static int port_pixel_mode_reads(DWORD mode)
{
	return (mode >= 1 && mode <= 3) || mode == 6 || mode == 9 || mode == 11 || mode == 12;
}

/* a stage of the draw's program: how it reads its texture, and the sampler for
   that; a mode the pixel stage does not know reads 0 */
static void port_pixel_begin_stage(struct port_pixel_state *state, DWORD stage)
{
	DWORD mode = (state->definition.PSTextureModes >> (5 * stage)) & 31;
	int known = 1;
	state->texture_modes[stage] = mode;
	/* the mapping of the texel a dot-product mode reads: 4 bits a stage from
	   stage 1 (light_transfer_set_section_offsets's 0x11: stages 1 and 2); the
	   stage it reads: stage 2's choice in bits 16 to 19 and stage 3's in bits
	   20 to 23 of PSInputTexture, stage 1 always stage 0 */
	state->dot_mappings[stage] = stage ? (state->definition.PSDotMapping >> (4 * (stage - 1))) & 7 : 0;
	state->input_textures[stage] = stage == 2 ? (state->definition.PSInputTexture >> 16) & 15 :
		stage == 3 ? (state->definition.PSInputTexture >> 20) & 15 : 0;
	if (state->input_textures[stage] >= stage)
		state->input_textures[stage] = 0;
	switch (mode)
	{
	case 0: case 4:
		break;
	case 1:
		port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 2:
		/* a volume at the stage's three coordinates: the public descriptions of
		   the graphics unit's texture modes give 2 for it, between the flat
		   texture's 1 and the cube map's 3 */
		port_sampler_setup(stage, &state->samplers[stage], 2);
		break;
	case 3:
		port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	case 6:
		/* a flat texture at the stage's own place moved by what an earlier
		   stage read (the part headed "the water") */
		known = stage >= 1;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 17:
		/* a dot product alone: stages 1 and 2 */
		known = stage == 1 || stage == 2;
		break;
	case 9:
		/* a flat texture at two dot products: stage 2 after a dot product on
		   stage 1 (light_transfer_set_section_offsets's 0x2621) */
		known = stage == 2 && state->texture_modes[1] == 17;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 11:
		/* a cube map at three dot products: stage 2, between a dot product on
		   stage 1 and stage 3's */
		known = stage == 2 && state->texture_modes[1] == 17;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	case 12:
		/* a cube map at the reflection of the eye: stage 3 after dot products
		   on stages 1 and 2 */
		known = stage == 3 && state->texture_modes[1] == 17 &&
			(state->texture_modes[2] == 17 || state->texture_modes[2] == 11);
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	default:
		known = 0;
		break;
	}
	if (!known)
	{
		port_pixel_unread.modes[mode]++;
		state->texture_modes[stage] = 0;
		port_pixel_counts.texture_modes_unknown++;
		port_pixel_note("graphics: a pixel program's texture mode the pixel stage does not run yet: "
			"counted, read as 0");
	}
}

/* the fog register (3) as an input of a general stage's halves or of the final
   combiner, with fog on (the game turns it on at start-up, render_device.cpp,
   and sets no fog table mode, range or density anywhere: the factor is the
   vertex program's own fog output): the register's alpha is then that factor
   weighed across the triangle, kept within 0 to 1; counted */
static int port_pixel_reads_fog(D3DPIXELSHADERDEF const *definition)
{
	DWORD count = definition->PSCombinerCount & 0xff, i, shift;
	for (i = 0; i < count && i < 8; i++)
		for (shift = 0; shift < 32; shift += 8)
			if (((definition->PSRGBInputs[i] >> shift) & 15) == 3 ||
				((definition->PSAlphaInputs[i] >> shift) & 15) == 3)
				return 1;
	for (shift = 0; shift < 32; shift += 8)
		if (((definition->PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
			(shift && ((definition->PSFinalCombinerInputsEFG >> shift) & 15) == 3))
			return 1;
	return 0;
}

/* a stage's alpha kill (D3DTSS_ALPHAKILL 4): a pixel whose texel's alpha is 0
   is left out, whatever the mode the stage reads it by: 0 as the byte nearest
   to it, after the filter, so half a step of a byte either way (public tests
   on the console's hardware draw every texel but the byte 0, and leave out the
   filtered ones nearest to it). The game's draws with it on that write no
   colour (the light passes' casters into the shadow map) have no alpha test of
   their own, so theirs is the test: one combiner whose alpha is the texel's,
   kept above 0, which every form of the stage runs. The others go through
   port_pixel_shade, which answers 0 for the pixel */
static void port_pixel_begin_kill(struct port_pixel_state *state)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (D3D__TextureState[stage][D3DTSS_ALPHAKILL] == 4 && state->samplers[stage].on &&
			port_pixel_mode_reads(state->texture_modes[stage]))
			state->kill |= 1u << stage;
	if (!state->kill || (state->kill & (state->kill - 1)) || state->alpha_test || D3D__RenderState[D3DRS_COLORWRITEENABLE])
		return;
	stage = (DWORD)__builtin_ctz(state->kill);
	state->definition.PSCombinerCount = (state->definition.PSCombinerCount & ~0xffu) | 1;
	state->definition.PSRGBInputs[0] = state->definition.PSAlphaInputs[0] = 0;
	state->definition.PSRGBOutputs[0] = state->definition.PSAlphaOutputs[0] = 0;
	state->definition.PSFinalCombinerInputsABCD = 0;
	state->definition.PSFinalCombinerInputsEFG = (0x10 | (8 + stage)) << 8;
	state->fog = 0;
	state->alpha_test = 1;
	state->alpha_function = D3DCMP_GREATER;
	state->alpha_reference = 0;
	state->kill = 0;
}

/* the depth offset. The light passes that draw the casters into the shadow map
   turn it on with the depth test on z (shadow_map_states_begin:
   D3DRS_SOLIDOFFSETENABLE 1, the offset 550.0 and the slope 2.0, both floats
   in the state's word) and off after them (shadow_map_states_end). Each
   triangle's depth moves by the offset plus the slope times the largest change
   of its depth across one pixel, in the depth word's steps, before it is
   tested and written: the casters' depths lie a little further from the light
   than the surfaces themselves, so a surface that reads the map is not in its
   own shadow. With the depth test on w the pass that draws what is laid on a
   surface sets it (decal_layer_set_render_state: for every mode but 6 the
   depth test on w, less or equal, not written, and the offset on at -200.0
   with the slope 0.0): a mark lies in its surface's own plane, its depth
   worked out from other triangles than the surface's and so a last bit apart
   from it at every other pixel, and the offset brings it 200 steps of the
   depth word nearer, before the surface everywhere. There the depth word is
   the pixel's w, and the offset is added to that w as it is tested and written
   (graphics_raster.c's loops and the backend's shader, the depth clip planes
   tested on the pixel's own w); the slope is not read on w, where the game
   sets none */
static void port_pixel_begin_offset(struct port_pixel_state *state)
{
	float units, slope;
	if (!D3D__RenderState[D3DRS_SOLIDOFFSETENABLE])
		return;
	memcpy(&units, &D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET], sizeof(units));
	memcpy(&slope, &D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE], sizeof(slope));
	if (isfinite(units) && isfinite(slope))
	{
		state->depth_offset = 1;
		state->depth_offset_units = units;
		state->depth_offset_slope = slope;
	}
}

/* the depth test, between the device's clip planes */
static void port_pixel_begin_depth(struct port_pixel_state *state)
{
	float near_plane, far_plane;
	state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
	state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
	state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
	state->depth_near = 0.0f;
	state->depth_near_test = 0.0f;
	state->depth_far = 16777215.0f;
	/* (the planes read by port_pixel_clip_planes, which the cull at the
	   assembly asks too) */
	if (port_pixel_clip_planes(&near_plane, &far_plane))
	{
		state->depth_near = near_plane;
		state->depth_far = far_plane;
		/* with the clamp set (D3DRS_DEPTHCLIPCONTROL 0x10) a pixel past the far
		   plane is held at the end, not left out: the sky's model
		   (render_model_draw_with_nodes) lies far past it */
		if (state->depth == 2 && !port_depth_culled())
			state->depth_far = 3.0e38f;
		/* the triangles are cut at the near plane before they are drawn
		   (port_clip_near), so no pixel of theirs lies before it; but a pixel's
		   own w, from the triangle's plane, can come out a last bit before it
		   right at the cut, and not the same bit in both paths. The pixels are
		   tested against a plane a 1024th nearer, which none of them reaches
		   either way (the far plane, where nothing is cut, is tested as it
		   is) */
		state->depth_near_test = near_plane - near_plane * (1.0f / 1024.0f);
	}
}

static void port_pixel_begin_stencil(struct port_pixel_state *state)
{
	state->stencil = 1;
	state->stencil_function = D3D__RenderState[D3DRS_STENCILFUNC];
	state->stencil_reference = D3D__RenderState[D3DRS_STENCILREF] & 0xff;
	state->stencil_mask = D3D__RenderState[D3DRS_STENCILMASK] & 0xff;
	state->stencil_write_mask = D3D__RenderState[D3DRS_STENCILWRITEMASK] & 0xff;
	state->stencil_fail = D3D__RenderState[D3DRS_STENCILFAIL];
	state->stencil_depth_fail = D3D__RenderState[D3DRS_STENCILZFAIL];
	state->stencil_pass = D3D__RenderState[D3DRS_STENCILPASS];
	state->stencil_late = (state->alpha_test || state->kill) && (state->stencil_fail != D3DSTENCILOP_KEEP ||
		state->stencil_depth_fail != D3DSTENCILOP_KEEP);
	port_pixel_counts.stencil_draws++;
}

int port_pixel_begin(struct port_pixel_state *state)
{
	DWORD stage;
	memset(state, 0, sizeof(*state));
	state->counts = &port_pixel_counts;
	state->blend = D3D__RenderState[D3DRS_ALPHABLENDENABLE] != 0;
	state->source_factor = D3D__RenderState[D3DRS_SRCBLEND];
	state->destination_factor = D3D__RenderState[D3DRS_DESTBLEND];
	state->operation = D3D__RenderState[D3DRS_BLENDOP];
	state->blend_color = D3D__RenderState[D3DRS_BLENDCOLOR];
	state->alpha_test = D3D__RenderState[D3DRS_ALPHATESTENABLE] != 0;
	state->alpha_function = D3D__RenderState[D3DRS_ALPHAFUNC];
	state->alpha_reference = D3D__RenderState[D3DRS_ALPHAREF] & 0xff;
	state->program = port_graphics.has_pixel_shader_program;
	if (state->program)
	{
		state->definition = port_graphics.pixel_shader_program;
		state->final_constants[0] = port_graphics.final_constants[0];
		state->final_constants[1] = port_graphics.final_constants[1];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			port_pixel_begin_stage(state, stage);
		if (D3D__RenderState[D3DRS_FOGENABLE] && port_pixel_reads_fog(&state->definition))
		{
			state->fog = 1;
			port_pixel_counts.fog_reads++;
		}
		/* stage 2's cube map at three dot products needs stage 3's */
		if (state->texture_modes[2] == 11 && state->texture_modes[3] != 12 && state->texture_modes[3] != 17)
		{
			state->texture_modes[2] = 0;
			port_pixel_counts.texture_modes_unknown++;
			port_pixel_unread.modes[11]++;
		}
	}
	if (state->program)
		port_pixel_begin_kill(state);
	if (state->blend && state->operation != 0x8006 && state->operation != 0x8007 && state->operation != 0x8008 &&
		state->operation != 0x800a && state->operation != 0x800b)
		port_pixel_note("graphics: a blend operation the pixel stage does not know: taken as adding");
	/* the depth test: D3DRS_ZENABLE 1 tests the window z, 2 (what the
	   game sets for its 3D draws: render_visibility_lists.cpp,
	   view_projection_and_weather.cpp, light_transfer_set_section_offsets) tests w. The game scales its projection so w is
	   in 24-bit depth units: depth_range_apply_parameters sets the far clip plane to
	   16777215 and the near one to near over far times 16777215, so w at
	   the far plane is the largest depth word; the word holds w as it is.
	   On a depth target the device can read (the 0x2a format, 24 bits of
	   depth above the stencil byte). The stencil test works on that byte:
	   the reference and the byte go through D3DRS_STENCILMASK and are
	   compared (the reference on the left: render_state_set_stencil_mode's modes 3 and 4
	   ask for a byte equal or not equal to 0 under the mask), and one of
	   three operations follows (render_state_set_stencil_mode: keep, or replace with the
	   reference), within D3DRS_STENCILWRITEMASK */
	if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2 ||
		D3D__RenderState[D3DRS_STENCILENABLE])
	{
		struct port_target depth;
		if (port_graphics.depth_target &&
			port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth))
		{
			state->depth_bits = depth.bits;
			state->depth_physical = depth.physical;
			state->depth_pitch = depth.pitch;
			state->depth_width = depth.width;
			state->depth_height = depth.height;
			if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2)
			{
				port_pixel_begin_depth(state);
				port_pixel_begin_offset(state);
			}
			if (D3D__RenderState[D3DRS_STENCILENABLE])
				port_pixel_begin_stencil(state);
		}
	}
	state->on = state->program || state->blend || state->alpha_test || state->depth || state->stencil;
	return state->on;
}

int port_pixel_begin_ahead(struct port_pixel_state *state)
{
	struct port_pixel_counts const counts = port_pixel_counts;
	struct port_pixel_unread const unread = port_pixel_unread;
	int on;
	port_pixel_ahead = 1;
	on = port_pixel_begin(state);
	port_pixel_ahead = 0;
	port_pixel_counts = counts;
	port_pixel_unread = unread;
	return on;
}

/* ---- the pixel program: the register combiners ---- */

/* an input's mapping (the input byte's bits 5 to 7) */
static inline __attribute__((always_inline)) float port_map(float value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_clamp(value, 0.0f, 1.0f);                  /* unsigned */
	case 1: return 1.0f - port_clamp(value, 0.0f, 1.0f);           /* unsigned, inverted */
	case 2: return 2.0f * port_clamp(value, 0.0f, 1.0f) - 1.0f;    /* expanded */
	case 3: return -2.0f * port_clamp(value, 0.0f, 1.0f) + 1.0f;   /* expanded, negated */
	case 4: return port_clamp(value, 0.0f, 1.0f) - 0.5f;           /* half bias */
	case 5: return -port_clamp(value, 0.0f, 1.0f) + 0.5f;          /* half bias, negated */
	case 6: return value;                                           /* signed */
	default: return -value;                                         /* signed, negated */
	}
}

/* one input byte, for the colour part (three values: the register's
   colour, or its alpha three times when bit 4 is set) or the alpha part
   (one value: the alpha, or the blue when bit 4 is clear) */
static inline __attribute__((always_inline)) void port_input(float const registers[16][4], unsigned byte,
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, mapping = (byte >> 5) & 7;
	int i;
	if (alpha_portion)
	{
		out[0] = port_map(registers[reg][use_alpha ? 3 : 2], mapping);
		return;
	}
	for (i = 0; i < 3; i++)
		out[i] = port_map(registers[reg][use_alpha ? 3 : i], mapping);
}

/* an output's scale and bias (the output word's bits 15 to 17): 1 bias,
   2 shift left 1, 3 bias and shift left 1, 4 shift left 2, 6 shift right
   1, the others none. As a bias taken off and a factor, with no branch
   (taking off 0 and multiplying by 1 leave a value as it is) */
float const port_scale_bias[8] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
float const port_scale_factor[8] = { 1.0f, 1.0f, 2.0f, 2.0f, 4.0f, 1.0f, 0.5f, 1.0f };

static inline __attribute__((always_inline)) float port_scale(float value, unsigned mapping)
{
	return (value - port_scale_bias[mapping & 7]) * port_scale_factor[mapping & 7];
}

/* one general combiner stage's half (colour or alpha): the inputs word,
   the outputs word; the results kept in OUT for port_combiner_write (the
   stage reads every register as it was before the stage: both halves are
   worked out first, then written in the order the stage writes them) */
struct port_half_out
{
	float ab[3], cd[3], sum[3];
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
	int alpha_portion;
};

static void port_combiner_half(float const registers[16][4], DWORD inputs, DWORD outputs, int alpha_portion,
	int mux_msb, struct port_half_out *out)
{
	int n = alpha_portion ? 1 : 3, i;
	float a[3], b[3], c[3], d[3];
	float *ab = out->ab, *cd = out->cd, *sum = out->sum;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	out->alpha_portion = alpha_portion;
	/* only what an output keeps is worked out: a product no output and no
	   sum takes, a sum no output takes and a half with every output
	   discarded are left out */
	int need_ab = out->ab_out || out->sum_out, need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_input(registers, (inputs >> 24) & 0xff, alpha_portion, a);
		port_input(registers, (inputs >> 16) & 0xff, alpha_portion, b);
		if (ab_dot)
			ab[0] = ab[1] = ab[2] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		else
			for (i = 0; i < n; i++)
				ab[i] = a[i] * b[i];
	}
	if (need_cd)
	{
		port_input(registers, (inputs >> 8) & 0xff, alpha_portion, c);
		port_input(registers, inputs & 0xff, alpha_portion, d);
		if (cd_dot)
			cd[0] = cd[1] = cd[2] = c[0] * d[0] + c[1] * d[1] + c[2] * d[2];
		else
			for (i = 0; i < n; i++)
				cd[i] = c[i] * d[i];
	}
	for (i = 0; i < n; i++)
	{
		if (out->sum_out)
		{
			if (mux)
			{
				/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
				unsigned r0a = (unsigned)port_whole_of(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
				int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
				sum[i] = choose_cd ? cd[i] : ab[i];
			}
			else
				sum[i] = ab[i] + cd[i];
			sum[i] = port_clamp(port_scale(sum[i], mapping), -1.0f, 1.0f);
		}
		if (need_ab)
			ab[i] = port_clamp(port_scale(ab[i], mapping), -1.0f, 1.0f);
		if (need_cd)
			cd[i] = port_clamp(port_scale(cd[i], mapping), -1.0f, 1.0f);
	}
}

static inline __attribute__((always_inline)) port_vec port_vmap(port_vec value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_vclamp(value, 0.0f, 1.0f);
	case 1: return port_vsplat(1.0f) - port_vclamp(value, 0.0f, 1.0f);
	case 2: return port_vsplat(2.0f) * port_vclamp(value, 0.0f, 1.0f) - port_vsplat(1.0f);
	case 3: return port_vsplat(-2.0f) * port_vclamp(value, 0.0f, 1.0f) + port_vsplat(1.0f);
	case 4: return port_vclamp(value, 0.0f, 1.0f) - port_vsplat(0.5f);
	case 5: return -port_vclamp(value, 0.0f, 1.0f) + port_vsplat(0.5f);
	case 6: return value;
	default: return -value;
	}
}

/* port_input's colour part: the register's colour, or its alpha in every
   part when bit 4 is set */
static inline __attribute__((always_inline)) port_vec port_vinput(float const registers[16][4], unsigned byte)
{
	unsigned reg = byte & 15;
	port_vec v;
	if ((byte >> 4) & 1)
		v = port_vsplat(registers[reg][3]);
	else
		memcpy(&v, registers[reg], sizeof(v));
	return port_vmap(v, (byte >> 5) & 7);
}

struct port_rgb_out
{
	port_vec ab, cd, sum;
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
};

/* the colour half on four-wide vectors (the colour's three parts in the
   first three; the fourth is worked out and never kept). Each part goes
   through the same single-precision steps in the same order as
   port_combiner_half's (no step joins two, none is reordered), so the
   values are the same */
static void port_combiner_rgb(float const registers[16][4], DWORD inputs, DWORD outputs, int mux_msb,
	struct port_rgb_out *out)
{
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = (outputs & 0x2000) != 0, cd_dot = (outputs & 0x1000) != 0, mux = (outputs & 0x4000) != 0;
	int need_ab, need_cd;
	port_vec bias = port_vsplat(port_scale_bias[mapping]), factor = port_vsplat(port_scale_factor[mapping]);
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	need_ab = out->ab_out || out->sum_out;
	need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_vec p = port_vinput(registers, (inputs >> 24) & 0xff) * port_vinput(registers, (inputs >> 16) & 0xff);
		out->ab = ab_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (need_cd)
	{
		port_vec p = port_vinput(registers, (inputs >> 8) & 0xff) * port_vinput(registers, inputs & 0xff);
		out->cd = cd_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (out->sum_out)
	{
		port_vec sum;
		if (mux)
		{
			/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
			unsigned r0a = (unsigned)port_whole_of(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum = choose_cd ? out->cd : out->ab;
		}
		else
			sum = out->ab + out->cd;
		out->sum = port_vclamp((sum - bias) * factor, -1.0f, 1.0f);
	}
	if (need_ab)
		out->ab = port_vclamp((out->ab - bias) * factor, -1.0f, 1.0f);
	if (need_cd)
		out->cd = port_vclamp((out->cd - bias) * factor, -1.0f, 1.0f);
}

/* the colour half's results into the registers: each output's three
   parts (for each part the same write is the last as in
   port_combiner_write's order), then a dot product's blue into the alpha */
static inline __attribute__((always_inline)) void port_combiner_write_rgb(float next[16][4],
	struct port_rgb_out const *out)
{
	int i;
	if (out->ab_out)
		for (i = 0; i < 3; i++)
			next[out->ab_out][i] = out->ab[i];
	if (out->cd_out)
		for (i = 0; i < 3; i++)
			next[out->cd_out][i] = out->cd[i];
	if (out->sum_out)
		for (i = 0; i < 3; i++)
			next[out->sum_out][i] = out->sum[i];
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* a half's results into the registers, in the order the stage writes
   them */
static void port_combiner_write(float next[16][4], struct port_half_out const *out)
{
	int i;
	if (out->alpha_portion)
	{
		if (out->ab_out)
			next[out->ab_out][3] = out->ab[0];
		if (out->cd_out)
			next[out->cd_out][3] = out->cd[0];
		if (out->sum_out)
			next[out->sum_out][3] = out->sum[0];
		return;
	}
	for (i = 0; i < 3; i++)
	{
		if (out->ab_out)
			next[out->ab_out][i] = out->ab[i];
		if (out->cd_out)
			next[out->cd_out][i] = out->cd[i];
		if (out->sum_out)
			next[out->sum_out][i] = out->sum[i];
	}
	/* the blue of a dot product into the alpha as well (bits 18 and 19) */
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* the final combiner's input: a register's colour (or alpha) mapped as
   unsigned or unsigned inverted (bit 5), with its two registers of its own
   (14: V1 + R0, 15: E times F) */
static inline __attribute__((always_inline)) void port_final_input(float const registers[16][4],
	unsigned byte, float const sum[3], float const ef[3],
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	int i;
	for (i = 0; i < (alpha_portion ? 1 : 3); i++)
	{
		float value;
		if (reg == PORT_REG_V1R0 && !alpha_portion)
			value = use_alpha ? 0.0f : sum[i];
		else if (reg == PORT_REG_EF && !alpha_portion)
			value = use_alpha ? 0.0f : ef[i];
		else if (alpha_portion)
			value = registers[reg][use_alpha ? 3 : 2];
		else
			value = registers[reg][use_alpha ? 3 : i];
		/* V1 + R0 runs to 2 where the program does not ask for it held at 1
		   (flag 0x80, port_combine) */
		value = port_clamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
		out[i] = invert ? 1.0f - value : value;
	}
}

/* port_final_input's colour part on a vector: the same value in each of
   the three parts */
static inline __attribute__((always_inline)) port_vec port_vfinal_input(float const registers[16][4],
	unsigned byte, port_vec sum, port_vec ef)
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	port_vec value;
	if (reg == PORT_REG_V1R0)
		value = use_alpha ? port_vsplat(0.0f) : sum;
	else if (reg == PORT_REG_EF)
		value = use_alpha ? port_vsplat(0.0f) : ef;
	else
		value = use_alpha ? port_vsplat(registers[reg][3]) : port_vload(registers[reg]);
	value = port_vclamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
	return invert ? port_vsplat(1.0f) - value : value;
}

/* whether any of an inputs word's four bytes names the register */
static inline __attribute__((always_inline)) int port_inputs_name(DWORD inputs, unsigned reg)
{
	return (inputs & 15) == reg || ((inputs >> 8) & 15) == reg || ((inputs >> 16) & 15) == reg ||
		((inputs >> 24) & 15) == reg;
}

static void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4])
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	DWORD count = def->PSCombinerCount & 0xff, i;
	int mux_msb = (def->PSCombinerCount & 0x100) != 0;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	float g[3];
	port_vec e, f, ef = port_vsplat(0.0f), sum = port_vsplat(0.0f), v1, r0, a, b, c, d, rgb_out;
	unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
	if (count > 8)
		count = 8;
	for (i = 0; i < count; i++)
	{
		struct port_rgb_out rgb;
		struct port_half_out alpha;
		/* a stage's two constants only where one of its eight inputs names
		   them (only a stage's inputs read them, and each stage and the final
		   combiner set their own first) */
		DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
		if (port_inputs_name(rgb_in, PORT_REG_C0) || port_inputs_name(alpha_in, PORT_REG_C0))
			port_word_color(def->PSConstant0[unique_c0 ? i : 0], registers[PORT_REG_C0]);
		if (port_inputs_name(rgb_in, PORT_REG_C1) || port_inputs_name(alpha_in, PORT_REG_C1))
			port_word_color(def->PSConstant1[unique_c1 ? i : 0], registers[PORT_REG_C1]);
		port_combiner_rgb((float const (*)[4])registers, rgb_in, def->PSRGBOutputs[i], mux_msb, &rgb);
		port_combiner_half((float const (*)[4])registers, alpha_in, def->PSAlphaOutputs[i], 1, mux_msb, &alpha);
		port_combiner_write_rgb(registers, &rgb);
		port_combiner_write(registers, &alpha);
	}
	/* the final combiner: its own two constants */
	port_word_color(state->final_constants[0], registers[PORT_REG_C0]);
	port_word_color(state->final_constants[1], registers[PORT_REG_C1]);
	/* the colour's three parts on vectors, each part through one float's
	   steps (E and F read V1 + R0 and E times F as zero: they are worked
	   out after) */
	e = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 24) & 0xff, sum, ef);
	f = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 16) & 0xff, sum, ef);
	v1 = port_vclamp(port_vload(registers[PORT_REG_V1]), 0.0f, 1.0f);
	r0 = port_vclamp(port_vload(registers[PORT_REG_R0]), 0.0f, 1.0f);
	if (flags & 0x40)
		v1 = port_vsplat(1.0f) - v1;
	if (flags & 0x20)
		r0 = port_vsplat(1.0f) - r0;
	sum = v1 + r0;
	if (flags & 0x80)
		sum = port_vclamp(sum, 0.0f, 1.0f);
	ef = e * f;
	a = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 24) & 0xff, sum, ef);
	b = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 16) & 0xff, sum, ef);
	c = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 8) & 0xff, sum, ef);
	d = port_vfinal_input((float const (*)[4])registers, def->PSFinalCombinerInputsABCD & 0xff, sum, ef);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 8) & 0xff, NULL, NULL, 1, g);
	rgb_out = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	for (i = 0; i < 3; i++)
		out[i] = rgb_out[i];
	out[3] = port_clamp(g[0], 0.0f, 1.0f);
}

/* ---- the texture stages ---- */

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
   function_1d7d0's face loop locks them in that order); the other two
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

/* with the stage's numbers given (the plan's, made once a draw by
   port_stage_lod_numbers from the same sampler) */
float port_lookup_lod_with(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3], float const numbers[8])
{
	float rho, lod;
	if (!state->point_set)
		return 0.0f;
	rho = port_lodc_lookup_rho(stage, mode, (float const (*)[3][4])state->point, vectors, numbers[0], numbers[1]);
	lod = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

/* the level of detail of a read whose place is worked out at the pixel
   (a cube map, the dot-product reads), from the stages' coordinates and
   their changes there (the state's point) and the dot products' vectors:
   graphics_lod.h's rho, then the stage's rule as for any other read. 0
   (the magnifying filter, level 0) for a triangle without planes. */
static float port_lookup_lod(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3])
{
	float numbers[8];
	if (!state->point_set)
		return 0.0f;
	port_stage_lod_numbers(&state->samplers[stage], numbers);
	return port_lookup_lod_with(state, stage, mode, vectors, numbers);
}

/* the vector a dot-product mode makes of the texel it reads (red, green,
   blue as x, y, z), by the stage's mapping: 0 the parts as they are (0 to
   1); 1 each byte as a signed value about 128 (128 is 0, 255 is 1: the
   mapping light_transfer_set_section_offsets's program asks for, under which the flat normal
   0x8080ff is 0, 0, 1); 2 and 3 the byte as a two's complement number,
   over 127.5 with a half added, or over 127; 4 two 16-bit values (alpha
   above red, green above blue) as fractions with a third part of 1; 5 to
   7 the same two as signed values with the third part making the length
   1 */
static float port_signed_byte(float value, DWORD mapping)
{
	float byte = port_floorf(port_clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
	switch (mapping)
	{
	case 1: return (byte - 128.0f) / 127.0f;
	case 2: return byte >= 128.0f ? (byte - 255.5f) / 127.5f : (byte + 0.5f) / 127.5f;
	default: return byte >= 128.0f ? (byte - 256.0f) / 127.0f : byte / 127.0f;
	}
}

void port_dot_vector(float const texel[4], DWORD mapping, float out[3])
{
	int c;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	if (mapping < 4)
	{
		for (c = 0; c < 3; c++)
			out[c] = port_signed_byte(texel[c], mapping);
		return;
	}
	{
		float high = port_floorf(port_clamp(texel[3], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[0], 0.0f, 1.0f) * 255.0f + 0.5f);
		float low = port_floorf(port_clamp(texel[1], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[2], 0.0f, 1.0f) * 255.0f + 0.5f);
		if (mapping == 4)
		{
			out[0] = high / 65535.0f;
			out[1] = low / 65535.0f;
			out[2] = 1.0f;
			return;
		}
		/* signed 16-bit values, the third part completing the length */
		out[0] = (high >= 32768.0f ? high - 65536.0f : high) / 32767.0f;
		out[1] = (low >= 32768.0f ? low - 65536.0f : low) / 32767.0f;
		{
			float rest = 1.0f - out[0] * out[0] - out[1] * out[1];
			out[2] = rest > 0.0f ? sqrtf(rest) : 0.0f;
		}
	}
}

/* the fog colour of a queued draw. A draw reads the fog register's colour
   from the device's render state (D3DRS_FOGCOLOR) when it is drawn; a
   queued draw is drawn after the game has gone on, and may have set
   another colour since. graphics_queue.c keeps the word as it stood when
   the draw was queued and holds it on each thread that draws the draw
   (port_pixel_fog_hold), so the draw reads the colour it would have read
   drawn at once. A thread holding none reads the render state */
static __thread int port_pixel_fog_held;
static __thread DWORD port_pixel_fog_held_word;

void port_pixel_fog_hold(int held, DWORD word)
{
	port_pixel_fog_held = held;
	port_pixel_fog_held_word = word;
}

int port_pixel_fog_holding(DWORD *word)
{
	*word = port_pixel_fog_held_word;
	return port_pixel_fog_held;
}

DWORD port_pixel_fog_word(void)
{
	return port_pixel_fog_held ? port_pixel_fog_held_word : D3D__RenderState[D3DRS_FOGCOLOR];
}

/* ---- the water: texture mode 6 ----

   The game draws its water with a program whose stage 0 reads a texture
   of pairs of signed bytes (format 0x28) at two parts, and whose stages 1
   to 3 are of mode 6. What the mode does shows in what the game gives
   it: water_set_ripple_matrices (render_queue.cpp) sets four numbers on each of
   the stages 1, 2 and 3, D3DTSS_BUMPENVMAT00 to 11, which are a rotation
   about the world's up axis by the view's heading, times a strength of
   the stage's own from the water's definition (stage 2's with its sign
   turned: the picture above the water and the one below it move apart).
   So the pair is a push in the world's plane, the four numbers turn it
   into the view's, and the stage reads its texture at its own
   coordinates moved by it:

       u = s + m00 * a + m10 * b,   v = t + m01 * a + m11 * b

   for the pair (a, b). That is the way round that turns the view's own
   forward direction to (0, 1), straight away from the viewer (heading h
   has it at (sin h, cos h), and 00 is cos h, 01 sin h, 10 -sin h, 11 cos
   h); the other way round (m01 and m10 changed over) would turn it by
   twice the heading. a is the texel's low byte and b the next one: the
   game's own reading of a bitmap of format 22 (bitmap_decode_pixel) gives
   the low byte as its first part, the high one as its second. Public
   tests on the console's hardware agree with both (the first part is the
   texel's blue, by 00 across), and find a part's push its signed byte over
   128, where the same part read as a colour is over 127.5: so the four
   numbers are taken times 255 / 256. They also find the byte taken as
   signed whether the colour sign asks for it or not; the game's water
   always asks, and here a part without the sign is its byte over 255.
   Choices: the stage's coordinates are over q as a flat read's are; and
   its level of detail is that of its own coordinates, without the push.

   A queued draw is drawn after the game has gone on and may have set
   other numbers, so graphics_queue.c keeps the four of each stage as
   they stood and holds them on each thread that draws the draw
   (port_pixel_push_hold), as the fog colour's word above. A thread
   holding none reads the device's state. */
static __thread DWORD const (*port_pixel_push_held)[4];

/* the four numbers of every stage as the device has them, in the order 00,
   01, 10, 11, times 255 / 256 (a part's push is its signed byte over 128),
   as words. Both paths take them from here */
void port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4])
{
	DWORD stage;
	int i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		words[stage][0] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT00];
		words[stage][1] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT01];
		words[stage][2] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT10];
		words[stage][3] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT11];
		for (i = 0; i < 4; i++)
		{
			float number;
			memcpy(&number, &words[stage][i], sizeof(number));
			number *= 255.0f / 256.0f;
			memcpy(&words[stage][i], &number, sizeof(number));
		}
	}
}

void port_pixel_push_hold(DWORD const (*words)[4])
{
	port_pixel_push_held = words;
}

DWORD const (*port_pixel_push_holding(void))[4]
{
	return port_pixel_push_held;
}

/* the place mode 6 reads: the stage's coordinates over q moved by the
   texel's pair */
void port_pixel_push(DWORD stage, float const texture[4], float const texel[4], float place[2])
{
	float m[4], over = texture[3] != 0.0f ? 1.0f / texture[3] : 1.0f;
	DWORD now[PORT_TEXTURE_STAGES][4];
	DWORD const (*words)[4] = port_pixel_push_held;
	if (!words)
	{
		port_pixel_push_words(now);
		words = (DWORD const (*)[4])now;
	}
	memcpy(m, words[stage], sizeof(m));
	place[0] = texture[0] * over + (m[0] * texel[2] + m[2] * texel[1]);
	place[1] = texture[1] * over + (m[1] * texel[2] + m[3] * texel[1]);
}

/* a flat stage's read at the pixel, or the mean of its reads */
void port_sample_flat(struct port_pixel_state const *state, struct port_sampler const *s, DWORD stage, float u,
	float v, float out[4])
{
	float numbers[8], lod, step[2], sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, next[4];
	DWORD most = s->cube || s->volume ? 1 : port_sampler_most(s);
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

int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4])
{
	float registers[16][4], dots[PORT_TEXTURE_STAGES] = { 0.0f, 0.0f, 0.0f, 0.0f };
	/* the vector each dot-product stage made of the texel it read */
	float vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage;
	int c;
	if (!state->program)
	{
		/* no program: the vertex colour alone */
		memcpy(out, diffuse, 4 * sizeof(float));
		return 1;
	}
	memset(registers, 0, sizeof(registers));
	memset(vectors, 0, sizeof(vectors));
	for (c = 0; c < 4; c++)
	{
		registers[PORT_REG_V0][c] = port_clamp(diffuse[c], 0.0f, 1.0f);
		registers[PORT_REG_V1][c] = port_clamp(specular[c], 0.0f, 1.0f);
	}
	/* the fog register: the fog colour (D3DRS_FOGCOLOR: render_queue.cpp
	   sets it from the scene's fog) and, in its alpha, the fog factor: the
	   vertex program's fog output weighed across the triangle, within 0 to
	   1, where 1 leaves the pixel as it is (the program's final combiner
	   mixes by it); 1 without fog */
	port_word_color(port_pixel_fog_word() | 0xff000000u, registers[PORT_REG_FOG]);
	if (state->fog)
		registers[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float *t = registers[PORT_REG_T0 + stage];
		struct port_sampler const *s = &state->samplers[stage];
		DWORD mode = state->texture_modes[stage];
		switch (mode)
		{
		case 1:
			if (s->on)
			{
				/* a 2D texture: the coordinates over q (a depth texture: the
				   shadow compare) */
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
			}
			break;
		case 2:
			if (s->on)
			{
				/* a volume: the three coordinates over q; a depth texture:
				   the shadow compare, as the game's light passes read their
				   map (PSTextureModes 0x22: the map on stage 0 under this
				   mode) */
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
						state->lods[stage], t);
			}
			break;
		case 3:
			/* a cube map at the direction the coordinates give */
			if (s->on)
				port_sample_cube(state, stage, texture[stage],
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			break;
		case 4:
			/* the coordinates themselves, as a colour */
			for (c = 0; c < 4; c++)
				t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
			break;
		case 6:
			if (s->on)
			{
				float place[2];
				port_pixel_push(stage, texture[stage], registers[PORT_REG_T0 + state->input_textures[stage]], place);
				port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
			}
			break;
		case 17: case 9: case 11: case 12:
		{
			/* the dot-product modes: the stage's first three coordinates
			   times the vector an earlier stage's texel maps to. Mode 17
			   keeps the product for the stages after it and gives no colour
			   (the register stays 0); mode 9 reads a flat texture at stage
			   1's and its own product; mode 11 reads a cube map at the
			   three products of stages 1, 2 and 3; mode 12 reads one at the
			   eye's reflection about that vector, the eye being the fourth
			   coordinates of the three stages: twice the vector times its
			   product with the eye over its own length squared, less the
			   eye. Each read is at its own level of detail at the pixel
			   (port_lookup_lod) */
			float *vector = vectors[stage];
			port_dot_vector(registers[PORT_REG_T0 + state->input_textures[stage]], state->dot_mappings[stage], vector);
			dots[stage] = texture[stage][0] * vector[0] + texture[stage][1] * vector[1] + texture[stage][2] * vector[2];
			if (mode == 9 && s->on)
				port_sample_lod(state, s, 0, dots[1], dots[2],
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			else if (mode == 11 && s->on)
			{
				/* stage 3's product ahead of its turn */
				float normal[3];
				vector = vectors[3];
				port_dot_vector(registers[PORT_REG_T0 + state->input_textures[3]], state->dot_mappings[3], vector);
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = texture[3][0] * vector[0] + texture[3][1] * vector[1] + texture[3][2] * vector[2];
				port_sample_cube(state, stage, normal, port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			}
			else if (mode == 12 && s->on)
			{
				float normal[3], eye[3], reflection[3], length, along;
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = dots[3];
				eye[0] = texture[1][3];
				eye[1] = texture[2][3];
				eye[2] = texture[3][3];
				length = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
				along = normal[0] * eye[0] + normal[1] * eye[1] + normal[2] * eye[2];
				along = length > 0.0f ? 2.0f * along * (1.0f / length) : 0.0f;
				for (c = 0; c < 3; c++)
					reflection[c] = normal[c] * along - eye[c];
				port_sample_cube(state, stage, reflection,
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			}
			if (mode != 17)
				state->counts->dot_lookups++;
			break;
		}
		default:
			break;
		}
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((state->kill & (1u << stage)) && registers[PORT_REG_T0 + stage][3] < PORT_ALPHA_KILLED &&
			registers[PORT_REG_T0 + stage][3] >= -PORT_ALPHA_KILLED)
			return 0;
	/* R0 starts with stage 0's alpha */
	registers[PORT_REG_R0][3] = registers[PORT_REG_T0][3];
	port_combine(state, registers, out);
	state->counts->shaded++;
	return 1;
}

/* ---- the alpha test and the blend ---- */

/* a blend factor's four parts, from the source colour, the destination's
   and the blend colour */
static void port_factor(DWORD factor, float const s[4], float const d[4], float const k[4], float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		float v;
		switch (factor)
		{
		case 0: v = 0.0f; break;
		case 1: v = 1.0f; break;
		case 0x300: v = s[c]; break;
		case 0x301: v = 1.0f - s[c]; break;
		case 0x302: v = s[3]; break;
		case 0x303: v = 1.0f - s[3]; break;
		case 0x304: v = d[3]; break;
		case 0x305: v = 1.0f - d[3]; break;
		case 0x306: v = d[c]; break;
		case 0x307: v = 1.0f - d[c]; break;
		case 0x308: v = c == 3 ? 1.0f : (s[3] < 1.0f - d[3] ? s[3] : 1.0f - d[3]); break;
		case 0x8001: v = k[c]; break;
		case 0x8002: v = 1.0f - k[c]; break;
		case 0x8003: v = k[3]; break;
		case 0x8004: v = 1.0f - k[3]; break;
		default: v = 1.0f; break;
		}
		out[c] = v;
	}
}

unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4])
{
	long apart;
	if (!state->alpha_test)
		return 0;
	apart = port_whole_of(port_clamp(color[3], 0.0f, 1.0f) * 255.0f) - (long)state->alpha_reference;
	if (apart < 0)
		apart = -apart;
	return apart <= 1 ? PORT_CLOSE_ALPHA : apart <= 4 ? PORT_CLOSE_ALPHA_FOUR : 0;
}

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)port_whole_of(port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	if (state->blend)
	{
		float d[4], k[4], sf[4], df[4];
		int c;
		port_word_color(destination, d);
		port_word_color(state->blend_color, k);
		port_factor(state->source_factor, color, d, k, sf);
		port_factor(state->destination_factor, color, d, k, df);
		for (c = 0; c < 4; c++)
		{
			float s = color[c] * sf[c], t = d[c] * df[c], v;
			switch (state->operation)
			{
			case 0x8007: v = color[c] < d[c] ? color[c] : d[c]; break;   /* min */
			case 0x8008: v = color[c] > d[c] ? color[c] : d[c]; break;   /* max */
			case 0x800a: v = s - t; break;                                /* subtract */
			case 0x800b: v = t - s; break;                                /* reverse subtract */
			default: v = s + t; break;                                    /* add (0x8006) */
			}
			color[c] = port_clamp(v, 0.0f, 1.0f);
		}
		state->counts->blended++;
	}
	return 1;
}

/* a triangle's level of detail on each stage. The texture coordinate
   change across one pixel (the larger of the two directions' lengths, in
   texels of level 0) decides: at most one texel a pixel is magnified (0:
   the magnifying filter, level 0); more is minified, and its base 2
   logarithm plus the stage's level bias is how many levels down the texels
   are a pixel large. A stage that reads its levels (more than one level
   and a mip filter; a cube map's and a dot-product read's too, whose
   change comes from port_lookup_lod) takes that number,
   not below the stage's largest level (which, past level 0, is read
   under the minifying filter always) nor past the last one: as it is
   for the linear mip filter (two levels weighed), to the nearest level
   for the point one; level 0 under the minifying filter is 0.25, which
   both of them read as level 0 alone. 1 when a stage reads past level 0. */
void port_stage_lod_numbers(struct port_sampler const *s, float numbers[8])
{
	int mip_reads = s->on && s->mip_reads;
	float last = (float)(s->mip_levels - 1);
	numbers[0] = s->linear ? 1.0f : (float)s->width;
	numbers[1] = s->linear ? 1.0f : (float)s->height;
	numbers[2] = s->on ? s->lod_bias : 0.0f;
	numbers[3] = last;
	numbers[4] = s->max_level < s->mip_levels ? (float)s->max_level : last;
	numbers[5] = mip_reads ? 1.0f : 0.0f;
	numbers[6] = mip_reads && s->max_level > 0 ? 1.0f : 0.0f;
	numbers[7] = s->mip_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
}

/* a stage whose largest level is past level 0 reads no level before it:
   under the minifying filter always (numbers[6]) */
float port_stage_lod(float rho, float half_log, float const numbers[8])
{
	float exact = half_log + numbers[2], nearest;
	int minified = numbers[6] > 0.5f || (numbers[2] != 0.0f ? exact > 0.0f : rho > 1.0f);
	if (!minified)
		return 0.0f;
	if (!(numbers[5] > 0.5f))
		return 0.25f;
	if (!(exact < numbers[3]))
		exact = numbers[3];
	if (exact < numbers[4])
		exact = numbers[4];
	if (numbers[7] > 0.5f)
		return exact;
	nearest = port_floorf(exact + 0.5f);
	return nearest >= 1.0f ? nearest : 0.25f;
}

/* HALO2_PORT_RASTER_SETUP (graphics_planes.c, "a triangle's planes four at
   a time"): unset or 1, a triangle's levels take the base 2 logarithm only
   where the stage's rule reads it (port_stage_lod reads half_log where the
   level bias is not 0, for the minifying test, and where a stage that
   reads its levels is minified; for any other stage, a stage that is off
   among them, the level is 0 or 0.25 whatever it is); 0, at every stage;
   check, both, compared (the counts on the error output, "graphics:
   triangle levels check: ...") */
static int port_lods_mode_value = -1;
static unsigned long port_lods_counts[3];   /* triangles compared, different, logs left out */

static void port_lods_last_report(void);

static __attribute__((noinline)) int port_lods_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_SETUP");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_lods_mode_value = mode;
	if (mode == 2)
		port_at_end(port_lods_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_lods_mode(void)
{
	int mode = port_lods_mode_value;
	return mode >= 0 ? mode : port_lods_mode_read();
}

static void port_lods_report(char const *when)
{
	fprintf(stderr, "graphics: triangle levels check: %s%lu triangles' levels worked out both ways, %lu different; "
		"%lu stages' logarithms left out\n", when, port_lods_counts[0], port_lods_counts[1], port_lods_counts[2]);
}

static void port_lods_last_report(void)
{
	if (port_lods_mode_value == 2 && port_lods_counts[0])
		port_lods_report("at the end, ");
}

static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES]);

/* the levels with the logarithm only where it is read; *skipped counts
   the stages left without it */
static inline __attribute__((always_inline)) int port_pixel_lods_read(struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES], unsigned *skipped)
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho, half_log = 0.0f;
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* port_stage_lod's reads of half_log: the bias's test, then the
		   level of a minified stage that reads its levels */
		if (numbers[2] != 0.0f || (numbers[5] > 0.5f && (numbers[6] > 0.5f || rho > 1.0f)))
			half_log = rho == 0.0f ? -INFINITY : 0.5f * log2f(rho);
		else
			++*skipped;
		lods[stage] = port_stage_lod(rho, half_log, numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
static __attribute__((noinline)) int port_pixel_lods_other(int mode, struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES])
{
	int past = port_pixel_lods_one(state, dtdx, dtdy, lods);
	if (mode == 2)
	{
		unsigned skipped = 0;
		float read[PORT_TEXTURE_STAGES];
		int past_read = port_pixel_lods_read(state, dtdx, dtdy, read, &skipped);
		unsigned long compared = __atomic_add_fetch(&port_lods_counts[0], 1, __ATOMIC_RELAXED), different = 0;
		__atomic_add_fetch(&port_lods_counts[2], skipped, __ATOMIC_RELAXED);
		if (past_read != past || memcmp(read, lods, sizeof(read)) != 0)
			different = __atomic_add_fetch(&port_lods_counts[1], 1, __ATOMIC_RELAXED);
		if ((different && different <= 20) || (compared & 0xfffffu) == 0)
			port_lods_report("");
	}
	return past;
}

int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	int mode = port_lods_mode();
	unsigned skipped = 0;
	if (mode == 1)
		return port_pixel_lods_read(state, dtdx, dtdy, lods, &skipped);
	return port_pixel_lods_other(mode, state, dtdx, dtdy, lods);
}

/* the plain form: the logarithm at every stage */
static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho;
		/* a cube map or a dot-product read has its level at each pixel
		   (port_lookup_lod) */
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* log2f of 0 is minus infinity, given at once (the library's way to it
		   is a slow path that sets the error flags; rho is never -0, a sum of
		   squares) */
		lods[stage] = port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* the steps are kept as written: no multiply joined with an add (the
   shader's NoContraction decoration is the same rule) */
#pragma STDC FP_CONTRACT OFF

float port_log2(float x)
{
	uint32_t bits, mantissa_bits;
	float exponent, m, x1, p;
	memcpy(&bits, &x, sizeof(bits));
	exponent = (float)((int32_t)((bits >> 23) & 0xffu) - 127);
	mantissa_bits = (bits & 0x7fffffu) | 0x3f800000u;
	memcpy(&m, &mantissa_bits, sizeof(m));
	/* log2(m) for m in [1, 2), by the polynomial (graphics.h) */
	x1 = m - 1.0f;
	p = PORT_LOG2_P6;
	p = p * x1 + PORT_LOG2_P5;
	p = p * x1 + PORT_LOG2_P4;
	p = p * x1 + PORT_LOG2_P3;
	p = p * x1 + PORT_LOG2_P2;
	p = p * x1 + PORT_LOG2_P1;
	p = p * x1 + PORT_LOG2_P0;
	return exponent + x1 * p;
}

void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	/* (one quotient a pixel: w, and every place and change a product with
	   it; the shader has its w for the depth from the same steps) */
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	DWORD stage;
	/* the coordinates a cube map or a dot-product read needs at the pixel,
	   with their changes (graphics_lod.h's value: the steps below) */
	state->point_set = 0;
	if (planes->needs)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			int c;
			if (!(planes->needs & (1u << stage)))
				continue;
			for (c = 0; c < 4; c++)
			{
				float value[3];
				port_lodc_value(planes->p[stage][c], across, down, w, planes->q[1], planes->q[2], value);
				state->point[stage][0][c] = value[0];
				state->point[stage][1][c] = value[1];
				state->point[stage][2][c] = value[2];
			}
		}
		state->point_set = 1;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], change[2][2], ux, vx, uy, vy, a, b, rho;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		for (k = 0; k < 2; k++)
		{
			float const *plane = planes->p[stage][k];
			float p = (plane[0] + plane[1] * across) + plane[2] * down;
			float t = p * w;
			change[k][0] = (plane[1] - t * planes->q[1]) * w;
			change[k][1] = (plane[2] - t * planes->q[2]) * w;
		}
		ux = change[0][0] * numbers[0];
		vx = change[1][0] * numbers[1];
		uy = change[0][1] * numbers[0];
		vy = change[1][1] * numbers[1];
		a = ux * ux + vx * vx;
		b = uy * uy + vy * vy;
		rho = a > b ? a : b;
		lods[stage] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	}
}

/* how a pixel reads a stage of port_pixel_spreads: the count, their level
   and the step they lie along, from the coordinates' changes
   port_pixel_lods_at left at the pixel; one read at the stage's level for
   a triangle without planes */
unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[8], DWORD most,
	float *lod, float step[2])
{
	float const *x = state->point[stage][1], *y = state->point[stage][2];
	float ux, vx, uy, vy, a, b, rho, shorter, least;
	unsigned count = 1, k;
	*lod = state->lods[stage];
	step[0] = step[1] = 0.0f;
	if (!state->point_set)
		return 1;
	ux = x[0] * numbers[0];
	vx = x[1] * numbers[1];
	uy = y[0] * numbers[0];
	vy = y[1] * numbers[1];
	a = ux * ux + vx * vx;
	b = uy * uy + vy * vy;
	rho = a > b ? a : b;
	shorter = a > b ? b : a;
	if (rho > 1.0f)
		for (k = 1; k < most; k++)
			count += rho > (float)(k * k) * shorter;
	least = rho * (1.0f / (float)(most * most));
	least = shorter > least ? shorter : least;
	*lod = port_stage_lod(least, 0.5f * port_log2(least), numbers);
	if (count > 1)
	{
		step[0] = a > b ? x[0] : y[0];
		step[1] = a > b ? x[1] : y[1];
	}
	return count;
}

#pragma STDC FP_CONTRACT DEFAULT

int port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4])
{
	state->point_set = 0;
	return port_pixel_lods(state, dtdx, dtdy, state->lods);
}

/* the depth test: the compare functions the alpha test has, the pixel's
   depth against the 24 bits above the stencil byte */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word)
{
	return port_compare(state->depth_function, depth, word >> 8);
}

/* the stencil test: the reference against the word's low byte, both
   through the mask, the reference on the compare's left */
int port_pixel_stencil_passes(struct port_pixel_state const *state, DWORD word)
{
	return port_compare(state->stencil_function, state->stencil_reference & state->stencil_mask,
		word & state->stencil_mask);
}

/* a stencil operation: the game's two (render_state_set_stencil_mode: keep, 0x1e00, and
   replace with the reference, 0x1e01) and the others of the public OpenGL
   numbers the graphics unit takes as they are (zero; one more or less,
   stopping at the ends or going round; every bit turned) */
DWORD port_pixel_stencil_word(struct port_pixel_state const *state, DWORD operation, DWORD word)
{
	DWORD old = word & 0xff, value;
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = state->stencil_reference; break;
	case 0: value = 0; break;
	case 0x1e02: value = old < 255 ? old + 1 : 255; break;
	case 0x1e03: value = old > 0 ? old - 1 : 0; break;
	case 0x150a: value = ~old; break;
	case 0x8507: value = old + 1; break;
	case 0x8508: value = old - 1; break;
	default: return word;                       /* keep (D3DSTENCILOP_KEEP), and any other */
	}
	return (word & ~state->stencil_write_mask) | (value & state->stencil_write_mask);
}
