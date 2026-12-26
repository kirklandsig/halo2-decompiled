/* Surface lighting uses the visible triangle at a collision or along a trace through the level. */

#ifndef STRUCTURES_H
#define STRUCTURES_H

#include "base_definitions.h"

struct s_collision_test_result;
union point3f;
union vector3f;

/* A light sample identifies geometry in a level cluster, a placed instance or an object's model.
   The second and third corners have weights u and v. The first has weight 1 - u - v. */
struct s_structure_lightmap_triangle
{
	long cluster_index; // From the hit leaf. NONE for an object.
	long instance_index; // NONE unless the hit is on a placed instance.
	long object_index; // NONE for level geometry, including instances.
	long render_model_index;
	long animation_index;
	long section_index;
	long unknown18; // The part lookup writes zero for level geometry. Object hits set NONE.
	long region_index;
	long part_index;
	long first_index;  /* Offset within the part for level geometry, within the section for an object. */
	long triangle_index;
	long node_index;  /* Model node returned for the last vertex of an object triangle. */
	real u;
	real v;
};

/* Return true if triangle_address receives a matching triangle. Requires a lightmap for the current BSP.
   For an eligible object without a lightmap model, trace one unit down from the hit instead. */
bool __fastcall lightmap_triangle_from_collision(s_collision_test_result const *collision, void *triangle_address);

/* Load the hit cluster or instance geometry if needed. Return true for the first triangle
   in the leaf on the hit plane that contains the point. */
bool __fastcall structure_get_lightmap_triangle(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Trace the displacement direction, skipping ignore_object_index. With include_objects false, only
   scenery and machines can be hit besides the level. The incoming excluded value is ignored.
   Return true for a matching triangle at triangle_address. Even on failure, probe gets the last start. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *direction, long ignore_object_index,
	bool excluded, void *triangle_address, point3f *probe);

#endif
