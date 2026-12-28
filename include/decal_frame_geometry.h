/* The texture and the size of a decal that shows one frame of a sprite sequence. */

#ifndef DECAL_FRAME_GEOMETRY_H
#define DECAL_FRAME_GEOMETRY_H

#include "base_definitions.h"

struct s_decal_tag_settings;
struct box2f;

/* Writes the part of the texture that a frame of the sequence shows (its sprite) and the rectangle that it covers
   around its pivot, which lies at the origin. Returns true if it writes both.
   radius is the decal's in world units. Each pixel spans radius / pixels_per_unit world units before
   optional height scaling.
   The sequence, frame and sprite's bitmap indices must be nonnegative. Returns false without writing
   either rectangle for a missing bitmap tag or an index past its table. */
bool __fastcall decal_compute_frame_rectangles(
	s_decal_tag_settings const *definition, short sequence_index, short frame_index, real radius,
	box2f *texture_bounds, box2f *position_bounds);

#endif
