/* A multisphere penetrates a triangle if any sphere's centre lies closer to the triangle than the sum of
   their radii. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_PENETRATIONS_H
#define HAVOK_MULTISPHERE_TRIANGLE_PENETRATIONS_H

/* Report the pair once at the first overlap. The input tolerance is ignored. */
void __cdecl havok_multisphere_triangle_penetrations(
	void const *multisphere_body, void const *triangle_body, void const *input, void *collector);

#endif
