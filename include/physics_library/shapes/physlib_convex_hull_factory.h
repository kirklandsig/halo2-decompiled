/* The physics library builds a convex hull from a radius, points and planes. */

#ifndef PHYSLIB_CONVEX_HULL_FACTORY_H
#define PHYSLIB_CONVEX_HULL_FACTORY_H

/* The hull stores its vertices in groups of four. */
struct c_shape_arrays;
typedef c_shape_arrays s_physlib_convex_hull_shape;

/* Returns a new hull with its own copies of the points and planes.
   The description is an s_physlib_convex_hull_description (physlib_hull_description_export.cpp).
   It supplies a user value, radius, one 16-byte vector per point and an array of planes.
   The bounds calculation needs a readable first point even when the count is zero. */
s_physlib_convex_hull_shape *__cdecl physlib_hull_type_create(void const *description);

#endif
