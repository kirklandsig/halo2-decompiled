/* Finds the visible triangle at a collision or along a line through the level. Surface lighting samples the
   lightmap, the light baked into the map, at that triangle. */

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
	long collision_model_index; // The object triangle search resets it to NONE.
	long section_index;
	long part_lookup_zero; // The part lookup writes zero for level geometry. Object hits set NONE.
	long region_index;
	long part_index;  /* The object search checks the parts before setting first_index, so it keeps part zero. */
	/* Offset of the first corner within the section for an object and within the part for level geometry. There
	   the part lookup can fail, which leaves this unset and part_index at NONE although a triangle was found. */
	long first_index;
	long triangle_index;  /* Index into the section's array of triples of vertex indices. */
	long node_index;  /* Model node returned for the last vertex of an object triangle. */
	real u;
	real v;
};

/* Finds the visible triangle at a collision and writes it to the s_structure_lightmap_triangle at
   triangle_address. Returns false if there is none.
   Requires a lightmap with bitmaps and the current BSP's checksum. Scenery is eligible only with
   _scenery_lightmap_policy_without_entry. An eligible object without usable lightmap models takes the level
   geometry up to one world unit below the hit. */
bool __fastcall lightmap_triangle_from_collision(s_collision_test_result const *collision, void *triangle_address);

/* Finds the visible triangle at a collision with the level or a placed instance: the first one
   of the hit leaf that lies on the hit plane and contains the point. Returns false if there is none.
   Loads the geometry of the cluster or instance if needed. */
bool __fastcall structure_get_lightmap_triangle(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Finds the visible triangle that a line hits and writes it to the s_structure_lightmap_triangle at
   triangle_address. Returns false if there is none. The line starts at point and extends by the displacement
   direction. The trace ignores the object named by ignore_object_index. Requires the same lightmap and scenery policy as
   lightmap_triangle_from_collision. With include_objects true it can hit any object with lightmap models,
   otherwise only scenery and machines besides the level. The incoming value of excluded_scenery_scratch is ignored.
   A two-sided hit without a match allows two more tries, each starting 2% of the displacement
   farther along. probe gets the last start even on failure. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *direction, long ignore_object_index,
	bool excluded_scenery_scratch, void *triangle_address, point3f *probe);

#endif
