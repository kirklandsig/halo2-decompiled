/* port/graphics/graphics_pixel.c: the pixel stage of the software
   rasteriser (no game name of its own): the textures set on the four
   stages read at a pixel's texture coordinates, the game's pixel program
   (the register combiners its D3DDevice_SetPixelShaderProgram words
   describe), the alpha test, the depth test's state and compare (the
   rasteriser weighs the depth, graphics_raster.c) and the blend with the
   target's pixel. The
   headless device draws every pixel through here when the draw needs it;
   the drawing backend hands such draws to this path as well, until it has
   its own (graphics_target.c).

   What the game's code shows:
   - The loading text (function_1f070 through function_35b90) sets its font
     on stage 0: the 256 x 256 bitmap function_1eff0 makes (bitmap format 9,
     flags 0x810: linear), which g_450768 makes device format 0x1d, 16 bits
     a pixel (g_453550). function_1f5c0 writes each glyph into it through
     the lock, row after row at the pitch the lock gives, with a border of
     0x0fff words around it: a transparent white, so the top four bits are
     the alpha and the other three groups of four the colour.
   - A linear texture's coordinates are in texels and a swizzled one's in
     fractions of its size: function_35b90 scales the vertex program's
     texture coordinates by 1 when the bitmap's flags have 0x10 (linear)
     and by one over the width and height when not (function_1f070's
     material +0x40 and +0x44; the program's register 85).
   - A swizzled texture's texels are in the order function_358d0 gives: the
     column's bits on the even bits of the offset, the row's on the odd
     ones, as far as the shorter side's bits go, then the longer side's
     remaining bits above them.
   - The stage states the game sets (function_35b90): the address modes
     1 (wrap) or 3 (clamp), the filters 1 (point) or 2 (linear).
   - The pixel program: function_35b90's words for the text (two stages:
     the texture times a constant, then times the vertex colour; the final
     combiner takes the result), with its constants packed by
     pack_color4f (alpha in the top byte, then red, green, blue).
     PSTextureModes holds 5 bits a stage (function_35b90 builds it), 1 for
     a stage that reads a 2D texture.
   - Blending: function_142f0's tables give the source factor (g_450718),
     the destination factor (g_4506e8) and the operation (g_4506b8) of
     each blend mode; mode 0, the text's, is the source alpha, one minus
     the source alpha, added. The values are the public OpenGL
     specification's numbers for those factors and operations, which the
     graphics unit takes as they are.

   - The texture modes: function_023540's own program (PSTextureModes
     0x2621, PSDotMapping 0x11) reads a flat texture on stage 0, takes a
     dot product on stage 1 (mode 17) and reads stage 2 at two dot
     products (mode 9), both mapping the texel as signed values (mapping
     1: the flat normal the game clears a normal map's target to,
     0x8080ff, is then 0, 0, 1). So the modes are 5 bits a stage and the
     mappings 4 bits a stage from stage 1. The game's map programs use
     the cube map mode (3) and the reflection modes (11 and 12) with it.
   - A cube map's header has bit 2 of the format word set
     (texture_cache_bitmap_build_texture: 0xd for bitmap type 2); the
     game makes its own cube maps with function_0159b0 and locks a face
     and a level (function_1d7d0). In the whole game a few draws have a
     cube map on a stage whose mode reads a flat texture, with a program
     that takes the stage's texel: read as the first face (a choice,
     port_sampler_setup).
   - The stencil test: function_15370's modes (always or equal or not
     equal to a reference through a mask, keep or replace, a write mask)
     and unknown_03bcb0.cpp's (always, replace).
   - The mip levels: texture_cache_bitmap_build_texture gives a map's
     texture one level more than bitmap_get_mipmap_count's number, over
     the map's pixel data, where the levels follow one another with
     nothing between (function_135a30 finds a level's pixel by adding up
     the levels before it, each half the size of the one before and never
     below one texel, or one block of four for a compressed bitmap).
     function_47ea0 sets the mip filter with the other two (1 point or 2
     linear), function_21a80 and function_023540's draws set it to 0 (no
     levels), and the level bias and the largest level are 0 wherever the
     code gives a value (function_189a0 passes a material's own).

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
#include <string.h>

#include "graphics.h"

struct port_pixel_counts port_pixel_counts;
struct port_pixel_unread port_pixel_unread;

/* ---- texture formats ---- */

/* how a format's texel is read: the bytes it takes (or the block kind) and
   its channels */
enum port_texel_kind
{
	PORT_TEXEL_NONE,
	PORT_TEXEL_ARGB8888,   /* 0x06, 0x12: a word, alpha on top */
	PORT_TEXEL_XRGB8888,   /* 0x07, 0x1e: the same, alpha 1 */
	PORT_TEXEL_ARGB4444,   /* 0x04, 0x1d (the font) */
	PORT_TEXEL_ARGB1555,   /* 0x02, 0x10 */
	PORT_TEXEL_XRGB1555,   /* 0x03, 0x1c */
	PORT_TEXEL_RGB565,     /* 0x05, 0x11 */
	PORT_TEXEL_Y8,         /* 0x00, 0x13: a grey, alpha 1 */
	PORT_TEXEL_AY8,        /* 0x01, 0x1b: a grey that is the alpha too */
	PORT_TEXEL_A8,         /* 0x19, 0x1f: an alpha alone (white) */
	PORT_TEXEL_A8Y8,       /* 0x1a, 0x20: alpha above a grey */
	PORT_TEXEL_P8,         /* 0x0b: an index into the stage's palette */
	PORT_TEXEL_DEPTH24,    /* 0x2e (round 344): a 24-bit depth above the stencil byte, read through the
	                          shadow compare (port_shadow_test) */
	PORT_TEXEL_DXT1,       /* 0x0c: 4 x 4 blocks of 8 bytes */
	PORT_TEXEL_DXT3,       /* 0x0e: 4 x 4 blocks of 16 bytes, explicit alpha */
	PORT_TEXEL_DXT5        /* 0x0f: 4 x 4 blocks of 16 bytes, interpolated alpha */
};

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
	case 0x0c: return PORT_TEXEL_DXT1;
	case 0x0e: return PORT_TEXEL_DXT3;
	case 0x0f: return PORT_TEXEL_DXT5;
	}
	return PORT_TEXEL_NONE;
}

