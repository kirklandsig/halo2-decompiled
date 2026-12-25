/* Overlap tests of a sphere and a box in either order, and the closest points of a box and a sphere. */

#ifndef HAVOK_BOX_SPHERE_QUERIES_H
#define HAVOK_BOX_SPHERE_QUERIES_H

struct s_havok_sphere_box_body;

/* The same test for a pair that has no agent. */
void __cdecl havok_box_sphere_penetrations(
	s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value);

#endif
