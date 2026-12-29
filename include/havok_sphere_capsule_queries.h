/* Closest point queries test a sphere against the nearest point on the line segment between the capsule ends. */

#ifndef HAVOK_SPHERE_CAPSULE_QUERIES_H
#define HAVOK_SPHERE_CAPSULE_QUERIES_H

/* Reports a point on the capsule's surface to the collector when the gap is below the tolerance in input.
   The fourth component (w) of the point holds the signed gap. The normal points from the nearest
   point on the segment toward the sphere center. If the center lies on the segment, the query
   chooses a normal perpendicular to the segment. This requires distinct capsule ends.
   Both bodies start with the shape, key and placement fields of s_havok_collidable_body
   (havok_collidable_body.h). input points to an s_havok_contact_query_input (havok_query_transform.h).
   The collector uses the c_havok_collision_point_collector interface (havok_flip_collectors.h). */
void __cdecl havok_sphere_capsule_closest_points(
	void const *sphere_body, void const *capsule_body, void const *input, void *collector);

#endif
