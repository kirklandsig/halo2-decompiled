/* Sphere and box queries report either a contact point or an overlapping pair. */

#ifndef HAVOK_SPHERE_BOX_QUERIES_H
#define HAVOK_SPHERE_BOX_QUERIES_H

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

void __cdecl havok_sphere_box_closest_points(void const *a, void const *b, void const *input, void *collector);

/* The distance from the centre to the box must be less than the sum of the sphere and rounding radii. */
void __cdecl havok_sphere_box_penetrations(
	s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input,
	c_havok_sphere_box_overlap_collector *collector);

#endif
