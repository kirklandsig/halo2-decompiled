/* The collision queries of the game: what a line hits first, whether a point is in something solid, and
   which shapes lie within a sphere. */

#ifndef COLLISION_QUERIES_H
#define COLLISION_QUERIES_H

#include "base_definitions.h"

struct plane3f;
struct s_biped_ground_collision;
union point3f;
union vector3f;
struct s_vehicle_ray;
struct s_collision_test_result;
struct s_collision_shape_collection;

/* Returns the reasons for which queries leave an object out. */
word __fastcall collision_object_flags(long object_index);

void __fastcall plane_flip(plane3f const *plane, plane3f *out);

/* Tests a line against one object, its children and those that follow it in the list, unless the object or
   its parent is hidden. The result gets the point and the location of the hit, or those of the line's
   end. */
bool __fastcall collision_trace_single_object(
	long flags, s_biped_ground_collision *output, long object_index, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index);

/* Tells whether a point, the start of ray, lies in something solid: outside the level or, as the flags
   ask, behind a fog plane that has a material, inside an instance or inside an object. */
bool __stdcall collision_point_is_inside_solid(
	long flags, s_vehicle_ray const *ray, long ignore_object_index, long other_ignored_object_index);

bool __stdcall collision_trace_line(
	long flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *collision);

/* The same as collision_trace_line, for the line from point0 to point1. */
bool __fastcall collision_trace_between_points(
	long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result);

/* Tests a line against one instance of the level's geometry. The result gets
   the point and the location of the hit, or those of the line's end. */
bool __fastcall collision_trace_single_instance(
	dword flags, s_collision_test_result *collision, long instance_index, point3f const *point,
	vector3f const *vector);

/* Moves a point toward another until something is in the way, and stops 0.01 units before that. */
bool __fastcall collision_move_point_until_blocked(
	point3f const *from, point3f const *to, long ignore_object_index, long other_ignored_object_index,
	point3f *result);

/* Tests a line against one instance of the level's geometry and changes the result only for a hit nearer
   than the one it holds. The instance's broken surfaces are left out. */
bool __fastcall collision_trace_instance(
	long instance_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_test_result *collision);

bool __stdcall collision_gather_shapes_in_sphere(
	dword flags, point3f const *position, real extent, real height, real radius, long ignore_object_index,
	long other_ignored_object_index, s_collision_shape_collection *shapes);

/* Fits a sphere by tracing from its center against nearby shapes. */
bool __stdcall collision_fit_sphere_in_free_space(
	long flags, point3f const *point, real radius, long ignore_object_index, long other_ignored_object_index, point3f *out,
	real *out_radius);

struct s_collision_model_lookup;

/* Tests a sphere against each BSP of an object's collision model, in the frame of the node that the BSP
   hangs on, and adds shapes for the surfaces, edges and vertices it touches to the collection. True if
   there are any. */
bool __stdcall collision_model_gather_sphere_hits(
	s_collision_model_lookup *lookup, point3f const *point, real radius, real height, real thickness,
	s_collision_shape_collection *collection);

#endif