/* the offset of a texel in a swizzled level (function_358d0's order; since
   round 346 graphics_target.c's swizzled targets use it too) */
DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height)
{
	DWORD offset = 0, bit = 0, out = 0;
	DWORD wbits = 0, hbits = 0, common;
	while ((1u << wbits) < width)
		wbits++;
	while ((1u << hbits) < height)
		hbits++;
	common = wbits < hbits ? wbits : hbits;
	for (bit = 0; bit < common; bit++)
	{
		offset |= ((x >> bit) & 1u) << out++;
		offset |= ((y >> bit) & 1u) << out++;
	}
	if (wbits > common)
		offset |= (x >> common) << out;
	else if (hbits > common)
		offset |= (y >> common) << out;
	return offset;
}

/* the offset of a texel in a swizzled volume level (round 343), as the
   public descriptions of the graphics unit's texture layout give it: the
   bits of x, y and z dealt in turn from the lowest, each dimension
   dropping out when its bits run out (so a volume one slice deep is
   port_swizzle's order). The game's own volumes are swizzled in its maps'
   data; the one it makes itself (function_1d0e0's 4 x 4 x 4) it fills
   word by word with two colours in turn. */
static DWORD port_swizzle3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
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

/* a colour word (alpha, red, green, blue from the top byte) to the four
   parts, red first */
static void port_word_color(DWORD word, float out[4])
{
	out[0] = (float)((word >> 16) & 0xff) / 255.0f;
	out[1] = (float)((word >> 8) & 0xff) / 255.0f;
	out[2] = (float)(word & 0xff) / 255.0f;
	out[3] = (float)(word >> 24) / 255.0f;
}

/* a 16-bit 5-6-5 colour to 8-bit parts (the top bits repeated below) */
static void port_565(unsigned value, unsigned rgb[3])
{
	unsigned r = (value >> 11) & 31, g = (value >> 5) & 63, b = value & 31;
	rgb[0] = (r << 3) | (r >> 2);
	rgb[1] = (g << 2) | (g >> 4);
	rgb[2] = (b << 3) | (b >> 2);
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
	out[0] = (float)rgb[0] / 255.0f;
	out[1] = (float)rgb[1] / 255.0f;
	out[2] = (float)rgb[2] / 255.0f;
	out[3] = (float)alpha / 255.0f;
}

/* the shadow compare of a depth texel (round 344): the texel's 24-bit
   depth against the read's reference, under D3DRS_SHADOWFUNC's function
   (the public OpenGL numbers, as the game's other compare states: 0x200
   never to 0x207 always; any other value never), 1 where it holds. The
   texel's depth is on the left: the game draws its shadow map with the
   depth cleared to 1.0, the largest depth, and a depth offset of 550 and
   a slope of 2 (function_0495e0), and reads it in the light's pass
   (render mode 11, which adds the light) under 0x204, greater: so a place
   nothing stands in front of, where the texel holds the clear or the
   offset depth of the place itself, gives 1, lit (a choice the game's
   own passes support; see the README) */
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

/* one texel's bytes at p (a format that is not compressed) */
static void port_texel_bytes(struct port_sampler const *s, BYTE const *p, float out[4])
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
		out[0] = (float)((v >> 8) & 15) / 15.0f;
		out[1] = (float)((v >> 4) & 15) / 15.0f;
		out[2] = (float)(v & 15) / 15.0f;
		out[3] = (float)((v >> 12) & 15) / 15.0f;
		break;
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
		v = p[0] | (p[1] << 8);
		out[0] = (float)((v >> 10) & 31) / 31.0f;
		out[1] = (float)((v >> 5) & 31) / 31.0f;
		out[2] = (float)(v & 31) / 31.0f;
		out[3] = s->kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		break;
	case PORT_TEXEL_RGB565:
		v = p[0] | (p[1] << 8);
		out[0] = (float)((v >> 11) & 31) / 31.0f;
		out[1] = (float)((v >> 5) & 63) / 63.0f;
		out[2] = (float)(v & 31) / 31.0f;
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_Y8:
		out[0] = out[1] = out[2] = (float)p[0] / 255.0f;
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_AY8:
		out[0] = out[1] = out[2] = out[3] = (float)p[0] / 255.0f;
		break;
	case PORT_TEXEL_A8:
		out[0] = out[1] = out[2] = 1.0f;
		out[3] = (float)p[0] / 255.0f;
		break;
	case PORT_TEXEL_A8Y8:
		out[0] = out[1] = out[2] = (float)p[0] / 255.0f;
		out[3] = (float)p[1] / 255.0f;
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
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	}
}

/* one texel, at whole texel x and y (already inside the level) */
static void port_texel(struct port_sampler const *s, DWORD x, DWORD y, float out[4])
{
	if (s->kind >= PORT_TEXEL_DXT1)
	{
		port_block_texel(s, x, y, out);
		return;
	}
	/* a swizzled volume read as a flat texture: its first slice, in the
	   volume's order */
	port_texel_bytes(s, s->bits + (s->swizzled ? (s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height,
		s->depth) : port_swizzle(x, y, s->width, s->height)) * s->bytes : y * s->pitch + x * s->bytes), out);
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
}

