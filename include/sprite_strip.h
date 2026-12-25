/* The sprites of a strip: each one covers the segment between two neighboring points of the strip. */

#ifndef SPRITE_STRIP_H
#define SPRITE_STRIP_H

struct s_sprite_strip_point;

/* Clears the sprite unless both ends are in front of the camera and pass the depth cone test. */
void __fastcall sprite_strip_get_segment_midpoint(
	s_sprite_strip_point const *points, bool perspective, s_sprite_strip_point *out);

#endif
