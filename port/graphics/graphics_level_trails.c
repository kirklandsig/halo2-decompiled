/* port/graphics/graphics_level_trails.c: the trails that shots, grenades and sparks leave: the different ones a level
   can draw, and the device's states for each. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "graphics_level_internal.h"

/* What leaves a trail behind it, a rocket, a grenade, a spark of an
   explosion, has a definition of the trail among the level's tags. The
   game draws it with a program of its own code and the definition's blend,
   filter and bitmap (contrail_set_shader), so no material tells of it */
struct port_level_trail port_level_trails[PORT_LEVEL_TRAILS];
int port_level_trail_count;

void port_level_trail_keep(DWORD data)
{
	unsigned char const *t = port_level_at(data, 0xf0);
	struct port_level_trail one;
	int other;
	if (!t || port_level_word(t + 0x60) != 1 || port_level_word(t + 0x66) > 9)
		return;
	memset(&one, 0, sizeof(one));
	one.blend = (unsigned char)port_level_word(t + 0x66);
	one.twice = (t[0x64] & 2) != 0;
	one.clamped = t[0x6a] >> 1 & 3;
	one.nearest = t[0x6a] & 1;

	/* Try bitmap 0 and, if the set contains one, a bitmap with different
	   channel precision. Each can require a different shader shape. */
	for (other = 0; other < 2; other++)
	{
		DWORD const tag = port_level_dword(t + 0x34), index = other ? port_level_other(tag, 0) : 0;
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

/* a trail's pixel program: its colour and alpha, a bright core where it is drawn twice, and its fade along its length */
static void port_level_trail_program(struct port_level_trail const *one, D3DPIXELSHADERDEF *p)
{
	/* The bright core takes three colour stages. A plain trail takes one. */
	int const fade_stage = one->twice ? 3 : 1;
	memset(p, 0, sizeof(*p));
	p->PSTextureModes = 1;
	p->PSAlphaInputs[0] = 0x18202015;
	p->PSAlphaOutputs[0] = 0xc4;
	p->PSRGBInputs[0] = one->twice ? 0x08080000 : 0x08050000;
	p->PSRGBOutputs[0] = 0xc0;
	if (one->twice)
	{
		p->PSRGBInputs[1] = 0x0c0c0000;
		p->PSRGBOutputs[1] = 0xc0;
		p->PSRGBInputs[2] = 0x250c0508;
		p->PSRGBOutputs[2] = 0xc00;
	}

	/* The blend mode determines how vertex alpha fades the trail.
	   Mode 7 applies the fade to both alpha and colour. */
	switch (one->blend)
	{
	case 0: case 7:
		p->PSAlphaInputs[fade_stage] = 0x1c140000;
		p->PSAlphaOutputs[fade_stage] = 0xc00;
		if (!one->blend)
			break;
		/* fall through */
	case 3: case 4: case 6:
		p->PSRGBInputs[fade_stage] = 0x0c140000;
		p->PSRGBOutputs[fade_stage] = 0xc00;
		break;
	case 1: case 5:
		p->PSRGBInputs[fade_stage] = 0x0c142034;
		p->PSRGBOutputs[fade_stage] = 0xc00;
		break;
	case 2:
		p->PSRGBInputs[fade_stage] = 0x0c14a034;
		p->PSRGBOutputs[fade_stage] = 0xc00;
		break;
	default:
		break;
	}
	p->PSCombinerCount = (DWORD)fade_stage + 1;
	p->PSFinalCombinerInputsABCD = 0xc;
	p->PSFinalCombinerInputsEFG = 0x1c00;
}

/* the trail's bitmap alone on stage 0, and how it is filtered. A shape needs its header alone, no texels */
static void port_level_trail_texture(struct port_level_trail const *one, struct D3DBaseTexture *headers)
{
	struct D3DPixelContainer *header = (struct D3DPixelContainer *)&headers[0];
	DWORD *s = D3D__TextureState[0];
	int i;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		memset(&headers[i], 0, sizeof(headers[i]));
		port_graphics.textures[i] = NULL;
		D3D__TextureState[i][D3DTSS_ALPHAKILL] = 0;
	}
	header->Common = 0x40001;
	header->Data = 0x61000u;             /* (a place that is there: nothing of it is read) */
	header->Format = one->format;
	header->Size = one->size;
	port_graphics.textures[0] = &headers[0];
	s[D3DTSS_ADDRESSU] = one->clamped & 1 ? 3 : 1;
	s[D3DTSS_ADDRESSV] = one->clamped & 2 ? 3 : 1;
	s[D3DTSS_MAGFILTER] = s[D3DTSS_MINFILTER] = s[D3DTSS_MIPFILTER] = one->nearest ? 1 : 2;
	s[D3DTSS_MIPMAPLODBIAS] = 0;
	s[D3DTSS_MAXMIPLEVEL] = 0;
	s[D3DTSS_MAXANISOTROPY] = 0;
	s[D3DTSS_COLORSIGN] = 0;
}

/* the device's states as contrail_set_shader sets them */
void port_level_trail_states(struct port_level_trail const *one, struct D3DBaseTexture *headers)
{
	/* Source factor, destination factor and operation for the first ten
	   modes of render_state_set_blend_mode. */
	static DWORD const blends[10][3] = {
		{0x302, 0x303, 0x8006}, {0x306, 0, 0x8006}, {0x306, 0x300, 0x8006},
		{1, 1, 0x8006}, {1, 1, 0x800b}, {1, 1, 0x8007}, {1, 1, 0x8008},
		{1, 0x303, 0x8006}, {0x8001, 0x8002, 0x8006}, {0x8002, 0x8001, 0x8006}};
	D3D__RenderState[D3DRS_ZENABLE] = 2;
	D3D__RenderState[D3DRS_ZFUNC] = 0x203;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 1;
	D3D__RenderState[D3DRS_SRCBLEND] = blends[one->blend][0];
	D3D__RenderState[D3DRS_DESTBLEND] = blends[one->blend][1];
	D3D__RenderState[D3DRS_BLENDOP] = blends[one->blend][2];
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x10101u;
	D3D__RenderState[D3DRS_FOGENABLE] = 0;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	port_level_trail_program(one, &port_graphics.pixel_shader_program);
	port_graphics.has_pixel_shader_program = 1;
	port_level_trail_texture(one, headers);
}