/* a whole texel coordinate through the stage's address mode; 0 when it
   lands on the border */
static int port_address(DWORD mode, long i, DWORD size, DWORD *out)
{
	long n = (long)size;
	switch (mode)
	{
	case 1: /* wrap */
		i %= n;
		if (i < 0)
			i += n;
		break;
	case 2: /* mirror */
	{
		long period = 2 * n;
		i %= period;
		if (i < 0)
			i += period;
		if (i >= n)
			i = period - 1 - i;
		break;
	}
	case 4: /* border */
		if (i < 0 || i >= n)
			return 0;
		break;
	default: /* clamp (3), and any other */
		if (i < 0)
			i = 0;
		if (i >= n)
			i = n - 1;
		break;
	}
	*out = (DWORD)i;
	return 1;
}

static void port_texel_at(struct port_sampler const *s, long i, long j, float out[4])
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
		port_texel_at(s, (long)floorf(u), (long)floorf(v), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f;
		float iu = floorf(fu), iv = floorf(fv);
		float a = fu - iu, b = fv - iv;
		float t00[4], t10[4], t01[4], t11[4];
		long i = (long)iu, j = (long)iv;
		int c;
		port_texel_at(s, i, j, t00);
		port_texel_at(s, i + 1, j, t10);
		port_texel_at(s, i, j + 1, t01);
		port_texel_at(s, i + 1, j + 1, t11);
		for (c = 0; c < 4; c++)
		{
			float top = t00[c] + (t10[c] - t00[c]) * a;
			float bottom = t01[c] + (t11[c] - t01[c]) * a;
			out[c] = top + (bottom - top) * b;
		}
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
   part (round 343) */
static void port_sample3(struct port_sampler const *s, float u, float v, float w, int linear, float out[4])
{
	if (!linear)
	{
		port_texel3_at(s, (long)floorf(u), (long)floorf(v), (long)floorf(w), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f, fw = w - 0.5f;
		float iu = floorf(fu), iv = floorf(fv), iw = floorf(fw);
		float a = fu - iu, b = fv - iv, d = fw - iw;
		float slices[2][4];
		long i = (long)iu, j = (long)iv, k = (long)iw;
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

/* the sampler of a stage: the texture set on it, its levels, the
   stage's address modes and filters; kind: what the mode reads, 0 a flat
   texture, 1 a cube map, 2 a volume (round 343) */
static void port_sampler_setup(DWORD stage, struct port_sampler *s, int kind)
{
	struct D3DPixelContainer const *texture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
	struct port_level level;
	int cube = kind == 1, volume_texture, flat_as_cube = 0;
	DWORD format, faces = cube ? 6 : 1;
	memset(s, 0, sizeof(*s));
	if (!texture || !texture->Data)
		return;
	format = (texture->Format >> 8) & 0xff;
	s->kind = port_texel_kind(format);
	if (s->kind == PORT_TEXEL_NONE)
	{
		port_pixel_counts.formats_unknown++;
		port_pixel_unread.formats[format]++;
		port_graphics_note("graphics: a texture format the pixel stage does not read yet: counted, read as 0");
		return;
	}
	/* the header's dimensions: 3 a volume (graphics_resources.c's
	   creation, the game's bitmaps of type 1) */
	volume_texture = ((texture->Format >> 4) & 0xf) == 3;
	/* a cube map on a stage whose mode reads a flat texture (the whole
	   game draws so, with a program whose combiners take the stage's
	   texel): read as the flat texture its header describes without the
	   cube bit, which is its first face and that face's levels. A choice:
	   the game's code shows no value for it. Since round 343 the same
	   rule the other ways round, choices too: a flat texture where the
	   mode reads a cube map is every face of it (the faces no bytes
	   apart); a volume where the mode reads a flat texture is its first
	   slice, with each level's first slice; a flat texture where the mode
	   reads a volume is a volume one slice deep (a cube map there: its
	   first face so). Since round 344 the last of them, a choice too: a
	   volume where the mode reads a cube map is its first slice on every
	   face (the two rules above together; each level's first slice). */
	if (kind != 1 && (texture->Format & PORT_FORMAT_CUBEMAP))
		port_pixel_counts.cube_faces_flat++;
	if (cube && volume_texture)
	{
		flat_as_cube = 1;
		port_pixel_counts.volume_as_cube++;
	}
	else if (cube && !(texture->Format & PORT_FORMAT_CUBEMAP))
	{
		flat_as_cube = 1;
		port_pixel_counts.flat_as_cube++;
	}
	if (kind == 0 && volume_texture)
		port_pixel_counts.volume_as_flat++;
	if (kind == 2 && !volume_texture && ((texture->Format >> 8) & 0xff) != PORT_SHADOW_FORMAT)
		port_pixel_counts.flat_as_volume++;
	if (!port_container_level(texture, 0, 0, &level) || !level.width || !level.height)
		return;
	/* a volume's depth, also where its first slice is read as a flat
	   texture: a swizzled volume's slices are interleaved in its order
	   (port_texel reads slice 0 in it), so its whole bytes are read */
	s->depth = volume_texture ? level.depth : 1;
	s->slice = level.slice;
	/* a depth texture under mode 2 (round 344) is the shadow compare's
	   flat read, not a volume (port_sample_shadow) */
	if (kind == 2 && format != PORT_SHADOW_FORMAT)
	{
		s->volume = 1;
		s->address_w = D3D__TextureState[stage][D3DTSS_ADDRESSW];
		if (!volume_texture)
			level.size = level.slice;
	}
	if (cube)
	{
		s->cube = 1;
		s->face_bytes = flat_as_cube ? 0 : port_face_bytes(texture);
		if (!flat_as_cube && s->face_bytes < level.size)
			return;
	}
	/* the data word is a physical address: the device's own memory or
	   the game's (0x61000 up, function_12b400), both read at | 0x80000000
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
	s->width = level.width;
	s->height = level.height;
	s->pitch = level.pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->size = level.size;
	s->levels = (texture->Format >> 16) & 0xf;
	s->linear = port_format_linear(format);
	/* a depth texture (round 344): linear where its header has a size
	   word, as entry 9's (function_1df20 sets it for a linear surface
	   alone; function_1d6f0 gives the format to both kinds); its
	   coordinates are then in texels (the light's vertex constants scale
	   them by the map's 512, function_0494b0). One level, and the shadow
	   function the stage reads it under */
	if (s->kind == PORT_TEXEL_DEPTH24)
	{
		s->linear = texture->Size != 0;
		s->levels = 1;
		s->shadow_function = D3D__RenderState[D3DRS_SHADOWFUNC];
		port_pixel_counts.shadow_draws++;
	}
	s->swizzled = !s->linear && s->kind < PORT_TEXEL_DXT1;
	s->address_u = D3D__TextureState[stage][D3DTSS_ADDRESSU];
	s->address_v = D3D__TextureState[stage][D3DTSS_ADDRESSV];
	s->mag_filter = D3D__TextureState[stage][D3DTSS_MAGFILTER];
	s->min_filter = D3D__TextureState[stage][D3DTSS_MINFILTER];
	s->border = D3D__TextureState[stage][D3DTSS_BORDERCOLOR];
	if (s->kind == PORT_TEXEL_P8)
	{
		struct D3DPalette const *palette = port_graphics.palettes[stage];
		if (palette && palette->Data >= 0x61000u && (unsigned long long)palette->Data + 1024 <= PORT_VIDEO_PHYSICAL_END)
			s->palette = (DWORD const *)port_video_pointer(palette->Data);
	}
	/* the levels after level 0, for a texture whose format word gives
	   more than one (a linear texture has one): in a texture the device
	   made at the device's own places (graphics_memory.c), in one the game
	   made over its map's pixel data one after the other with nothing
	   between (function_135a30's sum); as far as the memory goes and down
	   to one texel. A cube map's levels lie so within each of its faces
	   (port_face_bytes), so a level starts the same number of bytes after
	   its face's first byte in all six. */
	s->mips[0].width = level.width;
	s->mips[0].height = level.height;
	s->mips[0].pitch = level.pitch;
	s->mips[0].size = level.size;
	s->mips[0].depth = s->depth;
	s->mips[0].slice = level.slice;
	s->mip_levels = 1;
	if (!texture->Size)
	{
		int own = port_resource_lookup(texture) != NULL;
		DWORD after = level.size, i;
		for (i = 1; i < s->levels && i < PORT_SAMPLER_LEVELS; i++)
		{
			struct port_level next;
			DWORD at;
			if (s->mips[i - 1].width == 1 && s->mips[i - 1].height == 1 && s->mips[i - 1].depth <= 1)
				break;
			if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
				break;
			at = own ? next.offset - level.offset : after;
			/* a volume's whole level comes before the next */
			after += next.size;
			if ((unsigned long long)texture->Data + level.offset + (unsigned long long)(faces - 1) * s->face_bytes +
				at + next.size > PORT_VIDEO_PHYSICAL_END)
				break;
			if (cube && !flat_as_cube && (unsigned long long)at + next.size > s->face_bytes)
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
	s->mip_filter = D3D__TextureState[stage][D3DTSS_MIPFILTER];
	s->max_level = D3D__TextureState[stage][D3DTSS_MAXMIPLEVEL];
	/* the level bias: a float's bits in the state's word, as the public
	   description of that state gives it (0 is 0 either way) */
	memcpy(&s->lod_bias, &D3D__TextureState[stage][D3DTSS_MIPMAPLODBIAS], sizeof(float));
	if (!(fabsf(s->lod_bias) < 16.0f))
	{
		s->lod_bias = 0.0f;
		port_pixel_counts.lod_biases_unknown++;
	}
	s->mip_reads = s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE;
	s->on = 1;
}

/* one level of a sampler's texture as a sampler of its own (the level
   table left out: nothing that reads a texel needs it) */
static void port_sampler_level_of(struct port_sampler const *sampler, DWORD level, struct port_sampler *out)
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
	for (y = 0; y < s.height; y++)
		for (x = 0; x < s.width; x++, out += 4)
			port_texel(&s, x, y, out);
}

/* ---- a cube map's faces, and the level of detail of the reads whose
   place is worked out at the pixel: graphics_lod.h's steps as
   single-precision C arithmetic, each kept as written (no multiply joined
   with an add: the shader's NoContraction decoration is the same rule) ---- */

#pragma STDC FP_CONTRACT OFF
#define LOD_T float
#define LOD_B int
#define LOD_PARAM
#define LOD_ARG
#define LOD_FN(name) port_lodc_##name
#define LOD_CONST(x) (x)
#define LOD_ADD(a, b) ((a) + (b))
#define LOD_SUB(a, b) ((a) - (b))
#define LOD_MUL(a, b) ((a) * (b))
#define LOD_DIV(a, b) ((a) / (b))
#define LOD_NEG(a) (-(a))
#define LOD_ABS(a) fabsf(a)
#define LOD_GT(a, b) ((a) > (b))
#define LOD_GE(a, b) ((a) >= (b))
#define LOD_AND(a, b) ((a) && (b))
#define LOD_SEL(condition, a, b) ((condition) ? (a) : (b))
#include "graphics_lod.h"
#pragma STDC FP_CONTRACT DEFAULT

/* the counts of the texture kinds read as another kind and of the
   volume reads (round 343), for the tests: flat as a cube map, a volume
   as flat, flat as a volume, pixels read from a volume; and a volume as
   a cube map, and the draws and pixels that read a depth texture through
   the shadow compare (round 344) */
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
		{
			DWORD mode = (state->definition.PSTextureModes >> (5 * stage)) & 31;
			int known = 1;
			state->texture_modes[stage] = mode;
			/* the mapping of the texel a dot-product mode reads: 4 bits a
			   stage from stage 1 (function_023540's 0x11: stages 1 and 2);
			   the stage it reads: stage 2's choice in bits 16 to 19 and
			   stage 3's in bits 20 to 23 of PSInputTexture, stage 1 always
			   stage 0 */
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
				/* a volume at the stage's three coordinates (round 343):
				   the public descriptions of the graphics unit's texture
				   modes give 2 for it, between the flat texture's 1 and
				   the cube map's 3 */
				port_sampler_setup(stage, &state->samplers[stage], 2);
				break;
			case 3:
				port_sampler_setup(stage, &state->samplers[stage], 1);
				break;
			case 17:
				/* a dot product alone: stages 1 and 2 */
				known = stage == 1 || stage == 2;
				break;
			case 9:
				/* a flat texture at two dot products: stage 2 after a dot
				   product on stage 1 (function_023540's 0x2621) */
				known = stage == 2 && state->texture_modes[1] == 17;
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 0);
				break;
			case 11:
				/* a cube map at three dot products: stage 2, between a dot
				   product on stage 1 and stage 3's */
				known = stage == 2 && state->texture_modes[1] == 17;
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 1);
				break;
			case 12:
				/* a cube map at the reflection of the eye: stage 3 after
				   dot products on stages 1 and 2 */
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
				port_graphics_note("graphics: a pixel program's texture mode the pixel stage does not run yet: "
					"counted, read as 0");
			}
		}
		/* the fog register (3) as an input of a general stage's halves or
		   of the final combiner, with fog on (the game turns it on at
		   start-up, unknown_01cf50.cpp, and sets no fog table mode, range
		   or density anywhere: the factor is the vertex program's own fog
		   output): the register's alpha is then that factor weighed across
		   the triangle, kept within 0 to 1; counted */
		if (D3D__RenderState[D3DRS_FOGENABLE])
		{
			DWORD count = state->definition.PSCombinerCount & 0xff, i, shift;
			int fog = 0;
			for (i = 0; i < count && i < 8; i++)
				for (shift = 0; shift < 32; shift += 8)
					if (((state->definition.PSRGBInputs[i] >> shift) & 15) == 3 ||
						((state->definition.PSAlphaInputs[i] >> shift) & 15) == 3)
						fog = 1;
			for (shift = 0; shift < 32; shift += 8)
				if (((state->definition.PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
					(shift && ((state->definition.PSFinalCombinerInputsEFG >> shift) & 15) == 3))
					fog = 1;
			if (fog)
			{
				state->fog = 1;
				port_pixel_counts.fog_reads++;
			}
		}
		/* stage 2's cube map at three dot products needs stage 3's */
		if (state->texture_modes[2] == 11 && state->texture_modes[3] != 12 && state->texture_modes[3] != 17)
		{
			state->texture_modes[2] = 0;
			port_pixel_counts.texture_modes_unknown++;
			port_pixel_unread.modes[11]++;
		}
	}
	if (state->blend && state->operation != 0x8006 && state->operation != 0x8007 && state->operation != 0x8008 &&
		state->operation != 0x800a && state->operation != 0x800b)
		port_graphics_note("graphics: a blend operation the pixel stage does not know: taken as adding");
	/* the depth test: D3DRS_ZENABLE 1 tests the window z, 2 (what the
	   game sets for its 3D draws: function_043a40, function_02b400,
	   function_023540) tests w. The game scales its projection so w is
	   in 24-bit depth units: function_13450 sets the far clip plane to
	   16777215 and the near one to near over far times 16777215, so w at
	   the far plane is the largest depth word; the word holds w as it is.
	   On a depth target the device can read (the 0x2a format, 24 bits of
	   depth above the stencil byte). The stencil test works on that byte:
	   the reference and the byte go through D3DRS_STENCILMASK and are
	   compared (the reference on the left: function_15370's modes 3 and 4
	   ask for a byte equal or not equal to 0 under the mask), and one of
	   three operations follows (function_15370: keep, or replace with the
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
				state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
				state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
				state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
				state->depth_near = 0.0f;
				state->depth_near_test = 0.0f;
				state->depth_far = 16777215.0f;
				if (port_graphics.device)
				{
					float near_plane, far_plane;
					memcpy(&near_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_NEAR,
						sizeof(float));
					memcpy(&far_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_FAR, sizeof(float));
					if (far_plane > near_plane && near_plane >= 0.0f)
					{
						state->depth_near = near_plane;
						state->depth_far = far_plane;
						/* the triangles are cut at the near plane before
						   they are drawn (port_clip_near), so no pixel of
						   theirs lies before it; but a pixel's own w, from
						   the triangle's plane, can come out a last bit
						   before it right at the cut, and not the same bit
						   in both paths. The pixels are tested against a
						   plane a 1024th nearer, which none of them reaches
						   either way (the far plane, where nothing is cut,
						   is tested as it is) */
						state->depth_near_test = near_plane - near_plane * (1.0f / 1024.0f);
					}
				}
				/* round 345: the depth offset. The light passes that draw
				   the casters into the shadow map turn it on with the depth
				   test on z (function_0495e0: D3DRS_SOLIDOFFSETENABLE 1, the
				   offset 550.0 and the slope 2.0, both floats in the state's
				   word) and off after them (function_0496a0). Each
				   triangle's depth moves by the offset plus the slope times
				   the largest change of its depth across one pixel, in the
				   depth word's steps, before it is tested and written: the
				   casters' depths lie a little further from the light than
				   the surfaces themselves, so a surface that reads the map
				   is not in its own shadow. Not on w (no pass of the game's
				   sets it there) */
				if (state->depth == 1 && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE])
				{
					float units, slope;
					memcpy(&units, &D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET], sizeof(units));
					memcpy(&slope, &D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE], sizeof(slope));
					if (isfinite(units) && isfinite(slope))
					{
						state->depth_offset = 1;
						state->depth_offset_units = units;
						state->depth_offset_slope = slope;
					}
				}
			}
			if (D3D__RenderState[D3DRS_STENCILENABLE])
			{
				state->stencil = 1;
				state->stencil_function = D3D__RenderState[D3DRS_STENCILFUNC];
				state->stencil_reference = D3D__RenderState[D3DRS_STENCILREF] & 0xff;
				state->stencil_mask = D3D__RenderState[D3DRS_STENCILMASK] & 0xff;
				state->stencil_write_mask = D3D__RenderState[D3DRS_STENCILWRITEMASK] & 0xff;
				state->stencil_fail = D3D__RenderState[D3DRS_STENCILFAIL];
				state->stencil_depth_fail = D3D__RenderState[D3DRS_STENCILZFAIL];
				state->stencil_pass = D3D__RenderState[D3DRS_STENCILPASS];
				state->stencil_late = state->alpha_test && (state->stencil_fail != D3DSTENCILOP_KEEP ||
					state->stencil_depth_fail != D3DSTENCILOP_KEEP);
				port_pixel_counts.stencil_draws++;
			}
		}
	}
	state->on = state->program || state->blend || state->alpha_test || state->depth || state->stencil;
	return state->on;
}



