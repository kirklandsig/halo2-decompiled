/* A multisphere penetrates a triangle if any sphere's center lies closer to the triangle than the sum of
   their radii. */

#ifndef PHYSLIB_MULTISPHERE_TRIANGLE_PENETRATIONS_H
#define PHYSLIB_MULTISPHERE_TRIANGLE_PENETRATIONS_H

/* Report the pair once at the first overlap. The input tolerance is ignored. */
void __cdecl physlib_multisphere_triangle_penetrations(
	void const *multisphere_body, void const *triangle_body, void const *input, void *collector);

#endif
