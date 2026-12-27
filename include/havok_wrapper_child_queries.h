/* Havok tests the other body for overlap with the tree inside the wrapper.
   A welder is the collision agent for this wrapped tree. It discards contacts with the other body
   that neighboring shapes in the tree hide. */

#ifndef HAVOK_WRAPPER_CHILD_QUERIES_H
#define HAVOK_WRAPPER_CHILD_QUERIES_H

/* Reports the children of the wrapped tree that overlap the other body. The search uses the other body's
   bounds in the tree's frame, expanded by the query tolerance. The tree finds the keys of the children
   whose bounds overlap this box. Each child whose key passes the collision filter gets an overlap test.
   The tree keeps the wrapper's placement and key. The collector can stop the search after any child test. */
void __cdecl havok_welder_query_penetrations(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
