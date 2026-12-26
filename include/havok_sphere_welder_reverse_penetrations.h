/* The sphere welder tests the sphere against the wrapped collection's child tree. */

#ifndef HAVOK_SPHERE_WELDER_REVERSE_PENETRATIONS_H
#define HAVOK_SPHERE_WELDER_REVERSE_PENETRATIONS_H

/* Forward overlapping pairs with the collection side first. */
void __cdecl havok_sphere_welder_reverse_penetrations(
	void const *wrapped_body, void const *sphere_body, void const *input, void *collector);

#endif
