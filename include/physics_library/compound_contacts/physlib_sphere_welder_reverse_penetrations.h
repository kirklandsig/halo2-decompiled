/* Overlap test when a wrapped shape collection comes before a sphere. The sphere welder is the collision
   agent for this pair that filters redundant contacts between neighboring shapes. This query works without
   that agent. It tests the sphere against the wrapped collection's child tree. */

#ifndef PHYSLIB_SPHERE_WELDER_REVERSE_PENETRATIONS_H
#define PHYSLIB_SPHERE_WELDER_REVERSE_PENETRATIONS_H

/* Reports overlapping pairs with the collection side first.
   The reversed collector does not copy back the caller's stop flag, so the search continues. */
void __cdecl physlib_sphere_welder_reverse_penetrations(
	void const *wrapped_body, void const *sphere_body, void const *input, void *collector);

#endif
