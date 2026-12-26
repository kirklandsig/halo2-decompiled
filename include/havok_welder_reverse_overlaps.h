/* The contact welder tests a wrapped tree for overlaps when the caller supplies the tree first. */

#ifndef HAVOK_WELDER_REVERSE_OVERLAPS_H
#define HAVOK_WELDER_REVERSE_OVERLAPS_H

/* The tree query expects the unwrapped tree second. The child keeps the wrapper's key and placement, and
   the collector restores the caller's body order for each overlapping pair. It does not copy the
   caller's stop flag back to the tree query. */
void __cdecl havok_welder_reverse_penetrations(
	void const *wrapped_body, void const *other_body, void const *input, void *collector);

#endif
