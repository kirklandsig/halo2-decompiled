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

/* Draws a region of a bitmap across the four corners of a widget with the given shader. Nothing is drawn
   until the texture is loaded. bitmap_index selects an image within bitmap_tag_index. coordinates gives
   x0, x1, y0, y1 as fractions of the bitmap. Linear bitmaps, whose texture coordinates count pixels,
   get them converted. */
void __fastcall interface_render_textured_widget(
	s_widget_quad const *quad, s_float_rect const *coordinates, long bitmap_tag_index, long bitmap_index,
	long shader_tag_index);

#endif
