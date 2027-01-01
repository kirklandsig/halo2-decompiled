/* port/graphics/graphics_level_trails.c: the trails that shots, grenades and sparks leave: the different ones a level
   can draw, and the device's states for each. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "graphics_level_internal.h"
#include "graphics_plan.h"

/* What leaves a trail behind it, a rocket, a grenade, a spark of an
   explosion, has a definition of the trail among the level's tags. The
   game draws it with a program of its own code and the definition's blend,
   filter and bitmap (contrail_set_shader), so no material tells of it */
struct port_level_trail port_level_trails[PORT_LEVEL_TRAILS];
int port_level_trail_count;

/* The first five values are byte offsets in s_contrail_definition,
   including its embedded shader. TRAIL_BYTES is the size of the record.
   TRAIL_TEXTURED is the shader mode that this file handles.
   TRAIL_BRIGHT_CORE is a bit of the combiner flags. In the sampler flags
   bit 0 selects the nearest texel, and bits 1 and 2 clamp u and v. */
enum
{
	TRAIL_BITMAP = 0x34,
	TRAIL_SHADER_MODE = 0x60,
	TRAIL_COMBINER_FLAGS = 0x64,
	TRAIL_BLEND_MODE = 0x66,
	TRAIL_SAMPLER_FLAGS = 0x6a,
	TRAIL_BYTES = 0xf0,
	TRAIL_TEXTURED = 1,
	TRAIL_BRIGHT_CORE = 2
};

/* Source factor, destination factor and operation in render_state_set_blend_mode order. */
enum
{
	TRAIL_ALPHA, TRAIL_MULTIPLY, TRAIL_DOUBLE_MULTIPLY, TRAIL_ADD, TRAIL_SUBTRACT,
	TRAIL_MINIMUM, TRAIL_MAXIMUM, TRAIL_PREMULTIPLIED, TRAIL_CONSTANT, TRAIL_INVERSE_CONSTANT
};
static DWORD const port_trail_blends[][3] = {
	[TRAIL_ALPHA] = {D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD},
	[TRAIL_MULTIPLY] = {PORT_BLEND_DEST_COLOR, PORT_BLEND_ZERO, D3DBLENDOP_ADD},
	[TRAIL_DOUBLE_MULTIPLY] = {PORT_BLEND_DEST_COLOR, PORT_BLEND_SRC_COLOR, D3DBLENDOP_ADD},
	[TRAIL_ADD] = {D3DBLEND_ONE, D3DBLEND_ONE, D3DBLENDOP_ADD},
	[TRAIL_SUBTRACT] = {D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_REVERSE_SUBTRACT},
	[TRAIL_MINIMUM] = {D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MIN},
	[TRAIL_MAXIMUM] = {D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MAX},
	[TRAIL_PREMULTIPLIED] = {D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD},
	[TRAIL_CONSTANT] = {D3DBLEND_CONSTANTCOLOR, PORT_BLEND_INV_CONSTANT_COLOR, D3DBLENDOP_ADD},
	[TRAIL_INVERSE_CONSTANT] = {PORT_BLEND_INV_CONSTANT_COLOR, D3DBLEND_CONSTANTCOLOR, D3DBLENDOP_ADD}
};

/* Keep distinct shapes for textured trails drawn by contrail_set_shader.
   Keep at most PORT_LEVEL_TRAILS shapes across all trail tags. */
void port_level_trail_keep(DWORD data)
{
	unsigned char const *t = port_level_at(data, TRAIL_BYTES);
	struct port_level_trail one;
	unsigned blend;
	int other;
	if (!t || port_word16(t + TRAIL_SHADER_MODE) != TRAIL_TEXTURED)
		return;
	blend = port_word16(t + TRAIL_BLEND_MODE);
	if (blend >= sizeof(port_trail_blends) / sizeof(port_trail_blends[0]))
		return;
	memset(&one, 0, sizeof(one));
	one.blend = (unsigned char)blend;
	one.bright_core = (t[TRAIL_COMBINER_FLAGS] & TRAIL_BRIGHT_CORE) != 0;
	one.clamped = t[TRAIL_SAMPLER_FLAGS] >> 1 & 3;
	one.nearest = t[TRAIL_SAMPLER_FLAGS] & 1;

	/* Try bitmap 0 and, if the first 256 bitmaps contain one, a bitmap with different
	   channel precision. Each can require a different shader shape. */
	for (other = 0; other < 2; other++)
	{
		DWORD const tag = port_level_dword(t + TRAIL_BITMAP), index = other ? port_level_other(tag, 0) : 0;
		int i;
		if (index == PORT_LEVEL_NONE || !port_level_bitmap(tag, index, &one.format, &one.size))
			continue;
		for (i = 0; i < port_level_trail_count && memcmp(&port_level_trails[i], &one, sizeof(one)); i++)
		{
		}
		if (i == port_level_trail_count && i < PORT_LEVEL_TRAILS)
			port_level_trails[port_level_trail_count++] = one;
	}
}

/* Each input word supplies A, B, C and D for A*B + C*D. The bright core
   adds the fourth power of the bitmap weighted by the inverse tint. */
enum
{
	TRAIL_BITMAP_AND_TINT_ALPHA = 0x18202015,
	TRAIL_BITMAP_TIMES_TINT = 0x08050000,
	TRAIL_SQUARE_BITMAP = 0x08080000,
	TRAIL_SQUARE_RESULT = 0x0c0c0000,
	TRAIL_TINT_WITH_CORE = 0x250c0508,
	TRAIL_FADE_ALPHA = 0x1c140000,
	TRAIL_FADE_TO_BLACK = 0x0c140000,
	TRAIL_FADE_TO_WHITE = 0x0c142034,
	TRAIL_FADE_TO_HALF = 0x0c14a034
};

