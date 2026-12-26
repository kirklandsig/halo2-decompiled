/* The game checks the shape kind before sweeping a child directly or looking up its contact material. */

#ifndef HAVOK_CONVEX_SHAPE_TEST_H
#define HAVOK_CONVEX_SHAPE_TEST_H

class hkShape;

/* Returns true for the generic convex kind, spheres, triangles, boxes, capsules, convex hulls
   and collision surfaces. */
bool __fastcall havok_shape_is_convex(hkShape const *shape);

#endif
