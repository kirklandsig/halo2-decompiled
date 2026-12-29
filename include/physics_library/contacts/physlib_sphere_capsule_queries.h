/* Closest point queries test a sphere against the nearest point on the line segment between the capsule ends. */

#ifndef PHYSLIB_SPHERE_CAPSULE_QUERIES_H
#define PHYSLIB_SPHERE_CAPSULE_QUERIES_H

/* Reports a point on the capsule's surface to the collector when the gap is below the tolerance in input.
   The fourth component (w) of the point holds the signed gap. The normal points from the nearest
   point on the segment toward the sphere center. If the center lies on the segment, the query
   chooses a normal perpendicular to the segment. This requires distinct capsule ends.
   Both bodies start with the shape, key and placement fields of s_physlib_collidable_body
   (physlib_collidable_body.h). input points to an s_physlib_contact_query_input (physlib_query_transform.h).
   The collector uses the c_physlib_collision_point_collector interface (physlib_flip_collectors.h). */
void __cdecl physlib_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
