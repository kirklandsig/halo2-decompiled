/* Collision queries trace lines, test points for solid space, gather shapes near a sphere
   and fit a sphere into free space. A collision tree (BSP) divides space with planes.
   Its leaves identify open regions. The level groups leaves into clusters.
   A geometry instance places reusable level geometry at a given position and orientation.
   Each instance has eight bits that tell which of its breakable surfaces are still intact.
   A surface with a breakable index above 7 has no bit and counts as intact.
   Begin with collision_trace_line, the full line search. collision_flags.h lists the query options. */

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

/* Indices into s_collision_shape_collection::counts, in the order the tests visit the arrays. */
enum e_collision_shape_type
{
	_collision_shape_sphere = 0,
	_collision_shape_cylinder = 1,
	_collision_shape_prism = 2
};

/* Computes the bits that can exclude an object from a query. Each cluster keeps a record for every object
   in its list, the cluster entry. It caches these bits with the object's type and bounding sphere.
   Point and line queries skip entries with any bit in the query's exclusion mask.
   Sibling walks can bypass this test. */
word __fastcall collision_object_flags(long object_index);

/* Reverses the plane normal and distance. The output can replace the input. */
void __fastcall plane_flip(plane3f const *plane, plane3f *out);

/* Returns true for a hit before the endpoint on the starting object, a following sibling or any descendant.
   A hidden or pending-deletion starting object or ancestor blocks the search. Descendants
   require an eligible parent whose bounding sphere passes the test and can be skipped by flag.
   Explicit type bits apply even without k_collision_with_objects_flag. With that flag an empty
   type mask selects all types. Neither entry into nor exit from solid space defaults on.
   Crossings between two leaves marked for two-sided surfaces still count unless disabled.
   Writes the point and location of the hit or, on a miss, of the line's end.
   output has the same layout as s_collision_test_result. bipeds.cpp defines this view of it. */
bool __fastcall collision_trace_object_list(
	long flags, s_biped_ground_collision *output, long object_index, point3f const *point,
	vector3f const *vector, long ignore_object_index, long other_ignored_object_index);

/* Returns true if the ray origin lies in solid space. Outside the level always counts as solid.
   Flags can add fog with a material, instances and objects. Object tests here require explicit
   object types for cluster entries. Following siblings can bypass the type test. */
bool __stdcall collision_point_is_inside_solid(
	long flags, s_vehicle_ray const *ray, long ignore_object_index, long other_ignored_object_index);

/* Traces the full displacement from point and returns true on a hit. Writes the nearest hit
   among the candidates tested, or any hit if requested. Adjustment can move it off the line
   or reduce its fraction.
   A miss writes the endpoint and fraction 1. Use NONE for either unused exclusion.
   Both crossing directions default on. With object testing enabled an empty type mask
   selects all types. Following siblings of a cluster entry can bypass types and exclusions.
   Even an ignored level hit ends the leaf walk at the first accepted surface. Only recorded
   leaves supply clusters for fog, instance and object tests. Beyond 256 leaves the walk keeps
   the first 255 and the last, so it can miss intervening clusters.
   A nearer hit in a cluster can leave end_location at the last recorded level leaf. */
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

/* Moves a point along the line from one position to another until something blocks it.
   On a miss result gets the destination. On a hit it gets a point backed away from the reported hit.
   Returns true if it writes result.
   From the possibly adjusted hit point it backs up 0.01 world units toward the start,
   possibly past it. For distances under 0.0001 world units, it backs up 1% of the distance instead.
   A hit with no end_location cluster returns false and leaves result untouched. */
bool __fastcall collision_move_point_until_blocked(
	point3f const *from, point3f const *to, long ignore_object_index, long other_ignored_object_index,
	point3f *result);

/* Traces a line against one geometry instance as a step of a larger trace.
   Returns true and updates the surface and fraction only for a hit nearer than collision->t.
   The caller sets collision->t first. collision_trace_single_instance does so for a search of one instance.
   flags filters the instance. For test_flags, pass query bits 23 through 28 in positions 0 through 5.
   These are the flags that collision_flags_to_test_flags prepares for the BSP.
   Only crossings between two leaves marked for two-sided surfaces consult the instance's intact mask.
   A clear bit rules out a breakable surface with the corresponding index from 0 through 7.
   The caller computes the hit point and level location. */
bool __fastcall collision_trace_instance(
	long instance_index, dword flags, dword test_flags, point3f const *point, vector3f const *vector,
	s_collision_test_result *collision);

/* Gathers nearby collision shapes and returns true if the collection contains any shapes.
   Clears the counts first. The search sphere has its center at position and a radius of search_radius plus
   1/16 world unit. The shapes allow for an upright capsule: height separates the centers of its ends, and
   capsule_radius is its radius.
   This lets the caller test just the center of the lower end, as at a teleporter exit. */
bool __stdcall collision_gather_shapes_in_sphere(
	dword flags, point3f const *position, real search_radius, real height, real capsule_radius,
	long ignore_object_index, long other_ignored_object_index, s_collision_shape_collection *shapes);

/* Fits a sphere in free space and returns true if at least one prism supplies a trace.
   Each prism extends a polygon along its normal. A center projected on or inside the polygon
   supplies the target directly. Otherwise only edges with the projection on their line or
   on their inner side supply candidates. The perpendicular used to shift the projection
   retains the edge's length, so a candidate can lie off the edge. The closest candidate
   qualifies only if it is less than one radius from the projection.

   The query traces one radius from the center toward the target and one away. At a target
   distance of 0.01 world units or less it traces only along the outward face normal.
   A trace stops early only for a hit whose normal dotted with the displacement is below
   -0.0001, even at the start. The trace endpoints bound the segment used for the fit.
   For a one-way trace the center is one endpoint.
   If any one-way traces exist, only those traces determine the fit.
   Writes the average of the segment midpoints to out. The output radius is the smaller of
   the input radius and half the shortest segment length.
   Returns false and copies the input center and radius if the radius is nonpositive or no prism qualifies. */
bool __stdcall collision_fit_sphere_in_free_space(
	long flags, point3f const *point, real radius, long ignore_object_index, long other_ignored_object_index,
	point3f *out, real *out_radius);

/* Adds shapes for the parts of an object's collision model that a sphere touches.
   The shapes are in world space and allow for an upright capsule: height separates the centers of its ends,
   and capsule_radius is its radius. Edges between faces with the same oriented plane index and some
   concave edges yield no shape. Full arrays drop further entries.
   Returns true if any selected BSP records a surface, edge or vertex, even if the collection is full.
   point and search_radius give the sphere in world space. Each BSP tests the sphere in its model node's
   coordinates, multiplying the radius by the inverse transform's scale.
   The sphere must cross a splitting plane. Tangency alone does not count. */
bool __stdcall collision_model_gather_sphere_hits(
	s_collision_model_lookup *lookup, point3f const *point, real search_radius, real height, real capsule_radius,
	s_collision_shape_collection *collection);

#endif
