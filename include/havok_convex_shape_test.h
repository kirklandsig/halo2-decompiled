/* When building a swept shape, the game uses the shape kind to decide whether to sweep a child directly or
   descend into its tree. */

#ifndef HAVOK_CONVEX_SHAPE_TEST_H
#define HAVOK_CONVEX_SHAPE_TEST_H

class hkShape;

bool __fastcall havok_shape_is_convex(hkShape const *shape);

#endif
