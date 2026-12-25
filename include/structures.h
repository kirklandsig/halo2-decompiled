/* Finding lightmap triangles at points of collision. */

#ifndef STRUCTURES_H
#define STRUCTURES_H

struct s_structure_collision_result;
struct s_structure_lightmap_triangle;
union point3f;
union vector3f;

/* Finds the triangle at a collision point. */
bool __fastcall lightmap_triangle_from_collision(s_structure_collision_result const *collision, void *surface);

/* Finds the triangle at a collision with the level or with an instance of its geometry, reading the
   geometry into memory first if needed. */
bool __fastcall structure_get_lightmap_triangle(
	s_structure_collision_result const *collision, s_structure_lightmap_triangle *triangle);

/* Finds a lightmap triangle along the line. */
bool __fastcall lightmap_trace_triangle(
	bool include_objects, point3f const *point, vector3f const *direction, long ignore_object_index,
	bool excluded, void *surface, point3f *probe);

#endif
