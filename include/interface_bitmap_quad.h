/* A HUD widget maps part of a bitmap onto four screen corners. */

#ifndef INTERFACE_BITMAP_QUAD_H
#define INTERFACE_BITMAP_QUAD_H

#include "real_math_types.h"

/* The corners of a quad, clockwise. */
enum e_quad_corner
{
	_quad_top_left = 0,
	_quad_top_right,
	_quad_bottom_right,
	_quad_bottom_left,
	k_quad_corner_count
};

struct s_float_rect;

/* Screen positions supplied by the widget after placement and rotation. */
struct s_widget_quad
{
	point2f corners[k_quad_corner_count];
};

/* bitmap_index selects an image within bitmap_tag_index. Draws its region with the widget shader
   if the texture is available. coordinates gives x0, x1, y0, y1 as fractions of the bitmap.
   The draw converts them to pixels for linear bitmaps. */
void __fastcall interface_render_textured_widget(
	s_widget_quad const *quad, s_float_rect const *coordinates, long bitmap_tag_index, long bitmap_index,
	long shader_tag_index);

#endif
