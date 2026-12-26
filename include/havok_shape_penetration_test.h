/* Find how far two convex shapes penetrate, starting from support points in a common frame. */

#ifndef HAVOK_SHAPE_PENETRATION_TEST_H
#define HAVOK_SHAPE_PENETRATION_TEST_H

struct s_havok_penetration_transform;

/* The search updates the simplex and differences and writes direction, point and distance to penetration.
   Return 0 on success, 1 when the hull fills but still yields a contact, or 2 if growth stalls or 20 attempts fail. */
long __cdecl havok_shapes_compute_penetration(
	long first_shape, long second_shape, s_havok_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration);

#endif
