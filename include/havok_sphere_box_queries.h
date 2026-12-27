/* Sphere and box queries report either a contact point or an overlapping pair. */

#ifndef HAVOK_SPHERE_BOX_QUERIES_H
#define HAVOK_SPHERE_BOX_QUERIES_H

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

/* Report a point on the rounded box with the signed gap in w. Outside the box, accept gaps up to
   and including the tolerance. With the centre on or inside the box, use the nearest face and skip the test. */
void __cdecl havok_sphere_box_closest_points(void const *sphere_body, void const *box_body, void const *input,
	void *collector);

/* Reports the pair if the sphere center is closer to the box than the sum of the sphere radius and the
   box rounding radius. Ignores the input tolerance. */
void __cdecl havok_sphere_box_penetrations(
	s_havok_sphere_box_body const *sphere_body, s_havok_sphere_box_body const *box_body, void const *input,
	c_havok_sphere_box_overlap_collector *collector);

#endif
