/* Havok tests the other body for overlap with the tree inside the wrapper. */

#ifndef HAVOK_WRAPPER_CHILD_QUERIES_H
#define HAVOK_WRAPPER_CHILD_QUERIES_H

/* The tree keeps the wrapper's placement and key. Test each child whose key passes the filter.
   The collector can stop the search after any child test. */
void __cdecl havok_welder_query_penetrations(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
