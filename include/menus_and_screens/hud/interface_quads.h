/* The interface uses screen rectangles to divide player views and textured quads to place bitmaps such as
   teammate markers around a fixed point on the screen. */

#ifndef INTERFACE_QUADS_H
#define INTERFACE_QUADS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct box2f;
struct s_bitmap_element;

/* Draws two-pixel black lines between player views. With three players the second line divides only
   the bottom half in a horizontal split or the right half in a vertical split. */
void __fastcall split_screen_draw_dividers(void);

/* Draws a scaled and rotated bitmap. Its registration point, the pivot stored
   with the bitmap, stays at screen_position in pixels from the view's upper left. angle is in radians.
   Bounds are fractions of the bitmap, or NULL for all of it.
   Alpha runs from 0 for transparent to 1 for opaque. Drawing requires a screen view. */
void __fastcall bitmap_draw_about_origin(
	s_bitmap_element const *bitmap, short_point2d const *screen_position, box2f const *bounds, real scale,
	real angle, real alpha);

#endif