/* The low three nibbles select destinations for CD, AB and their sum, low to high. */
enum
{
	TRAIL_AB_TO_R0 = PORT_REG_R0 << 4,
	TRAIL_AB_TO_R0_CD_TO_V0 = TRAIL_AB_TO_R0 | PORT_REG_V0,
	TRAIL_SUM_TO_R0 = PORT_REG_R0 << 8
};

/* The final combiner takes both color and alpha from R0, through inputs D and G. */
enum { TRAIL_FINAL_ALPHA_R0 = (PORT_INPUT_ALPHA | PORT_REG_R0) << PORT_FINAL_G_SHIFT };

/* Build the trail's color and alpha stages. The blend mode determines
   whether vertex alpha fades color, alpha, both or neither. */
static void port_level_trail_program(struct port_level_trail const *one, D3DPIXELSHADERDEF *p)
{
	/* Before the fade, a bright core takes three color stages and a plain trail one. */
	int const fade_stage = one->bright_core ? 3 : 1;
	memset(p, 0, sizeof(*p));
	p->PSTextureModes = PORT_MODE_FLAT;
	p->PSAlphaInputs[0] = TRAIL_BITMAP_AND_TINT_ALPHA;
	p->PSAlphaOutputs[0] = TRAIL_AB_TO_R0_CD_TO_V0;
	p->PSRGBInputs[0] = one->bright_core ? TRAIL_SQUARE_BITMAP : TRAIL_BITMAP_TIMES_TINT;
	p->PSRGBOutputs[0] = TRAIL_AB_TO_R0;
	if (one->bright_core)
	{
		p->PSRGBInputs[1] = TRAIL_SQUARE_RESULT;
		p->PSRGBOutputs[1] = TRAIL_AB_TO_R0;
		p->PSRGBInputs[2] = TRAIL_TINT_WITH_CORE;
		p->PSRGBOutputs[2] = TRAIL_SUM_TO_R0;
	}

	/* The blend mode determines how vertex alpha fades the trail.
	   Premultiplied alpha applies the fade to both alpha and color. */
	switch (one->blend)
	{
	case TRAIL_ALPHA: case TRAIL_PREMULTIPLIED:
		p->PSAlphaInputs[fade_stage] = TRAIL_FADE_ALPHA;
		p->PSAlphaOutputs[fade_stage] = TRAIL_SUM_TO_R0;
		if (one->blend == TRAIL_ALPHA)
			break;
		/* fall through */
	case TRAIL_ADD: case TRAIL_SUBTRACT: case TRAIL_MAXIMUM:
		p->PSRGBInputs[fade_stage] = TRAIL_FADE_TO_BLACK;
		p->PSRGBOutputs[fade_stage] = TRAIL_SUM_TO_R0;
		break;
	case TRAIL_MULTIPLY: case TRAIL_MINIMUM:
		p->PSRGBInputs[fade_stage] = TRAIL_FADE_TO_WHITE;
		p->PSRGBOutputs[fade_stage] = TRAIL_SUM_TO_R0;
		break;
	case TRAIL_DOUBLE_MULTIPLY:
		p->PSRGBInputs[fade_stage] = TRAIL_FADE_TO_HALF;
		p->PSRGBOutputs[fade_stage] = TRAIL_SUM_TO_R0;
		break;
	default:
		break;
	}
	p->PSCombinerCount = (DWORD)fade_stage + 1;
	p->PSFinalCombinerInputsABCD = PORT_REG_R0;
	p->PSFinalCombinerInputsEFG = TRAIL_FINAL_ALPHA_R0;
}

/* the trail's bitmap alone on stage 0, and how it is filtered. A shape needs its header alone, no texels */
static void port_level_trail_texture(struct port_level_trail const *one, struct D3DBaseTexture *headers)
{
	DWORD *s = D3D__TextureState[0];
	int i;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		port_level_bind_texture(headers, i, i == 0 ? one->format : 0, one->size);
		D3D__TextureState[i][D3DTSS_ALPHAKILL] = 0;
	}
	s[D3DTSS_ADDRESSU] = one->clamped & 1 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
	s[D3DTSS_ADDRESSV] = one->clamped & 2 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
	s[D3DTSS_MAGFILTER] = s[D3DTSS_MINFILTER] = s[D3DTSS_MIPFILTER] = one->nearest ? D3DTEXF_POINT : D3DTEXF_LINEAR;
	s[D3DTSS_MIPMAPLODBIAS] = 0;
	s[D3DTSS_MAXMIPLEVEL] = 0;
	s[D3DTSS_MAXANISOTROPY] = 0;
	s[D3DTSS_COLORSIGN] = 0;
}

/* Representative pixel states for a trail drawn with contrail_set_shader. */
void port_level_trail_states(struct port_level_trail const *one, struct D3DBaseTexture *headers)
{
	DWORD const *blend = port_trail_blends[one->blend];
	D3D__RenderState[D3DRS_ZENABLE] = D3DZB_USEW;
	D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 1;
	D3D__RenderState[D3DRS_SRCBLEND] = blend[0];
	D3D__RenderState[D3DRS_DESTBLEND] = blend[1];
	D3D__RenderState[D3DRS_BLENDOP] = blend[2];
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = PORT_WRITE_RGB;
	D3D__RenderState[D3DRS_FOGENABLE] = 0;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	port_level_trail_program(one, &port_graphics.pixel_shader_program);
	port_graphics.has_pixel_shader_program = 1;
	port_level_trail_texture(one, headers);
}
