/* Collision queries find what a line hits, test whether a point is in solid space and gather
   collision shapes near a sphere. They also fit a sphere into free space.
   A collision tree (BSP) divides space with planes. Its leaves identify open regions.
   The level groups leaves into clusters. A geometry instance places a reusable piece of the
   level at a particular position and orientation. Its intact mask has one bit for each
   breakable surface. A set bit means the surface is still intact. */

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

/* Computes the exclusion bits from the object and its header. The caller caches them in the
   object's cluster links. A query rejects the object if any of these bits match its exclusion mask. */
word __fastcall collision_object_flags(long object_index);

void __fastcall plane_flip(plane3f const *plane, plane3f *out);

/* Returns true if the line hits the starting object, a following sibling or one of their children.
   Skips children when requested. Skips the whole search if the starting object or any ancestor
   is hidden or pending deletion.
   Unlike collision_trace_line, this supplies no default directions for crossings into or out
   of solid space. Even with neither direction selected, it tests crossings between two leaves
   marked for two-sided surfaces unless the flags skip them.
   Writes the point and location of the hit or, on a miss, of the line's end. */
bool __fastcall collision_trace_object_list(
	long flags, s_biped_ground_collision *output, long object_index, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index);

/* Returns true if the ray origin lies in solid space. Outside the level always counts as solid.
   Flags can add fog with a material, instances and objects. Object tests here require explicit
   object types. */
bool __stdcall collision_point_is_inside_solid(
	long flags, s_vehicle_ray const *ray, long ignore_object_index, long other_ignored_object_index);

/* Traces the full displacement from point and returns true on a hit. Writes the nearest hit
   to collision, or any hit if requested. A miss writes the endpoint and fraction 1.
   With no direction bits both crossings
   count. With no object type bits all types count. Use NONE for either unused exclusion.
   Even when level hits are ignored, the first accepted level surface ends the walk that supplies
   clusters for the other tests. */
bool __stdcall collision_trace_line(
	long flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *collision);

/* Traces the segment from point0 to point1 and returns true on a hit.
   The flags and result follow the rules of collision_trace_line. */
bool __fastcall collision_trace_between_points(
	long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long other_ignored_object_index, s_collision_test_result *result);

/* Returns true if the line hits the specified instance of the level's geometry.
   The result gets the point and location of the hit or, on a miss, those of the line's end.
   Unlike collision_trace_line, this supplies no default directions for crossings into or out
   of solid space. Even with neither direction selected, it tests crossings between two leaves
   marked for two-sided surfaces unless the flags skip them. */
bool __fastcall collision_trace_single_instance(
	dword flags, s_collision_test_result *collision, long instance_index, point3f const *point,
	vector3f const *vector);

/* Returns true when it writes the destination or a point backed away from a hit toward the start.
   A miss copies the destination. On a hit it backs up 0.01 world units. If the hit is less than
   0.0001 world units from the start, it backs up 0.01 times that distance instead.
   Returns false and leaves result untouched if the trace hits something but its end_location
   has no cluster. */
bool __fastcall collision_move_point_until_blocked(
	point3f const *from, point3f const *to, long ignore_object_index, long other_ignored_object_index,
	point3f *result);

/* Returns true and updates the surface and fraction only for a hit nearer than collision->t.
   flags filters the instance. For test_flags, pass query bits 23 through 28 in positions 0 through 5.
   These are the flags that collision_flags_to_test_flags prepares for the BSP.
   Only crossings between two leaves marked for two-sided surfaces consult the instance's intact mask.
   The caller computes the hit point and level location. */
bool __fastcall collision_trace_instance(
	long instance_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_test_result *collision);

/* Gathers nearby collision shapes and returns true if the collection contains any shapes.
   Clears the counts first. The search radius is extent plus 1/16 world unit.
   The shapes allow for an upright capsule of the given radius and center separation (height). */
bool __stdcall collision_gather_shapes_in_sphere(
	dword flags, point3f const *position, real extent, real height, real radius, long ignore_object_index,
	long other_ignored_object_index, s_collision_shape_collection *shapes);

/* Fits a sphere in free space and returns true if at least one prism supplies a trace.
   A prism qualifies if the center projects inside its polygon or the projection lies less than
   one radius from a candidate derived from the edges in the plane of the polygon.
   The chosen point is the projection if it lies inside the polygon. Otherwise it is the nearest
   candidate to the projection. The query traces from the center toward the chosen point and away
   from it. If the center is within 0.01 world units of that point, it traces only along the
   outward face normal. Each trace stops at the first obstacle or at one radius.
   The endpoints bound a free segment. For a one-way trace the center is one endpoint.
   If any one-way traces exist, only those traces determine the fit.
   Writes the average of the free segments' midpoints to out and half the shortest length to out_radius.
   Returns false and copies the input center and radius if the radius is nonpositive or no prism qualifies. */
bool __stdcall collision_fit_sphere_in_free_space(
	long flags, point3f const *point, real radius, long ignore_object_index, long other_ignored_object_index,
	point3f *out, real *out_radius);

/* Returns true if the sphere query records a surface, edge or vertex in any selected BSP,
   even if the collection is full. The sphere must cross a splitting plane for the query
   to test its surfaces. Tangency alone does not count.
   Tests the sphere at point with the given radius in each BSP's node space.
   Expands the recorded features into world-space shapes for an upright capsule of radius
   thickness and end-center separation height. */
bool __stdcall collision_model_gather_sphere_hits(
	s_collision_model_lookup *lookup, point3f const *point, real radius, real height, real thickness,
	s_collision_shape_collection *collection);

#endif
