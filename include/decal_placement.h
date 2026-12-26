/* Placing decals, the pictures that lie over the surfaces of a level. */

#ifndef DECAL_PLACEMENT_H
#define DECAL_PLACEMENT_H

#include "base_definitions.h"

union point3f;
struct s_effect_source;
union vector3f;

/* Scripts can disable all placement, including permanent level decals. */
extern bool g_decal_placement_enabled;

/* Uses the source hit or traces along vector if the hit is absent or on an object. Radius scales the
   chosen size (zero uses unit scale for projection). NONE selects a random sequence. Deterministic
   placement seeds permanent decals from point. A nonzero quad_points addresses four points and bypasses
   the nearby limit on the initial hit. A successful instance clip transforms them to world space. */
void __fastcall decal_place_at_point(
	point3f const *point, s_effect_source *source, long tag_index, vector3f const *vector, real radius,
	bool deterministic, long sequence_index, long quad_points);

#endif
