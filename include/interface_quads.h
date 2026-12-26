/* The interface uses screen rectangles to divide player views and textured quads to place bitmaps such as
   teammate markers around a fixed point on the screen. */

#ifndef INTERFACE_QUADS_H
#define INTERFACE_QUADS_H

#include "base_definitions.h"

struct s_bitmap_screen_position
{
	short x;
	short y;
};
struct box2f;

/* Draws two-pixel black lines between player views. With three players the second line divides only
   the bottom half in a horizontal split or the right half in a vertical split. */
void __fastcall split_screen_draw_dividers(void);

/* bitmap points to an s_bitmap_element. Scale and rotate it about its registration point by angle in radians.
   screen_position places that point in pixels from the view's upper left.
   Bounds are fractions of the bitmap, or NULL for all of it.
   Alpha runs from 0 for transparent to 1 for opaque. */
void __fastcall bitmap_draw_about_origin(
	byte const *bitmap, s_bitmap_screen_position const *screen_position, box2f const *bounds, real scale,
	real angle, real alpha);

#endif
