/* The game checks the shape kind before sweeping a child directly or looking up its contact material. */

#ifndef PHYSLIB_CONVEX_SHAPE_TEST_H
#define PHYSLIB_CONVEX_SHAPE_TEST_H

class c_physlib_shape_view;

/* Returns true for the generic convex kind, spheres, triangles, boxes, capsules, convex hulls
   and collision surfaces. */
bool __fastcall physlib_shape_is_convex(c_physlib_shape_view const *shape);

#endif
