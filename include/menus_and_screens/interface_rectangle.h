/* Defines the request, vertices and blend colors for drawing a quad on the screen with up to three bitmaps.
   interface_quad_draw and interface_quad_set_material in src/rendering/render_device.cpp take the request.
   interface_rectangle_fill, at the end, uses it to draw solid rectangles such as split-screen dividers,
   cutscene bars and window backgrounds. */

#ifndef INTERFACE_RECTANGLE_H
#define INTERFACE_RECTANGLE_H

#include "bitmap_sequences.h"
#include "layout_checks.h"
#include "base_definitions.h"

/* How the color so far and the next bitmap of a quad are joined. The names follow from the pixel shaders in
   interface_quad_draw (src/rendering/render_device.cpp). */
enum e_interface_quad_combine
{
	_interface_quad_combine_add = 0,
	_interface_quad_combine_multiply = 1,
	_interface_quad_combine_subtract = 2,
	_interface_quad_combine_multiply_and_double = 3,
	_interface_quad_combine_dot_product = 4,
	_interface_quad_combine_difference = 5,  /* second stage only: works on the difference of the bitmaps */
};

#define k_black_color 0xff000000 /* opaque, as packed ARGB */

enum
{
	k_interface_quad_stage_count = 3,
	k_quad_blend_color_count = 4,
	k_quad_constant_count = 4
};

struct short_rectangle2d;

/* Each corner pairs a screen position with texture coordinates and a packed ARGB color. */
struct s_interface_quad_vertex
{
	union
	{
		point2f position;
		struct { real x, y; };
	};
	union
	{
		point2f texture;
		struct { real u, v; };
	};
	dword color;
};
CHECK_SIZE(s_interface_quad_vertex, 0x14);

/* The tint of one stage. A null color gives white. Text drawing fills in shadow, but neither
   interface_quad_draw nor interface_quad_set_material reads it. */
struct s_quad_color
{
	color3f const *color;
	void const *shadow;
};
CHECK_SIZE(s_quad_color, 0x8);
CHECK_OFFSET(s_quad_color, color, 0x0);
CHECK_OFFSET(s_quad_color, shadow, 0x4);

/* Optional shader colors that override the blend mode in the drawing request.
   The channels of the first bitmap choose between the four colors, as for a bar that fills up.
   The third step of this shader adds a share of the fourth color, or subtracts it if subtracts_fourth_color
   is set. */
struct s_quad_blend_constants
{
	dword colors[k_quad_blend_color_count];
	byte subtracts_fourth_color;
	byte unknown11[3];
	dword blend_color;
	real alpha_scale; /* The first shader step gives the second color the alpha 1 / max(1, 8 * alpha_scale). */
};
CHECK_SIZE(s_quad_blend_constants, 0x1c);
CHECK_OFFSET(s_quad_blend_constants, colors, 0x0);
CHECK_OFFSET(s_quad_blend_constants, subtracts_fourth_color, 0x10);
CHECK_OFFSET(s_quad_blend_constants, blend_color, 0x14);
CHECK_OFFSET(s_quad_blend_constants, alpha_scale, 0x18);

/* interface_quad_draw takes this request and four vertices. interface_quad_set_material takes just the request.
   A stage is one of the three bitmaps with its settings. All stages share the same filter.
   The first word is zero or, for interface_quad_draw, the address of the blend constants.
   Bitmap binding stops at the first null pointer.
   transform_scale_x and transform_scale_y scale the texture coordinates. Text gives these in pixels
   and sets the scales to 1 / width and 1 / height unless its bitmap is linear.
   The vertex shader also receives coordinates, the two shader scales, extra_constants and vertex_constants.
   Every caller sets the shader scales to 1 and leaves the other three zero, so nothing in src/ shows what the
   shader does with them. */
struct s_interface_quad_request
{
	union
	{
		dword flags;
		long signed_flags;
		s_quad_blend_constants const *blend_constants;
	};
	real *offset; /* Optional x and y offsets in pixels. */
	/* Each flag gives its stage a pair of weights for the vertex shader, (1, 0) if set or (0, 1) if clear.
	   No caller sets one. */
	byte stage_flags[k_interface_quad_stage_count];
	byte unknown0b[0x1];
	s_bitmap_element *bitmaps[k_interface_quad_stage_count];
	byte wrap[k_interface_quad_stage_count]; /* Zero clamps both texture axes. */
	byte unknown1b[0x1];
	real *coordinates[k_interface_quad_stage_count]; /* Optional pair per stage, both zero if absent. No caller gives one. */
	real shader_scale_x;
	real shader_scale_y;
	real extra_constants[k_quad_constant_count]; /* Zero from every caller. */
	real transform_scale_x;
	real transform_scale_y;
	real vertex_constants[k_quad_constant_count]; /* Zero from every caller. */
	s_quad_color colors[k_interface_quad_stage_count];
	/* In difference mode, scales the resulting RGB before the third bitmap is added. */
	color4f constant_color;
	/* In difference mode with third-stage addition, this flag lets the vertex color scale the third bitmap's
	   tinted RGB. If clear, that RGB is added at full strength. The shader reads the flag even when a missing
	   second bitmap prevents the third from being bound. */
	byte vertex_color_scales_third_bitmap;
	byte unknown81[0x3];
	real *alphas[k_interface_quad_stage_count]; /* A null pointer gives full opacity. */
	short second_stage_mode;  /* e_interface_quad_combine */
	short third_stage_mode;   /* e_interface_quad_combine */
	union
	{
		short blend_mode; /* e_render_blend_mode */
		word unsigned_blend_mode;
	};
	bool point_sampled;
	/* If set, interface_quad_set_material skips the shader reset and the usual render state and pixel shader
	   setup. interface_quad_draw ignores this flag. */
	byte preserve;
};
CHECK_SIZE(s_interface_quad_request, 0x98);
CHECK_OFFSET(s_interface_quad_request, flags, 0x0);
CHECK_OFFSET(s_interface_quad_request, signed_flags, 0x0);
CHECK_OFFSET(s_interface_quad_request, blend_constants, 0);
CHECK_OFFSET(s_interface_quad_request, vertex_color_scales_third_bitmap, 0x80);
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
CHECK_OFFSET(s_interface_quad_request, preserve, 0x97);

/* Fills a rectangle on the screen with one packed ARGB color. Bounds are in pixels. All four corners
   sample the top left of the second image in the default bitmap tag. Drawing requires a loaded scenario
   and a screen view. */
void __fastcall interface_rectangle_fill(short_rectangle2d const *bounds, dword color);

#endif
