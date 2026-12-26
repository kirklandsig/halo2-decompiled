/* The welder casts the first body against the tree inside the second body's wrapper. */

#ifndef HAVOK_WELDER_CASTS_H
#define HAVOK_WELDER_CASTS_H

/* Test the parts along the path using the wrapper's placement and key. The optional start collector
   receives contacts at the starting position. */
void __cdecl havok_welder_linear_cast(
	void const *other_body, void const *wrapped_body, void const *input, void *collector, void *start_collector);

#endif
