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

   The meaning of the format codes (which channels a texel holds), the
   pixel program's words (inputs, mappings, outputs, the final combiner)
   and the register combiners' arithmetic follow the public, open-source
   descriptions of the graphics unit and the public register combiner
   specification, said here in the port's own words; every value above
   agrees with them. */

#define _GNU_SOURCE
#include <math.h>
#include <string.h>

#include "graphics.h"

struct port_pixel_counts port_pixel_counts;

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
	case 0x0c: return PORT_TEXEL_DXT1;
	case 0x0e: return PORT_TEXEL_DXT3;
	case 0x0f: return PORT_TEXEL_DXT5;
	}
	return PORT_TEXEL_NONE;
}

/* the offset of a texel in a swizzled level (function_358d0's order) */
static DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height)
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

/* one texel, at whole texel x and y (already inside the level) */
static void port_texel(struct port_sampler const *s, DWORD x, DWORD y, float out[4])
{
	BYTE const *p;
	DWORD offset;
	unsigned v;
	if (s->kind >= PORT_TEXEL_DXT1)
	{
		port_block_texel(s, x, y, out);
		return;
	}
	offset = s->swizzled ? port_swizzle(x, y, s->width, s->height) * s->bytes : y * s->pitch + x * s->bytes;
	p = s->bits + offset;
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

/* the sampler of a stage: the texture set on it, its level 0, the
   stage's address modes and filters */
static void port_sampler_setup(DWORD stage, struct port_sampler *s)
{
	struct D3DPixelContainer const *texture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
	struct port_level level;
	DWORD format;
	memset(s, 0, sizeof(*s));
	if (!texture || !texture->Data)
		return;
	format = (texture->Format >> 8) & 0xff;
	s->kind = port_texel_kind(format);
	if (s->kind == PORT_TEXEL_NONE)
	{
		port_pixel_counts.formats_unknown++;
		port_graphics_note("graphics: a texture format the pixel stage does not read yet: counted, read as 0");
		return;
	}
	if ((texture->Format & PORT_FORMAT_CUBEMAP) || ((texture->Format >> 4) & 0xf) == 3)
	{
		port_pixel_counts.textures_unknown++;
		port_graphics_note("graphics: a cube or volume texture: not read yet, counted");
		return;
	}
	if (!port_container_level(texture, 0, 0, &level) || !level.width || !level.height)
		return;
	/* the data word is a physical address: the device's own memory or
	   the game's (0x61000 up, function_12b400), both read at | 0x80000000 */
	if (texture->Data < 0x61000u || texture->Data + level.offset + level.size > PORT_VIDEO_PHYSICAL_END)
		return;
	s->bits = (BYTE const *)port_video_pointer(texture->Data + level.offset);
	s->format = format;
	s->width = level.width;
	s->height = level.height;
	s->pitch = level.pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->linear = port_format_linear(format);
	s->swizzled = !s->linear && s->kind < PORT_TEXEL_DXT1;
	s->address_u = D3D__TextureState[stage][D3DTSS_ADDRESSU];
	s->address_v = D3D__TextureState[stage][D3DTSS_ADDRESSV];
	s->mag_filter = D3D__TextureState[stage][D3DTSS_MAGFILTER];
	s->min_filter = D3D__TextureState[stage][D3DTSS_MINFILTER];
	s->border = D3D__TextureState[stage][D3DTSS_BORDERCOLOR];
	if (s->kind == PORT_TEXEL_P8)
	{
		struct D3DPalette const *palette = port_graphics.palettes[stage];
		if (palette && palette->Data >= 0x61000u && palette->Data + 1024 <= PORT_VIDEO_PHYSICAL_END)
			s->palette = (DWORD const *)port_video_pointer(palette->Data);
	}
	s->on = 1;
}

/* ---- the draw's state ---- */

int port_pixel_begin(struct port_pixel_state *state)
{
	DWORD stage;
	memset(state, 0, sizeof(*state));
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
			state->texture_modes[stage] = mode;
			if (mode == 1)
				port_sampler_setup(stage, &state->samplers[stage]);
			else if (mode != 0 && mode != 4)
			{
				port_pixel_counts.texture_modes_unknown++;
				port_graphics_note("graphics: a pixel program's texture mode the pixel stage does not run yet: "
					"counted, read as 0");
			}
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
	   depth above the stencil byte); the stencil test is counted, not
	   run */
	if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2)
	{
		struct port_target depth;
		if (port_graphics.depth_target &&
			port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth))
		{
			state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
			state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
			state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
			state->depth_bits = depth.bits;
			state->depth_physical = depth.physical;
			state->depth_pitch = depth.pitch;
			state->depth_width = depth.width;
			state->depth_height = depth.height;
			state->depth_near = 0.0f;
			state->depth_far = 16777215.0f;
			if (port_graphics.device)
			{
				float near_plane, far_plane;
				memcpy(&near_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_NEAR, sizeof(float));
				memcpy(&far_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_FAR, sizeof(float));
				if (far_plane > near_plane && near_plane >= 0.0f)
				{
					state->depth_near = near_plane;
					state->depth_far = far_plane;
				}
			}
		}
	}
	if (D3D__RenderState[D3DRS_STENCILENABLE])
	{
		port_pixel_counts.stencil_unrun++;
		port_graphics_note("graphics: the stencil test is not run yet: counted, its pixels drawn");
	}
	state->on = state->program || state->blend || state->alpha_test || state->depth;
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

