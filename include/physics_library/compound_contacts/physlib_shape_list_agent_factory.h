/* The factory creates a collision agent for a shape list paired with another shape. */

#ifndef PHYSLIB_SHAPE_LIST_AGENT_FACTORY_H
#define PHYSLIB_SHAPE_LIST_AGENT_FACTORY_H

class c_physlib_collection_agent_base;
struct s_physlib_list_parent_body;
struct c_physlib_child_dispatch_shape;
struct s_physlib_list_agent_context;

/* Create and return the agent for a pair whose first body holds the list. other points to the partner body's
   shape pointer. For each child the filter accepts, the list agent calls the child agent factory
   with the pair's contact manager. Rejected children share the empty agent. */
c_physlib_collection_agent_base *__cdecl physlib_shape_list_agent_create(
	s_physlib_list_parent_body const *list_body, c_physlib_child_dispatch_shape **other,
	s_physlib_list_agent_context const *context, long shared_contact_manager);

#endif