/* ---- the pixel program: the register combiners ---- */

/* the registers a program reads and writes, four parts each (red, green,
   blue, alpha); the numbers are the input bytes' low four bits */
enum
{
	PORT_REG_ZERO = 0, PORT_REG_C0 = 1, PORT_REG_C1 = 2, PORT_REG_FOG = 3, PORT_REG_V0 = 4, PORT_REG_V1 = 5,
	PORT_REG_T0 = 8, PORT_REG_R0 = 12, PORT_REG_R1 = 13, PORT_REG_V1R0 = 14, PORT_REG_EF = 15
};

static float port_clamp(float value, float low, float high)
{
	return value < low ? low : value > high ? high : value;
}

/* an input's mapping (the input byte's bits 5 to 7) */
static float port_map(float value, unsigned mapping)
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
static void port_input(float const registers[16][4], unsigned byte, int alpha_portion, float out[3])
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

/* an output's scale and bias (the output word's bits 15 to 17) */
static float port_scale(float value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 1: return value - 0.5f;             /* bias */
	case 2: return value * 2.0f;             /* shift left 1 */
	case 3: return (value - 0.5f) * 2.0f;    /* bias, shift left 1 */
	case 4: return value * 4.0f;             /* shift left 2 */
	case 6: return value * 0.5f;             /* shift right 1 */
	default: return value;
	}
}

