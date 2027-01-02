/* Placing decals, the pictures that lie over the surfaces of a level. */

#ifndef DECAL_PLACEMENT_H
#define DECAL_PLACEMENT_H

#include "base_definitions.h"

union point3f;
struct s_effect_source;
union vector3f;

/* Scripts can disable all placement, including permanent level decals. */
extern bool g_decal_placement_enabled;

/* Places a decal chain on a level surface or an instance of level geometry.
   Each tag can name the next decal to place on the same hit. If the first tag's unscaled maximum
   diameter exceeds 0.2 world units, temporary decals also try nearby instances and, after an
   instance hit, the level itself.
   For a level or instance hit, source must point to a full s_collision_test_result. A null source or
   an object hit starts a trace along trace_vector. radius_scale multiplies the chosen size. Zero counts as
   one for projection but stays zero for the nearby search. For sequence_index, NONE picks or reuses
   a random sequence. Deterministic placement makes permanent decals, seeds the choices from point
   and restores the previous seed afterward.
   quad_points is zero or the address of four writable point3f corners. For an instance hit,
   supply them in the instance's local coordinates. On the initial hit only, a nonzero value bypasses the limit
   on similar decals nearby and skips recording the attempt.
   If clipping on the initial instance yields any polygons, the points move to world space in place
   even if decal creation fails. */
void __fastcall decal_place_at_point(
	point3f const *point, s_effect_source *source, long tag_index, vector3f const *trace_vector, real radius_scale,
	bool deterministic, long sequence_index, long quad_points);

#endif
