#ifndef HAVOK_CONVEX_HULL_FACTORY_H
#define HAVOK_CONVEX_HULL_FACTORY_H

// The 0xe0-byte hull shape stores vertices in groups of four.
struct c_shape_arrays;
typedef c_shape_arrays s_havok_convex_hull_shape;

s_havok_convex_hull_shape *__cdecl havok_hull_type_create(void const *source);

#endif
