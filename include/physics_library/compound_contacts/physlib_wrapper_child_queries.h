/* The welder's overlap query. It tests the other body against the tree of shapes inside a wrapper, a shape that
   holds one other shape. An agent is the object that finds the contacts of a pair of shapes. A welder is the agent
   for such a wrapped tree. It discards contacts that neighboring shapes in the tree hide. */

#ifndef PHYSLIB_WRAPPER_CHILD_QUERIES_H
#define PHYSLIB_WRAPPER_CHILD_QUERIES_H

/* Reports the children of the wrapped tree that overlap the other body. The search uses the other body's
   bounds in the tree's frame, expanded by the query tolerance. The tree finds the keys of the children
   whose bounds overlap this box. Each child whose key passes the collision filter gets an overlap test.
   The tree keeps the wrapper's placement and key. The collector can stop the search after any child test.
   Both bodies are s_physlib_child_query_body records (physlib_wrapped_shape_queries.h). The shape of wrapper_body is
   the wrapper. input starts as s_physlib_contact_query_input (physlib_query_transform.h). */
void __cdecl physlib_welder_query_penetrations(
	void const *other_body, void const *wrapper_body, void const *input, void *collector);

#endif
