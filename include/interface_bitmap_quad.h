/* A HUD widget maps part of a bitmap onto four screen corners. */

#ifndef INTERFACE_BITMAP_QUAD_H
#define INTERFACE_BITMAP_QUAD_H

#include "real_math_types.h"

struct s_float_rect;

/* The corners of a quad, clockwise. */
enum e_quad_corner
{
	_quad_top_left = 0,
	_quad_top_right,
	_quad_bottom_right,
	_quad_bottom_left,
	k_quad_corner_count
};

struct s_widget_quad
{
	/* e_quad_corner gives the index */
	point2f corners[k_quad_corner_count];
};

/* A linear bitmap (k_bitmap_linear_flag) takes its texture coordinates in pixels. */
void __fastcall interface_render_textured_widget(
	s_widget_quad const *quad, s_float_rect const *coordinates, long bitmap_tag_index, long bitmap_index,
	long shader_tag_index);

#endif
