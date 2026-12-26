/* The texture and the size of a decal that shows one frame of a sprite sequence. */

#ifndef DECAL_FRAME_GEOMETRY_H
#define DECAL_FRAME_GEOMETRY_H

#include "base_definitions.h"

struct s_decal_tag_settings;
struct box2f;

/* Writes the sprite's texture bounds and a rectangle with its pivot at the origin. Each pixel spans
   scale / pixels_per_unit world units before the optional height correction for bitmap proportions.
   The sequence, frame and sprite's bitmap indices must be nonnegative. Returns false without writing
   either rectangle for a missing bitmap tag or an index past its table. */
bool __fastcall decal_compute_frame_rectangles(
	s_decal_tag_settings const *definition, short sequence_index, short frame_index, real scale,
	box2f *texture_bounds, box2f *position_bounds);

#endif
