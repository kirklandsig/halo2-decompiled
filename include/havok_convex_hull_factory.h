/* Havok builds a convex hull from a radius, points and planes. */

#ifndef HAVOK_CONVEX_HULL_FACTORY_H
#define HAVOK_CONVEX_HULL_FACTORY_H

/* The hull stores its vertices in groups of four. */
struct c_shape_arrays;
typedef c_shape_arrays s_havok_convex_hull_shape;

/* The description supplies a user value, radius, one 16-byte vector per point and an array of planes.
   Returns a new hull with its own copies of the points and planes. */
s_havok_convex_hull_shape *__cdecl havok_hull_type_create(void const *description);

#endif
