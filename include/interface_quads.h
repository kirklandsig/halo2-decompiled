/* The interface uses screen rectangles to divide player views and textured quads to place bitmaps such as
   teammate markers around a fixed point on the screen. */

#ifndef INTERFACE_QUADS_H
#define INTERFACE_QUADS_H

#include "base_definitions.h"

struct s_bitmap_screen_position;
struct box2f;

/* Black dividers are two pixels wide on a 640 by 480 screen. With three players, only the bottom half of
   layout 1 or the right half of the other layout gets a second divider. */
void __fastcall split_screen_draw_dividers(void);

/* Place the bitmap's registration point at screen_position and rotate about it by angle in radians.
   The four corners run clockwise from the top left. */
void __fastcall bitmap_draw_about_origin(
	byte const *bitmap, s_bitmap_screen_position const *screen_position, box2f const *bounds, real scale,
	real angle, real alpha);

#endif
