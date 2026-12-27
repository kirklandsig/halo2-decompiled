/* Havok tests the other body for overlap with the tree inside the wrapper.
   A welder is the collision agent for this wrapped tree. It filters contacts between neighboring shapes. */

#ifndef HAVOK_WRAPPER_CHILD_QUERIES_H
#define HAVOK_WRAPPER_CHILD_QUERIES_H

/* Reports the children of the wrapped tree that overlap the other body. The tree finds the keys of the
   children whose bounds overlap that body's bounds. Those whose key passes the collision filter are tested.
   The tree keeps the wrapper's placement and key. The collector can stop the search after any child test. */
void __cdecl havok_welder_query_penetrations(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
