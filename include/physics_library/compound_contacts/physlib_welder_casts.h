/* Casts the first body against the tree inside the second body's wrapper, for pairs that a contact welder
   handles. A contact welder discards contacts hidden by neighboring parts of a wrapped tree when it
   updates contacts. This cast unwraps the tree and searches it like any other. */

#ifndef PHYSLIB_WELDER_CASTS_H
#define PHYSLIB_WELDER_CASTS_H

/* Casts the first body against the wrapped tree and reports hits to the collector.
   The tree inherits the wrapper's placement and key. Each part along the path that passes the filter
   gets its own key and cast. The optional start collector receives contacts at the starting position. */
void __cdecl physlib_welder_linear_cast(
	void const *other_body, void const *wrapped_body, void const *input, void *collector, void *start_collector);

#endif
