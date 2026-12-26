/* Havok tests the other body for overlap with the tree inside the wrapper. */

#ifndef HAVOK_WRAPPER_CHILD_QUERIES_H
#define HAVOK_WRAPPER_CHILD_QUERIES_H

/* Report overlapping pairs that pass the query filter. The tree keeps the wrapper's placement and key. */
void __cdecl havok_welder_query_penetrations(
	void const *other_body, void const *wrapped_body, void const *input, void *collector);

#endif
