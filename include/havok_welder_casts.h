/* The welder casts the first body against the tree inside the second body's wrapper. */

#ifndef HAVOK_WELDER_CASTS_H
#define HAVOK_WELDER_CASTS_H

/* The direct query filters parts along the path and selects a cast for each pair of shape kinds. */
void __cdecl havok_welder_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
