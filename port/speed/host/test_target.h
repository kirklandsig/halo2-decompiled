/* port/speed/host/test_target.h: a target and a depth buffer in a host test's
   own memory, and the states that several tests draw with. */

#ifndef PORT_SPEED_TEST_TARGET_H
#define PORT_SPEED_TEST_TARGET_H

#include <string.h>

#include "../../graphics/graphics.h"
#include "../../graphics/graphics_plan.h"

/* The console's values for device states, shared by the draw tests. TEST_DEPTH_Z tests z after projection, where
   D3DZB_USEW tests w. */
enum { TEST_DEPTH_OFF = 0, TEST_DEPTH_Z = 1 };
enum { TEST_LINEAR_ARGB8888 = 0x12 };
enum { TEST_CMP_NEVER = 0x200, TEST_CMP_LESS = 0x201 };
enum { TEST_STENCIL_ZERO = 0 };
enum { TEST_ADDRESS_MIRROR = 2 };

/* In PSCombinerCount: each stage of the color program has a first and a second constant of its own. The low byte gives
   the number of stages */
enum { TEST_SEPARATE_CONSTANTS = 0x1000 | 0x10000 };

/* With A, B and C zero, input D (the low byte of ABCD) gives the final color.
   V0 is the first vertex color and R0 holds a result of the color program.
   Input G in EFG gives the final alpha. Bit 0x10 selects the register's alpha
   channel. Inverting the zero register's alpha gives 1. */
enum
{
	TEST_FINAL_COLOR_V0 = PORT_REG_V0,
	TEST_FINAL_COLOR_R0 = PORT_REG_R0,
	TEST_FINAL_ALPHA_V0 = (PORT_REG_V0 | PORT_INPUT_ALPHA) << PORT_FINAL_G_SHIFT,
	TEST_FINAL_ALPHA_R0 = (PORT_REG_R0 | PORT_INPUT_ALPHA) << PORT_FINAL_G_SHIFT,
	TEST_FINAL_ALPHA_1 = (PORT_REG_ZERO | PORT_INPUT_ALPHA | PORT_INPUT_INVERT) << PORT_FINAL_G_SHIFT
};

/* Has a draw add the color of its program to the picture, as a light does: every pixel's color is register R0's and its
   alpha is 1. */
static inline __attribute__((always_inline)) void test_add_light(struct port_pixel_state *p)
{
	p->definition.PSFinalCombinerInputsABCD = TEST_FINAL_COLOR_R0;
	p->definition.PSFinalCombinerInputsEFG = TEST_FINAL_ALPHA_1;
	p->alpha_test = 0;
	p->blend = 1;
	p->source_factor = p->destination_factor = D3DBLEND_ONE;
	p->operation = D3DBLENDOP_ADD;
}

/* WORDS as a target of 32-bit colours in rows */
static struct port_target test_target_of(DWORD *words, unsigned width, unsigned height)
{
	struct port_target target;
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)words;
	target.width = width;
	target.height = height;
	target.pitch = width * 4;
	target.format = TEST_LINEAR_ARGB8888;
	return target;
}

/* WORDS as the depth buffer of a draw */
static void test_depth_in(struct port_pixel_state *p, DWORD *words, unsigned width, unsigned height)
{
	p->depth_bits = (BYTE *)words;
	p->depth_pitch = width * 4;
	p->depth_width = width;
	p->depth_height = height;
}

/* Lays out the sampler's levels consecutively and returns their total size
   in bytes. Set the dimensions, bytes per texel and level count first.
   For compressed blocks set bytes per texel to zero. UNIT is the size in
   bytes of one texel or one compressed block. The sampler's own pitch,
   slice and size describe the first level. */
static DWORD test_levels_in_memory(struct port_sampler *s, unsigned unit)
{
	DWORD width = s->width, height = s->height, depth = s->depth, offset = 0;
	unsigned level;
	for (level = 0; level < s->mip_levels; level++)
	{
		struct port_sampler_level *m = &s->mips[level];
		m->offset = offset;
		m->width = width;
		m->height = height;
		m->depth = depth;
		m->pitch = (s->bytes ? width : (width + 3) / 4) * unit;
		m->slice = m->pitch * (s->bytes ? height : (height + 3) / 4);
		m->size = m->slice * depth;
		offset += m->size;
		width = width > 1 ? width / 2 : 1;
		height = height > 1 ? height / 2 : 1;
		depth = depth > 1 ? depth / 2 : 1;
	}
	s->levels = s->mip_levels;
	s->pitch = s->mips[0].pitch;
	s->slice = s->mips[0].slice;
	s->size = s->mips[0].size;
	return offset;
}

/* Sets the test's near plane to 10 and its far plane to 16777215.
   The pixel test moves the near plane closer by 1/1024 of its distance.
   This allows for rounding when a pixel's W is calculated at the edge
   of a triangle clipped to the near plane, as in graphics_pixel.c. */
static void test_near_and_far(struct port_pixel_state *p)
{
	p->depth_near = 10.0f;
	p->depth_near_test = p->depth_near - p->depth_near / 1024.0f;
	p->depth_far = 16777215.0f;
}

/* the source weighed by its alpha, the target by the rest */
static void test_blend_by_alpha(struct port_pixel_state *p)
{
	p->blend = 1;
	p->source_factor = D3DBLEND_SRCALPHA;
	p->destination_factor = D3DBLEND_INVSRCALPHA;
	p->operation = D3DBLENDOP_ADD;
}

/* a number that changes evenly over the target: what it is at the first
   corner, and what a pixel across and a pixel down add */
struct test_plane
{
	double at, across, down;
};

static double test_plane_at(struct test_plane const *p, double x, double y)
{
	return p->at + p->across * x + p->down * y;
}

/* Make two triangles that cover the whole target. Clear both triangles
   first, then set the corner positions and give every corner a W and
   a fog factor of 1. */
static void test_whole_target(struct port_triangle t[2], unsigned width, unsigned height)
{
	static unsigned char const right[6] = { 0, 1, 1, 0, 1, 0 }, low[6] = { 0, 0, 1, 0, 1, 1 };
	unsigned k;
	memset(t, 0, 2 * sizeof(*t));
	for (k = 0; k < 6; k++)
	{
		t[k / 3].x[k % 3] = right[k] ? (float)width : 0.0f;
		t[k / 3].y[k % 3] = low[k] ? (float)height : 0.0f;
		t[k / 3].w[k % 3] = t[k / 3].fog[k % 3] = 1.0f;
	}
}

/* a program whose last step gives the first colour and its alpha */
static inline __attribute__((always_inline)) void test_first_colour_alone(struct port_pixel_state *p)
{
	p->on = p->program = 1;
	p->definition.PSCombinerCount = 1;
	p->definition.PSFinalCombinerInputsABCD = TEST_FINAL_COLOR_V0;
	p->definition.PSFinalCombinerInputsEFG = TEST_FINAL_ALPHA_V0;
}

#endif
