/* A solid interface rectangle uses four corners of one color and a bitmap from the globals tag.
   These records describe the tag data and the drawing request passed to interface_quad_draw. */

#ifndef INTERFACE_RECTANGLE_H
#define INTERFACE_RECTANGLE_H

#include "bitmap_sequences.h"
#include "layout_checks.h"
#include "base_definitions.h"

/* Each corner pairs a screen position with texture coordinates and a packed ARGB color. */
struct s_interface_quad_vertex
{
	point2f position;
	point2f texture;
	dword color;
};
CHECK_SIZE(s_interface_quad_vertex, 0x14);

/* The block at offset 0x108 of g_globals_tag must have a first entry to supply the fill bitmap tag. */
struct s_interface_rectangle_globals_entry
{
	byte unknown00[0x60];
	dword bitmap_group_tag;
	long bitmap_tag_index;
};
CHECK_OFFSET(s_interface_rectangle_globals_entry, bitmap_tag_index, 0x64);

struct s_interface_rectangle_globals
{
	byte unknown000[0x108];
	long entry_count;
	s_interface_rectangle_globals_entry *entries;
};
CHECK_OFFSET(s_interface_rectangle_globals, entry_count, 0x108);
CHECK_OFFSET(s_interface_rectangle_globals, entries, 0x10c);

struct s_quad_color
{
	color3f const *color;
	void const *shadow;
};
CHECK_SIZE(s_quad_color, 0x8);
CHECK_OFFSET(s_quad_color, color, 0x0);
CHECK_OFFSET(s_quad_color, shadow, 0x4);

struct s_quad_blend_constants
{
	dword colors[4];
	byte alternate_input;
	byte unknown11[3];
	dword blend_color;
	real alpha_scale;
};
CHECK_SIZE(s_quad_blend_constants, 0x1c);
CHECK_OFFSET(s_quad_blend_constants, colors, 0x0);
CHECK_OFFSET(s_quad_blend_constants, alternate_input, 0x10);
CHECK_OFFSET(s_quad_blend_constants, blend_color, 0x14);
CHECK_OFFSET(s_quad_blend_constants, alpha_scale, 0x18);

/* How the color so far and the next bitmap of a quad are joined. The names follow from the pixel shaders in
   interface_quad_draw (src/render_device.cpp). */
enum e_interface_quad_combine
{
	_interface_quad_combine_add = 0,
	_interface_quad_combine_multiply = 1,
	_interface_quad_combine_subtract = 2,
	_interface_quad_combine_multiply_and_double = 3,
	_interface_quad_combine_dot_product = 4,
	_interface_quad_combine_difference = 5,  /* second stage only: works on the difference of the bitmaps */
};

/* A 0x98-byte request supplies scales, shader constants and a blend mode for up to three
   texture stages. Each stage takes one bitmap. All stages share the choice of point sampling
   or linear filtering. */
struct s_interface_quad_request
{
	union
	{
		dword flags;
		long signed_flags;
		s_quad_blend_constants const *blend_constants;
	};
	real *offset;
	byte stage_flags[3];
	byte unknown0b[0x1];
	s_bitmap_element *bitmaps[3];
	byte wrap[3];
	byte unknown1b[0x1];
	real *coordinates[3];
	real shader_scale_x;
	real shader_scale_y;
	real extra_constants[4];
	real transform_scale_x;
	real transform_scale_y;
	real vertex_constants[4];
	s_quad_color colors[3];
	color4f constant_color;
	byte alternate_input;
	byte unknown81[0x3];
	real *alphas[3];
	short second_stage_mode;  /* e_interface_quad_combine */
	short third_stage_mode;
	union
	{
		short blend_mode;
		word unsigned_blend_mode;
	};
	union
	{
		bool point_sampled;
		byte point_sampling;
	};
	byte preserve;
};
CHECK_SIZE(s_interface_quad_request, 0x98);
CHECK_OFFSET(s_interface_quad_request, flags, 0x0);
CHECK_OFFSET(s_interface_quad_request, signed_flags, 0x0);
CHECK_OFFSET(s_interface_quad_request, blend_constants, 0);
CHECK_OFFSET(s_interface_quad_request, alternate_input, 0x80);
CHECK_OFFSET(s_interface_quad_request, second_stage_mode, 0x90);
CHECK_OFFSET(s_interface_quad_request, third_stage_mode, 0x92);
CHECK_OFFSET(s_interface_quad_request, offset, 0x4);
CHECK_OFFSET(s_interface_quad_request, stage_flags, 0x8);
CHECK_OFFSET(s_interface_quad_request, bitmaps, 0xc);
CHECK_OFFSET(s_interface_quad_request, wrap, 0x18);
CHECK_OFFSET(s_interface_quad_request, coordinates, 0x1c);
CHECK_OFFSET(s_interface_quad_request, shader_scale_x, 0x28);
CHECK_OFFSET(s_interface_quad_request, shader_scale_y, 0x2c);
CHECK_OFFSET(s_interface_quad_request, extra_constants, 0x30);
CHECK_OFFSET(s_interface_quad_request, transform_scale_x, 0x40);
CHECK_OFFSET(s_interface_quad_request, transform_scale_y, 0x44);
CHECK_OFFSET(s_interface_quad_request, vertex_constants, 0x48);
CHECK_OFFSET(s_interface_quad_request, colors, 0x58);
CHECK_OFFSET(s_interface_quad_request, constant_color, 0x70);
CHECK_OFFSET(s_interface_quad_request, alphas, 0x84);
CHECK_OFFSET(s_interface_quad_request, blend_mode, 0x94);
CHECK_OFFSET(s_interface_quad_request, unsigned_blend_mode, 0x94);
CHECK_OFFSET(s_interface_quad_request, point_sampled, 0x96);
CHECK_OFFSET(s_interface_quad_request, point_sampling, 0x96);
CHECK_OFFSET(s_interface_quad_request, preserve, 0x97);

struct short_rectangle2d;

#define k_black_color 0xff000000

/* All four corners use the same packed ARGB color and sample the top left of the second bitmap in the fill
   tag. Without a loaded scenario the game skips the draw. */
void __fastcall interface_rectangle_fill(short_rectangle2d const *bounds, dword color);

#endif
