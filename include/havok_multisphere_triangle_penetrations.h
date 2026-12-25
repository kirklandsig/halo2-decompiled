/* A multisphere penetrates a triangle if any sphere's centre lies closer to the triangle than the sum of
   their radii. */

#ifndef HAVOK_MULTISPHERE_TRIANGLE_PENETRATIONS_H
#define HAVOK_MULTISPHERE_TRIANGLE_PENETRATIONS_H

/* Without an agent, the query computes the terms from the local corners before testing the pair. */
void __cdecl havok_multisphere_triangle_penetrations(
	void const *a_, void const *b_, void const *input, void *collector);

#endif
