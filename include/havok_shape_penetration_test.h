/* The timed penetration search starts from a simplex of support points and their pairwise differences in a
   common frame. */

#ifndef HAVOK_SHAPE_PENETRATION_TEST_H
#define HAVOK_SHAPE_PENETRATION_TEST_H

struct s_havok_penetration_transform;

/* The search writes the direction, point and distance to penetration. */
long __cdecl havok_shapes_compute_penetration(
	long first_shape, long second_shape, s_havok_penetration_transform const *transform,
	long initial_simplex, long point_differences, long penetration);

#endif
