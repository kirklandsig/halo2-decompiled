/* Each sprite spans two consecutive points of a strip. */

#ifndef SPRITE_STRIP_H
#define SPRITE_STRIP_H

struct s_sprite_strip_point;

/* Center the sprite between points[0] and points[1], using the projected midpoint in perspective.
   Scale its width by the apparent segment length and take the first color. Clear out if either
   endpoint is behind the camera, at zero depth or outside the depth cone. */
void __fastcall sprite_strip_get_segment_midpoint(
	s_sprite_strip_point const *points, bool perspective, s_sprite_strip_point *out);

#endif
