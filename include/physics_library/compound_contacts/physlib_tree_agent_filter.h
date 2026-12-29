/* A tree agent checks each overlapping child against the collision filter. The collection supplies the
   child shape by key, and the dispatcher selects an agent for the pair of shape types when the filter
   accepts a new child. */

#ifndef PHYSLIB_TREE_AGENT_FILTER_H
#define PHYSLIB_TREE_AGENT_FILTER_H

#include <xmmintrin.h>
#include "physlib_dispatcher_views.h"
#include "physlib_tree_commands.h"

enum { k_physlib_tree_child_buffer_vectors = k_physlib_leaf_shape_buffer_size / sizeof(__m128) };

/* The collection can build a temporary child shape in this buffer. */
struct s_physlib_tree_child_buffer
{
	__m128 storage[k_physlib_tree_child_buffer_vectors];
};

/* The dispatcher reads the shape type when it needs a new child agent. */
struct s_physlib_tree_type_view
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long type() { return 0; }
};

/* The collection that holds a tree's children. The tree agent asks it for the shape of a child key when it
   creates an agent for the child and when the filter changes. */
struct s_physlib_tree_child_collection
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_ray_hits_slot() {}
	virtual void unused_child_count_slot() {}
	virtual void unused_first_key_slot() {}
	virtual void unused_next_key_slot() {}

	/* Returns the child shape for this key. The shape may occupy the caller's temporary buffer. */
	virtual s_physlib_tree_type_view const *child(long key, s_physlib_tree_child_buffer *buffer) const { return 0; }
};

/* This view serves two levels of wrapping. In a tree, inner points to the child collection.
   In a wrapper around a tree (_physlib_shape_type_child_wrapper), inner points to the tree itself.
   Against a convex shape, such a wrapper gets a welder, an agent that discards contacts hidden by
   contacts on neighboring children. */
struct s_physlib_tree_collection_wrapper
{
	char shape_base[0xc]; // Reference header and user value.
	void const *inner;
};

/* The parent body supplies the collection and world placement for the child test.
   placement holds the address of an s_physlib_query_placement (physlib_query_transform.h).
   A body's first field points to its shape. The filter and factory receive the other
   body's address as a pointer to that first field. */
struct s_physlib_tree_body_view
{
	s_physlib_tree_collection_wrapper const *shape;
	long key;
	long placement;
	s_physlib_tree_body_view const *parent;
};

/* During a filter update the child uses the tree body's placement.
   shape holds the address returned by the collection for this key. */
struct s_physlib_tree_child_body
{
	long shape;
	long key;
	long placement;
	s_physlib_tree_body_view const *parent;
};

struct s_physlib_tree_filter_context;

typedef long (__cdecl *s_physlib_tree_child_factory)(s_physlib_tree_type_view **other_body,
	s_physlib_tree_child_body const *child, s_physlib_tree_filter_context const *context, long contact_manager);

/* The other shape's type selects the row and the child's type selects the column.
   These are the creation handlers in s_physlib_collision_dispatcher::handler_tables[0]. */
struct s_physlib_tree_agent_dispatcher
{
	char dispatcher_header[k_dispatch_handler_offset];
	s_physlib_tree_child_factory handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

/* The filter returns true for a child that can collide with the other body. */
struct s_physlib_tree_filter_result
{
	bool value;
};

/* The filter checks the child key even if its agent already exists.
   When creating an entry the agent passes the child body. When updating the filter it passes the tree body. */
struct s_physlib_tree_child_filter
{
	virtual s_physlib_tree_filter_result accept(s_physlib_tree_filter_context const *context,
		s_physlib_tree_type_view **other_body, s_physlib_tree_body_view const *body,
		s_physlib_tree_child_collection const *collection, long key) = 0;
};

/* The first two fields of the query input, as in s_physlib_contact_query_input in physlib_query_transform.h.
   The pair supplies the same context for filtering and agent creation. */
struct s_physlib_tree_filter_context
{
	s_physlib_tree_agent_dispatcher *dispatcher;
	s_physlib_tree_child_filter *filter;
};

/* When the collision filter changes, the tree calls refresh on each accepted child's existing nonempty agent.
   If the filter rejects a child with a nonempty agent, the tree releases it and puts the shared empty agent
   in its place. A child that stays rejected keeps the empty agent. */
struct s_physlib_tree_child_agent
{
	virtual void unused_destructor_slot() {}
	virtual void unused_get_penetrations_slot() {}
	virtual void unused_get_closest_points_slot() {}
	virtual void unused_linear_cast_slot() {}
	virtual void unused_process_contacts_slot() {}
	virtual void release() {}
	virtual void unused_is_swapped_slot() {}
	virtual void refresh(s_physlib_tree_type_view **other_body, s_physlib_tree_child_body const *child,
		s_physlib_tree_filter_context const *context) {}
};

#endif
