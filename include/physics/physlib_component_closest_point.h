/* The search for the point of an object's physics shapes that lies closest to a given point. */

#ifndef PHYSLIB_COMPONENT_CLOSEST_POINT_H
#define PHYSLIB_COMPONENT_CLOSEST_POINT_H

union point3f;
union vector3f;

/* Returns true when it finds a contact on a nonfixed body and writes its point and normal.
   The point lies on the body. The normal points toward the query sphere for separated shapes.
   If the sphere center is inside a box before rounding, the normal points out through the nearest face.
   Tests a sphere of radius 0.05 world units centered on query_point and takes the smallest signed
   separation, however far away. Among overlapping contacts, the deepest overlap wins.
   Returns false with both outputs unchanged if the component is outside the physics world or no
   contact qualifies. */
bool __fastcall physlib_component_find_closest_point(
	long component_index, point3f const *query_point, point3f *closest_point, vector3f *closest_normal);

#endif
