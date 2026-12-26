/* Finding lightmap triangles at points of collision. */

#ifndef STRUCTURES_H
#define STRUCTURES_H

#include "base_definitions.h"

struct s_collision_test_result;
union point3f;
union vector3f;

/* The triangle that a lighting sample falls on: of a cluster or an instance of the level or, if object_index is
   not NONE, of a section of the object's model. u and v are the weights of its second and third corner at the
   point. */
struct s_structure_lightmap_triangle
{
	long cluster_index;
	long instance_index;
	long object_index;
	long render_model_index;
	long animation_index;
	long section_index;
	long unknown18;
	long region_index;
	long part_index;
	long first_index;  /* the place of its first corner among the indices */
	long triangle_index;
	long node_index;  /* that its last corner follows */
	real u;
	real v;
};

/* Finds the triangle at a collision point. */
bool __fastcall lightmap_triangle_from_collision(s_collision_test_result const *collision, void *triangle_address);

/* Finds the triangle at a collision with the level or with an instance of its geometry, reading the
   geometry into memory first if needed. */
bool __fastcall structure_get_lightmap_triangle(
	s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle);

/* Finds a lightmap triangle along the line. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *direction, long ignore_object_index,
	bool excluded, void *triangle_address, point3f *probe);

#endif
