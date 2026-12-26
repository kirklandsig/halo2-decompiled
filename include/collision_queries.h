/* The collision queries of the game: what a line hits first, whether a point is in something solid, and
   which shapes lie within a sphere. */

#ifndef COLLISION_QUERIES_H
#define COLLISION_QUERIES_H

#include "base_definitions.h"

struct plane3f;
struct s_collision_model_lookup;
struct s_biped_ground_collision;
union point3f;
union vector3f;
struct s_vehicle_ray;
struct s_collision_test_result;
struct s_collision_shape_collection;

/* Returns the exclusion bits cached in the object's cluster links. A query rejects the object
   if any of these bits match its exclusion mask. */
word __fastcall collision_object_flags(long object_index);

void __fastcall plane_flip(plane3f const *plane, plane3f *out);

/* Tests the object and its following siblings, descending into children unless requested otherwise.
   Skips the whole search if the starting object or any ancestor is hidden or pending deletion.
   Only the requested crossings into or out of solid space count. Unlike collision_trace_line,
   this supplies no default directions.
   Writes the point and location of the hit or, on a miss, of the line's end. */
bool __fastcall collision_trace_object_list(
	long flags, s_biped_ground_collision *output, long object_index, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index);

/* Tests the ray origin. Outside the level always counts as solid. Flags can add fog with a material,
   instances and objects. Object tests here require explicit object types. */
bool __stdcall collision_point_is_inside_solid(
	long flags, s_vehicle_ray const *ray, long ignore_object_index, long other_ignored_object_index);

/* Traces from point through the full displacement vector. Returns the nearest hit, or any hit
   if requested. A miss writes the endpoint and fraction 1. With no direction bits both crossings
   count. With no object type bits all types count. Use NONE for either unused exclusion.
   Even when level hits are ignored, the first accepted level surface ends the walk that supplies
   clusters for the other tests. */
bool __stdcall collision_trace_line(
	long flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *collision);

/* The same as collision_trace_line, for the line from point0 to point1. */
bool __fastcall collision_trace_between_points(
	long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result);

/* Tests a line against one instance of the level's geometry. The result gets
   the point and the location of the hit, or those of the line's end.
   Only the requested crossings into or out of solid space count. Unlike collision_trace_line,
   this supplies no default directions. */
bool __fastcall collision_trace_single_instance(
	dword flags, s_collision_test_result *collision, long instance_index, point3f const *point,
	vector3f const *vector);

/* Writes the destination or a point 0.01 world units back from a hit. Returns false and leaves
   result untouched if the trace hits something but its end_location has no cluster. */
bool __fastcall collision_move_point_until_blocked(
	point3f const *from, point3f const *to, long ignore_object_index, long other_ignored_object_index,
	point3f *result);

/* Returns true and updates the surface and fraction only for a hit nearer than collision->t.
   flags filters the instance. test_flags controls the BSP crossings. Only crossings between
   two leaves marked for two-sided surfaces consult the instance's intact mask.
   The caller computes the hit point and level location. */
bool __fastcall collision_trace_instance(
	long instance_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_test_result *collision);

/* Clears the counts and gathers nearby geometry within extent plus 1/16 world unit.
   The shapes allow for an upright capsule of the given radius and center separation (height).
   Returns false if the collection is empty. */
bool __stdcall collision_gather_shapes_in_sphere(
	dword flags, point3f const *position, real extent, real height, real radius, long ignore_object_index,
	long other_ignored_object_index, s_collision_shape_collection *shapes);

/* Fits a sphere in free space by tracing from its center against nearby shapes.
   Each qualifying prism supplies a direction. Traces extend up to one radius from the center
   in each direction, stopping at the first obstacle to give a free segment.
   If any traces use just the outward face normal, only those traces determine the fit.
   Writes the average of the free segments' midpoints to out and half the shortest length to out_radius.
   Returns false and copies the input center and radius if the radius is nonpositive or no prism qualifies. */
bool __stdcall collision_fit_sphere_in_free_space(
	long flags, point3f const *point, real radius, long ignore_object_index, long other_ignored_object_index,
	point3f *out, real *out_radius);

/* Tests the sphere at point with the given radius in each selected BSP's node space.
   Expands the touched features into world-space shapes for an upright capsule of radius thickness
   and end-center separation height. Returns true if any BSP had hits, even if the collection was full. */
bool __stdcall collision_model_gather_sphere_hits(
	s_collision_model_lookup *lookup, point3f const *point, real radius, real height, real thickness,
	s_collision_shape_collection *collection);

#endif