/* one general combiner stage's half (colour or alpha): the inputs word,
   the outputs word; the results written to the stage's new registers */
static void port_combiner_half(float const registers[16][4], float next[16][4], DWORD inputs, DWORD outputs,
	int alpha_portion, int mux_msb)
{
	int n = alpha_portion ? 1 : 3, i;
	float a[3], b[3], c[3], d[3], ab[3], cd[3], sum[3];
	unsigned ab_out = (outputs >> 4) & 15, cd_out = outputs & 15, sum_out = (outputs >> 8) & 15;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	port_input(registers, (inputs >> 24) & 0xff, alpha_portion, a);
	port_input(registers, (inputs >> 16) & 0xff, alpha_portion, b);
	port_input(registers, (inputs >> 8) & 0xff, alpha_portion, c);
	port_input(registers, inputs & 0xff, alpha_portion, d);
	if (ab_dot)
		ab[0] = ab[1] = ab[2] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	else
		for (i = 0; i < n; i++)
			ab[i] = a[i] * b[i];
	if (cd_dot)
		cd[0] = cd[1] = cd[2] = c[0] * d[0] + c[1] * d[1] + c[2] * d[2];
	else
		for (i = 0; i < n; i++)
			cd[i] = c[i] * d[i];
	for (i = 0; i < n; i++)
	{
		if (mux)
		{
			/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
			unsigned r0a = (unsigned)lrintf(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum[i] = choose_cd ? cd[i] : ab[i];
		}
		else
			sum[i] = ab[i] + cd[i];
		ab[i] = port_clamp(port_scale(ab[i], mapping), -1.0f, 1.0f);
		cd[i] = port_clamp(port_scale(cd[i], mapping), -1.0f, 1.0f);
		sum[i] = port_clamp(port_scale(sum[i], mapping), -1.0f, 1.0f);
	}
	if (alpha_portion)
	{
		if (ab_out)
			next[ab_out][3] = ab[0];
		if (cd_out)
			next[cd_out][3] = cd[0];
		if (sum_out)
			next[sum_out][3] = sum[0];
		return;
	}
	for (i = 0; i < 3; i++)
	{
		if (ab_out)
			next[ab_out][i] = ab[i];
		if (cd_out)
			next[cd_out][i] = cd[i];
		if (sum_out)
			next[sum_out][i] = sum[i];
	}
	/* the blue of a dot product into the alpha as well (bits 18 and 19) */
	if ((outputs & 0x40000) && ab_out)
		next[ab_out][3] = ab[2];
	if ((outputs & 0x80000) && cd_out)
		next[cd_out][3] = cd[2];
}

/* the final combiner's input: a register's colour (or alpha) mapped as
   unsigned or unsigned inverted (bit 5), with its two registers of its own
   (14: V1 + R0, 15: E times F) */
static void port_final_input(float const registers[16][4], unsigned byte, float const sum[3], float const ef[3],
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
		value = port_clamp(value, 0.0f, 1.0f);
		out[i] = invert ? 1.0f - value : value;
	}
}

