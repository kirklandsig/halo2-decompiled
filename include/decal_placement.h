/* Placing decals, the pictures that lie over the surfaces of a level. */

#ifndef DECAL_PLACEMENT_H
#define DECAL_PLACEMENT_H

#include "base_definitions.h"

union point3f;
struct s_effect_source;
union vector3f;

/* Scripts can disable all placement, including permanent level decals. */
extern bool g_decal_placement_enabled;

/* For a level or instance hit, source must point to a full s_collision_test_result. A null source or
   an object hit starts a trace along vector. radius_scale multiplies the chosen size (zero counts as
   one for projection). NONE for sequence_index selects a random sequence. Deterministic placement
   makes permanent decals, seeds the choices from point and restores the previous seed afterward.
   A nonzero quad_points addresses four points and bypasses the nearby limit on the initial hit.
   A successful instance clip transforms those points to world space in place. */
void __fastcall decal_place_at_point(
	point3f const *point, s_effect_source *source, long tag_index, vector3f const *vector, real radius_scale,
	bool deterministic, long sequence_index, long quad_points);

#endif
