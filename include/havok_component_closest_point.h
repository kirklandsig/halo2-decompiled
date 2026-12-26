/* The search for the point of an object's physics shapes that lies closest to a given point. */

#ifndef HAVOK_COMPONENT_CLOSEST_POINT_H
#define HAVOK_COMPONENT_CLOSEST_POINT_H

union point3f;
union vector3f;

/* Finds the point on the component's nonfixed bodies that lies closest to query_point, and the normal there.
   Tests a sphere of radius 0.05 world units centered on query_point and takes the contact with the smallest
   signed separation, however far away. Returns false with both outputs unchanged outside the world or on a miss. */
bool __fastcall havok_component_find_closest_point(
	long component_index, point3f const *query_point, point3f *closest_point, vector3f *closest_normal);

#endif
