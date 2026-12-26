/* Sphere and triangle overlap tests work in the triangle's local frame. */

#ifndef HAVOK_SPHERE_TRIANGLE_PENETRATIONS_H
#define HAVOK_SPHERE_TRIANGLE_PENETRATIONS_H

/* Report the pair if the centre is closer to the triangle than the sum of both radii. Ignore the input tolerance. */
void __cdecl havok_sphere_triangle_penetrations(
	void const *sphere_body, void const *triangle_body, void const *input, void *collector);

#endif
