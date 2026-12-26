/* In segment mode the renderer draws one sprite between each pair of consecutive strip points. */

#ifndef SPRITE_STRIP_H
#define SPRITE_STRIP_H

#include "real_math_types.h"
#include "layout_checks.h"

// A point of a strip, or the sprite of one segment. A sprite's half_width is multiplied by the length of its
// segment as the camera sees it.
struct s_sprite_strip_point
{
	point3f position;
	real half_width;
	real half_height;
	dword color;
};
CHECK_SIZE(s_sprite_strip_point, 0x18);

/* Center the sprite between points[0] and points[1], using the projected midpoint in perspective.
   Average the endpoints' widths and heights, scale the width by the apparent segment length
   and take the first color. Clear out unless both endpoints are in front of the camera and
   their horizontal and vertical offsets are each less than twice their depth in magnitude. */
void __fastcall sprite_strip_get_segment_midpoint(
	s_sprite_strip_point const *points, bool perspective, s_sprite_strip_point *out);

#endif
