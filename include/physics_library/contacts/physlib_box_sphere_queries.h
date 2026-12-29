/* Testing a box and a sphere for overlap without a persistent collision agent. */

#ifndef PHYSLIB_BOX_SPHERE_QUERIES_H
#define PHYSLIB_BOX_SPHERE_QUERIES_H

struct s_physlib_sphere_box_body;

/* Reports the pair in box-first order when the center is closer to the box than the sum of the
   sphere and rounding radii. Tangency does not count. The test ignores input. */
void __cdecl physlib_box_sphere_penetrations(
	s_physlib_sphere_box_body const *box_body, s_physlib_sphere_box_body const *sphere_body, void const *input,
	long collector_address);

#endif
