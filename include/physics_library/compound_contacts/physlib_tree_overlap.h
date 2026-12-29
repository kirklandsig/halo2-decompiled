/* Penetration queries test a body against the children of a tree shape. */

#ifndef PHYSLIB_TREE_OVERLAP_H
#define PHYSLIB_TREE_OVERLAP_H

/* Tests the first body for penetration of nearby children and reports overlapping pairs to the collector.
   The first shape's bounds in the tree's frame select candidate keys. For each key that passes the filter,
   the dispatcher supplies a penetration test without creating a child agent. The collector can stop the search.
   Both bodies are s_physlib_child_query_body records (physlib_wrapped_shape_queries.h). input starts with the
   dispatcher, the filter and the tolerance, as in s_physlib_contact_query_input (physlib_query_transform.h). */
void __cdecl physlib_tree_query_penetrations(
	void const *other_body, void const *tree_body, void const *input, void *collector);

#endif
