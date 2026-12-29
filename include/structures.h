/* Finds the visible triangle at a collision or along a line through the level. Surface lighting samples the
   lightmap, the light baked into the map, at that triangle. Start at lightmap_triangle_from_collision.
   The level's own records are in structure_geometry.h. */

#ifndef STRUCTURES_H
#define STRUCTURES_H

#include "base_definitions.h"

struct s_collision_test_result;
union point3f;
union vector3f;

/* Identifies the triangle and the point where the game samples the lighting.
   The triangle belongs to a cluster (a region of the level), a placed copy of geometry or an object's model.
   A section of geometry groups its vertex indices into parts by material. Each part covers a range of indices.
   The second and third corners have weights u and v. The first has weight 1 - u - v. */
struct s_structure_lightmap_triangle
{
	long cluster_index; // From the hit leaf. NONE for an object.
	long instance_index; // NONE unless the hit is on a placed instance.
	long object_index; // The two lightmap_* calls set NONE for level hits. structure_get_lightmap_triangle leaves it alone.
	long render_model_index;
	long collision_model_index; // The object triangle search resets it to NONE.
	long section_index;
	long part_lookup_zero; // Never read. The part lookup writes zero for level geometry. Object hits set NONE.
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

/* Finds the visible triangle at a hit on the level or an object, writes it to triangle and returns true.
   Returns false if there is none. The fields of triangle can have changed even then.
   Requires a lightmap with bitmaps and the checksum of the loaded level section (BSP). Scenery is eligible only with
   _scenery_lightmap_policy_without_entry. For an eligible object without usable lightmap models,
   the search looks for level geometry up to one world unit below the hit. */
bool __fastcall lightmap_triangle_from_collision(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Finds the visible triangle that contains the hit point on the level or a placed instance, writes it to triangle
   and returns true. In the hit leaf, the region at the end of a branch of the BSP tree, it takes the first triangle
   on the hit plane that contains the point.
   Returns false if there is none. Loads the geometry of the cluster or instance if needed. */
bool __fastcall structure_get_lightmap_triangle(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Traces a line from point along displacement, writes the visible triangle where it hits the level or an object to
   triangle and returns true. Returns false if it finds none.
   The trace ignores the object named by ignore_object_index. Requires the same lightmap and scenery policy as
   lightmap_triangle_from_collision. With include_objects true it can hit any object with lightmap models,
   otherwise only scenery and machines besides the level. The incoming value of excluded_scenery_scratch is ignored.
   For an eligible object without lightmap models, the trace checks level geometry from the same start
   and ignores objects thereafter. The start can advance at most twice in all, each time by 2% of the
   displacement after a two-sided hit without a matching triangle. probe gets the last start even on failure. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *displacement, long ignore_object_index,
	bool excluded_scenery_scratch, s_structure_lightmap_triangle *triangle, point3f *probe);

#endif
