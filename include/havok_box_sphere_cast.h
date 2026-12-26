/* Closest points and linear casts for a box against a sphere, with the box first. */

#ifndef HAVOK_BOX_SPHERE_CAST_H
#define HAVOK_BOX_SPHERE_CAST_H

/* Reports a contact within tolerance. A sphere center inside the box always gives a contact. */
void __cdecl havok_box_sphere_closest_points(
	void const *box_body, void const *sphere_body, void const *input, void *collector);

/* Casts the sphere along the reversed path and restores box-first results. The optional second
   collector receives the contact at the start if it lies within tolerance. */
void __cdecl havok_box_sphere_linear_cast(
	void const *box_body, void const *sphere_body, void const *input, void *collector, void *second_collector);

#endif
