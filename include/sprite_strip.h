/* In segment mode the renderer draws one sprite between each pair of consecutive strip points. */

#ifndef SPRITE_STRIP_H
#define SPRITE_STRIP_H

struct s_sprite_strip_point;

/* Center the sprite between points[0] and points[1], using the projected midpoint in perspective.
   Average the endpoints' widths and heights, scale the width by the apparent segment length
   and take the first color. Clear out unless both endpoints are in front of the camera and
   their horizontal and vertical offsets are each less than twice their depth in magnitude. */
void __fastcall sprite_strip_get_segment_midpoint(
	s_sprite_strip_point const *points, bool perspective, s_sprite_strip_point *out);

#endif