int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float out[4])
{
	float registers[16][4];
	DWORD stage;
	int c;
	if (!state->program)
	{
		/* no program: the vertex colour, as before the pixel stage */
		memcpy(out, diffuse, 4 * sizeof(float));
		return 1;
	}
	memset(registers, 0, sizeof(registers));
	for (c = 0; c < 4; c++)
	{
		registers[PORT_REG_V0][c] = port_clamp(diffuse[c], 0.0f, 1.0f);
		registers[PORT_REG_V1][c] = port_clamp(specular[c], 0.0f, 1.0f);
	}
	/* the fog register: the fog colour, a factor of 1 (fog is not run yet) */
	port_word_color(D3D__RenderState[D3DRS_FOGCOLOR] | 0xff000000u, registers[PORT_REG_FOG]);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float *t = registers[PORT_REG_T0 + stage];
		struct port_sampler const *s = &state->samplers[stage];
		switch (state->texture_modes[stage])
		{
		case 1:
			if (s->on)
			{
				/* a 2D texture: the coordinates over q, in texels for a
				   linear texture and in fractions of the size otherwise */
				float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
				float u = texture[stage][0] / q, v = texture[stage][1] / q;
				int linear;
				if (!s->linear)
				{
					u *= (float)s->width;
					v *= (float)s->height;
				}
				linear = (state->magnified[stage] ? s->mag_filter : s->min_filter) == D3DTEXF_LINEAR;
				port_sample(s, u, v, linear, t);
			}
			break;
		case 4:
			/* the coordinates themselves, as a colour */
			for (c = 0; c < 4; c++)
				t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
			break;
		default:
			break;
		}
	}
	/* R0 starts with stage 0's alpha */
	registers[PORT_REG_R0][3] = registers[PORT_REG_T0][3];
	port_combine(state, registers, out);
	port_pixel_counts.shaded++;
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

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)lrintf(port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			port_pixel_counts.alpha_tested_out++;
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
		port_pixel_counts.blended++;
	}
	return 1;
}

/* the texture coordinate change across one pixel decides magnified (at
   most one texel a pixel: the magnifying filter) or not */
void port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4])
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &state->samplers[stage];
		float sx = s->linear ? 1.0f : (float)s->width, sy = s->linear ? 1.0f : (float)s->height;
		float ux = dtdx[stage][0] * sx, vx = dtdx[stage][1] * sy, uy = dtdy[stage][0] * sx, vy = dtdy[stage][1] * sy;
		float rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		state->magnified[stage] = rho <= 1.0f;
	}
}

/* the depth test: the compare functions the alpha test has, the pixel's
   depth against the 24 bits above the stencil byte */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word)
{
	return port_compare(state->depth_function, depth, word >> 8);
}
