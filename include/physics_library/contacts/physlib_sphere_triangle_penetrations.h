/* Sphere and triangle overlap tests work in the triangle's local frame. */

#ifndef PHYSLIB_SPHERE_TRIANGLE_PENETRATIONS_H
#define PHYSLIB_SPHERE_TRIANGLE_PENETRATIONS_H

/* Report the pair if the center is closer to the triangle than the sum of both radii. Ignore the input tolerance. */
void __cdecl physlib_sphere_triangle_penetrations(
	void const *sphere_body, void const *triangle_body, void const *input, void *collector);

#endif
