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
	long object_index; // The two lightmap_* calls set NONE for level hits. structure_get_lightmap_triangle leaves it alone.
	long render_model_index;
	long animation_index; // Receives the collision model tag index. The object triangle search resets it to NONE.
	long section_index;
	long unknown18; // The part lookup writes zero for level geometry. Object hits set NONE.
	long region_index;
	long part_index;  /* The object search checks the parts before setting first_index, so it keeps part zero. */
	long first_index;  /* Offset within the part for level geometry, within the section for an object. */
	long triangle_index;  /* Index into the section's array of triples of vertex indices. */
	long node_index;  /* Model node returned for the last vertex of an object triangle. */
	real u;
	real v;
};

/* Return true if the s_structure_lightmap_triangle at triangle_address receives a match.
   Requires a lightmap with bitmaps and the current BSP's checksum. Scenery is eligible only with
   _scenery_lightmap_policy_without_entry. For an eligible object without usable lightmap models,
   trace one world unit down from the hit for level geometry. */
bool __fastcall lightmap_triangle_from_collision(s_collision_test_result const *collision, void *triangle_address);

/* Load the hit cluster or instance geometry if needed. Return true for the first triangle
   in the leaf on the hit plane that contains the point. */
bool __fastcall structure_get_lightmap_triangle(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Trace from point by the displacement direction, skipping ignore_object_index. Requires the same
   lightmap and scenery policy as lightmap_triangle_from_collision. With include_objects true, test
   objects with lightmap models. Otherwise test only scenery and machines besides the level.
   Ignore the incoming excluded value. A two-sided hit without a match allows two more tries,
   each starting 2% of the displacement farther along. probe gets the last start even on failure.
   Return true for a matching s_structure_lightmap_triangle at triangle_address. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *direction, long ignore_object_index,
	bool excluded, void *triangle_address, point3f *probe);

#endif
