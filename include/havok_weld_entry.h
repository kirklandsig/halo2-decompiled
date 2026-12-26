/* The convex welder compares contacts in the container's coordinates to discard those hidden by other
   parts. */

#ifndef HAVOK_WELD_ENTRY_H
#define HAVOK_WELD_ENTRY_H

#include <xmmintrin.h>

/* The welder keeps one entry per convex pair it tests. Even a miss needs an entry so the welder
   can refresh the part's old contacts. The copy stores the floats and pointers of
   s_havok_weld_candidate as words. Check has_contact before using the surface. */
struct s_havok_weld_entry_block
{
	__m128 local_normal;
	__m128 local_point_a;
	/* local_point_a and local_point_b are in their respective bodies' local frames. Both scalars hold float bits.
	   The contact weight runs from 0 at local_point_b to 1 at local_point_a after conversion to world space. */
	long distance;
	long weight;
	__m128 local_point_b;
	__m128 world_normal;
	/* The first three components locate the contact on the child. The fourth holds the separation. */
	__m128 surface_point;
	/* The world normal rotated into the container's frame. */
	__m128 surface_direction;
	/* Pointers to the part agent and its child shape. Copies share both objects. */
	long agent;
	long child_geometry;
	long shape_key;
	/* Only a vertex or edge contact on the child can be culled. */
	bool is_weldable;
	bool has_contact;

	/* Copy the geometry and flags without acquiring new references. */
	s_havok_weld_entry_block(s_havok_weld_entry_block const &other);
};

#endif
