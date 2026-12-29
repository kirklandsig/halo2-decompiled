/* Overlap query for the contact welder when the wrapped tree comes first.
   A contact welder filters out contacts hidden by neighboring parts of a wrapped tree. */

#ifndef PHYSLIB_WELDER_REVERSE_OVERLAPS_H
#define PHYSLIB_WELDER_REVERSE_OVERLAPS_H

/* Tests the wrapped tree for overlap with the other body. The tree part comes first in each reported pair.
   The tree query takes the unwrapped tree second. That tree keeps the wrapper's key and placement.
   The collector restores the caller's body order. It does not copy the caller's stop flag back
   to the tree query, so the query goes on after the caller asks to stop. */
void __cdecl physlib_welder_reverse_penetrations(
	void const *wrapped_body, void const *other_body, void const *input, void *collector);

#endif