static void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4])
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	DWORD count = def->PSCombinerCount & 0xff, i;
	int mux_msb = (def->PSCombinerCount & 0x100) != 0;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	float next[16][4], e[3], f[3], ef[3] = { 0, 0, 0 }, sum[3] = { 0, 0, 0 }, a[3], b[3], c[3], d[3], g[3];
	unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
	if (count > 8)
		count = 8;
	for (i = 0; i < count; i++)
	{
		port_word_color(def->PSConstant0[unique_c0 ? i : 0], registers[PORT_REG_C0]);
		port_word_color(def->PSConstant1[unique_c1 ? i : 0], registers[PORT_REG_C1]);
		memcpy(next, registers, sizeof(next));
		port_combiner_half(registers, next, def->PSRGBInputs[i], def->PSRGBOutputs[i], 0, mux_msb);
		port_combiner_half(registers, next, def->PSAlphaInputs[i], def->PSAlphaOutputs[i], 1, mux_msb);
		memcpy(registers, next, sizeof(next));
	}
	/* the final combiner: its own two constants */
	port_word_color(state->final_constants[0], registers[PORT_REG_C0]);
	port_word_color(state->final_constants[1], registers[PORT_REG_C1]);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 24) & 0xff, sum, ef, 0, e);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 16) & 0xff, sum, ef, 0, f);
	for (i = 0; i < 3; i++)
	{
		float v1 = port_clamp(registers[PORT_REG_V1][i], 0.0f, 1.0f);
		float r0 = port_clamp(registers[PORT_REG_R0][i], 0.0f, 1.0f);
		if (flags & 0x40)
			v1 = 1.0f - v1;
		if (flags & 0x20)
			r0 = 1.0f - r0;
		sum[i] = v1 + r0;
		if (flags & 0x80)
			sum[i] = port_clamp(sum[i], 0.0f, 1.0f);
		ef[i] = e[i] * f[i];
	}
	port_final_input(registers, (def->PSFinalCombinerInputsABCD >> 24) & 0xff, sum, ef, 0, a);
	port_final_input(registers, (def->PSFinalCombinerInputsABCD >> 16) & 0xff, sum, ef, 0, b);
	port_final_input(registers, (def->PSFinalCombinerInputsABCD >> 8) & 0xff, sum, ef, 0, c);
	port_final_input(registers, def->PSFinalCombinerInputsABCD & 0xff, sum, ef, 0, d);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 8) & 0xff, sum, ef, 1, g);
	for (i = 0; i < 3; i++)
		out[i] = port_clamp(a[i] * b[i] + (1.0f - a[i]) * c[i] + d[i], 0.0f, 1.0f);
	out[3] = port_clamp(g[0], 0.0f, 1.0f);
}

