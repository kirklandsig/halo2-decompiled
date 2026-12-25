/* The texture and the size of a decal that shows one frame of a sprite sequence. */

#ifndef DECAL_FRAME_GEOMETRY_H
#define DECAL_FRAME_GEOMETRY_H

#include "base_definitions.h"

struct s_decal_sprite_definition;
struct box2f;

/* Returns the frame's bitmap bounds and its rectangle around the decal center at scale / pixels_per_unit
   per pixel. */
bool __fastcall decal_compute_frame_rectangles(
	s_decal_sprite_definition const *definition, short sequence_index, short frame_index, real scale,
	box2f *texture_bounds, box2f *position_bounds);

#endif
