/* The search for the point of an object's physics shapes that lies closest to a given point. */

#ifndef HAVOK_COMPONENT_CLOSEST_POINT_H
#define HAVOK_COMPONENT_CLOSEST_POINT_H

union point3f;
union vector3f;

/* Tests a sphere of radius 0.05 world units against nonfixed bodies. Writes the point and normal of
   the nearest contact. Returns false and leaves both outputs alone outside the world or with no hit. */
bool __fastcall havok_component_find_closest_point(
	long component_index, point3f const *query_point, point3f *closest_point, vector3f *closest_normal);

#endif
