/* Closest points, casts and contacts of a box and a sphere, in that order. */

#ifndef HAVOK_BOX_SPHERE_CAST_H
#define HAVOK_BOX_SPHERE_CAST_H

/* Passes the contact of a box and a sphere to the collector, for a pair that has no agent. */
void __cdecl havok_box_sphere_closest_points(void const *a, void const *b, void const *input, void *collector);

/* Casts a box along the direction of the input against a sphere. The sides are swapped, so the direction
   is reversed too. The second collector may be null. */
void __cdecl havok_box_sphere_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