/* ---- the texture stages ---- */

/* one level of a sampler's texture, or of one face of a cube map
   (face_offset bytes after the first face, its edges clamped), as a
   sampler of its own */
static void port_sampler_face_level(struct port_sampler const *s, DWORD level, size_t face_offset,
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
static void port_sample_lod(struct port_pixel_state const *state, struct port_sampler const *s, size_t face_offset,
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

/* a depth texture read through the shadow compare (round 344): at the
   first two coordinates over q (in texels for a linear map, as entry 9
   is) through the stage's filter and address modes, each texel compared
   with the third coordinate over q (port_shadow_test), on a copy of the
   sampler that carries it (one level). The game reads its maps so under
   mode 2 (its light passes' programs, PSTextureModes 0x22); mode 1 reads
   them the same */
static void port_sample_shadow(struct port_pixel_state const *state, struct port_sampler const *s,
	float const coordinates[4], float lod, float out[4])
{
	struct port_sampler compare;
	float q = coordinates[3] != 0.0f ? coordinates[3] : 1.0f;
	memcpy(&compare, s, offsetof(struct port_sampler, mips));
	compare.mip_levels = 1;
	compare.shadow_reference = coordinates[2] / q;
	port_sample_lod(state, &compare, 0, coordinates[0] / q, coordinates[1] / q, lod, out);
	state->counts->shadow_lookups++;
}

/* a volume at u, v, w (fractions of its size; u and v in texels for a
   linear texture) through the stage's level of detail, as port_sample_lod
   reads a flat texture: the level of detail is the flat texture's, from
   the changes of the first two coordinates alone (a choice: the game's
   code shows no rule for a volume's level), and each level is its own
   depth deep (half the one before, one slice at least) */
static void port_sample_volume(struct port_pixel_state const *state, struct port_sampler const *s, float u, float v,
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
static void port_sample_cube(struct port_pixel_state const *state, DWORD stage, float const direction[3], float lod,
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

/* the level of detail of a read whose place is worked out at the pixel
   (a cube map, the dot-product reads), from the stages' coordinates and
   their changes there (the state's point) and the dot products' vectors:
   graphics_lod.h's rho, then the stage's rule as for any other read. 0
   (the magnifying filter, level 0) for a triangle without planes. */
static float port_lookup_lod(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3])
{
	float numbers[8], rho, lod;
	if (!state->point_set)
		return 0.0f;
	port_stage_lod_numbers(&state->samplers[stage], numbers);
	rho = port_lodc_lookup_rho(stage, mode, (float const (*)[3][4])state->point, vectors, numbers[0], numbers[1]);
	lod = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	if (lod > 0.0f)
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

/* the vector a dot-product mode makes of the texel it reads (red, green,
   blue as x, y, z), by the stage's mapping: 0 the parts as they are (0 to
   1); 1 each byte as a signed value about 128 (128 is 0, 255 is 1: the
   mapping function_023540's program asks for, under which the flat normal
   0x8080ff is 0, 0, 1); 2 and 3 the byte as a two's complement number,
   over 127.5 with a half added, or over 127; 4 two 16-bit values (alpha
   above red, green above blue) as fractions with a third part of 1; 5 to
   7 the same two as signed values with the third part making the length
   1 */
static float port_signed_byte(float value, DWORD mapping)
{
	float byte = floorf(port_clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
	switch (mapping)
	{
	case 1: return (byte - 128.0f) / 127.0f;
	case 2: return byte >= 128.0f ? (byte - 255.5f) / 127.5f : (byte + 0.5f) / 127.5f;
	default: return byte >= 128.0f ? (byte - 256.0f) / 127.0f : byte / 127.0f;
	}
}

static void port_dot_vector(float const texel[4], DWORD mapping, float out[3])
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
		float high = floorf(port_clamp(texel[3], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			floorf(port_clamp(texel[0], 0.0f, 1.0f) * 255.0f + 0.5f);
		float low = floorf(port_clamp(texel[1], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			floorf(port_clamp(texel[2], 0.0f, 1.0f) * 255.0f + 0.5f);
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
		/* no program: the vertex colour, as before the pixel stage */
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
	/* the fog register: the fog colour (D3DRS_FOGCOLOR: unknown_03bcb0.cpp
	   sets it from the scene's fog) and, in its alpha, the fog factor: the
	   vertex program's fog output weighed across the triangle, within 0 to
	   1, where 1 leaves the pixel as it is (the program's final combiner
	   mixes by it); 1 without fog */
	port_word_color(D3D__RenderState[D3DRS_FOGCOLOR] | 0xff000000u, registers[PORT_REG_FOG]);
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
				/* a 2D texture: the coordinates over q (a depth texture:
				   the shadow compare, round 344) */
				float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_lod(state, s, 0, texture[stage][0] / q, texture[stage][1] / q, state->lods[stage], t);
			}
			break;
		case 2:
			if (s->on)
			{
				/* a volume (round 343): the three coordinates over q; a
				   depth texture (round 344): the shadow compare, as the
				   game's light passes read their map (PSTextureModes 0x22:
				   the map on stage 0 under this mode) */
				float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_volume(state, s, texture[stage][0] / q, texture[stage][1] / q, texture[stage][2] / q,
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
				along = length > 0.0f ? 2.0f * along / length : 0.0f;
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
	/* R0 starts with stage 0's alpha */
	registers[PORT_REG_R0][3] = registers[PORT_REG_T0][3];
	port_combine(state, registers, out);
	state->counts->shaded++;
	return 1;
}

/* ---- the alpha test and the blend ---- */

static int port_compare(DWORD function, DWORD value, DWORD reference)
{
	switch (function)
	{
	case 0x200: return 0;                       /* never */
	case 0x201: return value < reference;       /* less */
	case D3DCMP_EQUAL: return value == reference;
	case D3DCMP_LESSEQUAL: return value <= reference;
	case D3DCMP_GREATER: return value > reference;
	case D3DCMP_NOTEQUAL: return value != reference;
	case D3DCMP_GREATEREQUAL: return value >= reference;
	default: return 1;                          /* always (0x207) */
	}
}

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
	apart = lrintf(port_clamp(color[3], 0.0f, 1.0f) * 255.0f) - (long)state->alpha_reference;
	if (apart < 0)
		apart = -apart;
	return apart <= 1 ? PORT_CLOSE_ALPHA : apart <= 4 ? PORT_CLOSE_ALPHA_FOUR : 0;
}

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)lrintf(port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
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
	nearest = floorf(exact + 0.5f);
	return nearest >= 1.0f ? nearest : 0.25f;
}

int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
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
		lods[stage] = port_stage_lod(rho, 0.5f * log2f(rho), numbers);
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
	float exponent, m, s, s2, p;
	memcpy(&bits, &x, sizeof(bits));
	exponent = (float)((int32_t)((bits >> 23) & 0xffu) - 127);
	mantissa_bits = (bits & 0x7fffffu) | 0x3f800000u;
	memcpy(&m, &mantissa_bits, sizeof(m));
	/* log2(m) for m in [1, 2): 2 / ln 2 times atanh(s), s = (m - 1) / (m +
	   1), whose series is s + s^3 / 3 + s^5 / 5 + ...; s is below 1/3, so
	   five terms leave less than 2e-6 */
	s = (m - 1.0f) / (m + 1.0f);
	s2 = s * s;
	p = PORT_LOG2_C9;
	p = p * s2 + PORT_LOG2_C7;
	p = p * s2 + PORT_LOG2_C5;
	p = p * s2 + PORT_LOG2_C3;
	p = p * s2 + 1.0f;
	return exponent + (s * p) * PORT_LOG2_SCALE;
}

void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	float q = (planes->q[0] + planes->q[1] * across) + planes->q[2] * down;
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
				port_lodc_value(planes->p[stage][c], across, down, q, planes->q[1], planes->q[2], value);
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
			float t = p / q;
			change[k][0] = (plane[1] - t * planes->q[1]) / q;
			change[k][1] = (plane[2] - t * planes->q[2]) / q;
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

/* a stencil operation: the game's two (function_15370: keep, 0x1e00, and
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
