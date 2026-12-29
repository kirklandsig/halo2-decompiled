/* A list agent pairs each child of a shape list with the other body in a collision.
   Children that fail the filter share an empty agent so the indices still match the list.
   After the child records, filters and factories, c_physlib_shape_list_agent declares
   the queries for both orders of the body pair. */

#ifndef PHYSLIB_SHAPE_LIST_AGENT_H
#define PHYSLIB_SHAPE_LIST_AGENT_H

#include "physlib_agent_table.h"
#include "physlib_query_flags.h"
#include "pair_agent_allocation.h"
#include "physlib_growable_array.h"
#include "physlib_sized_reference.h"
#include "physlib_reference.h"

/* Each list entry holds a shape pointer and its collision filter key. A missing filter gives key zero. */
struct s_physlib_list_child_entry
{
	long shape;
	long collision_filter;
};

/* The agent reads children directly from the list using child indices as keys.
   Methods named unused in these views reserve the virtual slots the agent skips. */
class c_physlib_indexed_shape_list
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_hit_slot() {}
	virtual long child_count() const { return 0; }

	long size_and_reference_count;
	long user_value;
	s_physlib_list_child_entry *entries;
};

/* The list body and its children share a placement record.
   The world pose starts at offset 0x20 in that record. */
struct s_physlib_list_parent_body
{
	c_physlib_indexed_shape_list const *shape;
	long key; /* NONE for a root body. */
	long placement;
};

/* Temporary s_physlib_collidable_body view with the parent typed for list queries. */
struct s_physlib_list_child_body
{
	long shape;
	long key;
	long placement;
	s_physlib_list_parent_body const *parent;
};

/* The list agent calls type on both shapes to select a factory from the dispatcher's table. */
struct c_physlib_child_dispatch_shape
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long type() { return 0; }
};

class c_physlib_list_child_agent;
struct s_physlib_list_agent_context;

typedef c_physlib_list_child_agent *(__cdecl *s_physlib_list_agent_factory)(s_physlib_list_child_body const *child,
	c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context, long shared_contact_manager);

/* Two views of the dispatcher share this header, s_physlib_list_agent_dispatcher below and
   s_physlib_shape_list_create_table in physlib_shape_list_agent_queries.cpp.
   Their factory tables use different types for the child body. */
struct s_physlib_list_dispatcher_header
{
	char dispatcher_base[sizeof(c_physlib_dispatcher_base)];
	c_physlib_referenced_object *contact_factories[s_physlib_collision_dispatcher::k_physlib_response_type_count]
		[s_physlib_collision_dispatcher::k_physlib_response_type_count];
	unsigned long type_mask[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

/* The dispatcher indexes factories by child type then partner type. */
struct s_physlib_list_agent_dispatcher
{
	s_physlib_list_dispatcher_header header;
	s_physlib_list_agent_factory handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

CHECK_OFFSET(s_physlib_list_agent_dispatcher, handlers, 0x18c);
CHECK_SIZE(s_physlib_list_agent_dispatcher, 0x118c);

/* The filter returns true for children that can collide with the other body. */
struct s_physlib_list_filter_result
{
	bool value;
};

/* The list agent checks each child on creation and when the filter changes. */
class c_physlib_list_child_filter
{
public:
	virtual s_physlib_list_filter_result accept(s_physlib_list_agent_context const *context,
		c_physlib_child_dispatch_shape **other, s_physlib_list_parent_body const *parent,
		c_physlib_indexed_shape_list const *shape, long index) = 0;
};

/* The query supplies both the child filter and the factories for accepted pairs. */
struct s_physlib_list_agent_context
{
	s_physlib_list_agent_dispatcher *dispatcher;
	c_physlib_list_child_filter *filter;
};

/* The first four pointers fit inside the array object. The high capacity bit marks unowned storage. */
struct s_physlib_list_child_agents
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(c_physlib_list_child_agent *)
	c_physlib_list_child_agent *embedded[k_physlib_child_agent_capacity];

	s_physlib_list_child_agents()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_child_agent_inline_storage;
	}
	~s_physlib_list_child_agents()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(c_physlib_list_child_agent *),
				k_physlib_array_block_tag);
		}
	}
};

/* The common base of the agents for shape lists and shape collections. It keeps the contact manager
   that the child agents share.
   The allocator records the block size. The agent leaves the reference count untouched. */
class c_physlib_collection_agent_base : public c_sized_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)

	long contact_manager;

	c_physlib_collection_agent_base(long pair_contact_manager)
		: c_sized_reference_base(c_physlib_referenced_object::preserve_reference()),
			contact_manager(pair_contact_manager) {}
};

struct s_physlib_shape_list_body;
struct s_physlib_shape_list_contact_array;
struct s_physlib_shape_list_cast_query;
struct s_physlib_shape_list_dispatch_shape;
struct s_physlib_shape_list_query_input;

/* The list agent owns a slot per child. This class takes the list first.
   c_physlib_shape_list_agent_swapped in physlib_shape_list_registration.cpp takes it second.
   Both use the same virtual signatures, so update_filter casts the arguments back to the body
   types for that order.
   In physlib_shape_list_agent_queries.cpp, s_physlib_shape_list_body has the layout of
   s_physlib_list_parent_body and s_physlib_shape_list_query_input has the layout of
   s_physlib_list_agent_context. */
class c_physlib_shape_list_agent : public c_physlib_collection_agent_base
{
public:
	s_physlib_list_child_agents children;

	/* Test the children for overlap with the other body and report overlapping pairs in order.
	   Check the collector's stop flag after each child. When the list comes second, the agent
	   forwards the pairs without copying the caller's stop flag back to the child query. */
	virtual void get_penetrations(void const *list_body, s_physlib_shape_list_body const *other,
		void const *input, void *collector);

	/* Forward all child hits to the same collector. */
	virtual void get_closest_points(void const *list_body, s_physlib_shape_list_body const *other,
		void const *input, void *collector);

	/* Sweeps the children against the other body and sends hits along the path to collector.
	   Send initial hits to start_collector if supplied. */
	virtual void cast_pair(void const *list_body, s_physlib_shape_list_body const *other,
		s_physlib_shape_list_cast_query const *query, void *collector, void *start_collector);

	/* Append contacts from all children to hits. */
	virtual void process_contacts(void const *list_body, s_physlib_shape_list_body const *other,
		void const *input, s_physlib_shape_list_contact_array **hits);

	/* Release the child agents and destroy this agent. */
	virtual void cleanup();

	/* Write true if the agent receives the list as the second body.
	   The base agent receives it first and writes false. */
	virtual void is_swapped(bool *result);

	/* Create agents for newly accepted children and refresh continuing agents in place.
	   Release newly rejected agents and put the shared empty agent in their slots. */
	virtual void update_filter(s_physlib_shape_list_dispatch_shape **list_body, s_physlib_shape_list_body const *other,
		s_physlib_shape_list_query_input const *context);

	/* Run the child queries and update the filter with the list first, for either order of the pair.
	   The list body supplies the shape and placement. The long arguments carry addresses
	   of the other body, the query input, the collectors or the contact array pointer. */
	void physlib_shape_list_agent_penetrations(s_physlib_shape_list_body const *list_body, long other_body,
		long input, c_physlib_shape_list_stop_collector *collector);
	void physlib_shape_list_agent_closest_points(s_physlib_shape_list_body const *list_body, long other_body,
		long input, long output_collector);
	void physlib_shape_list_agent_linear_cast(s_physlib_shape_list_body const *list_body, long other, long query,
		long collector, long start_collector);
	void physlib_shape_list_agent_collect_contacts(s_physlib_shape_list_body const *list_body, long other_body,
		long input, long hits);
	void physlib_shape_list_agent_update_filter(s_physlib_shape_list_body const *list_body,
		s_physlib_shape_list_dispatch_shape **other, s_physlib_shape_list_query_input const *context);

	c_physlib_shape_list_agent(s_physlib_list_parent_body const *list_body, c_physlib_child_dispatch_shape **other,
		s_physlib_list_agent_context const *context, long pair_contact_manager);

	/* Test for overlap, find closest points or cast the pair when the list comes second.
	   Swap the bodies for the child query and return hits in the caller's original order.
	   A cast reverses the displacement and converts both moving and initial hits back. */
	void physlib_shape_list_agent_penetrations_swapped(long other_body, s_physlib_shape_list_body const *list_body,
		long input, long output_collector);
	void physlib_shape_list_agent_closest_points_swapped(long other_body,
		s_physlib_shape_list_body const *list_body, long input, long output_collector);
	void physlib_shape_list_agent_linear_cast_swapped(long other, s_physlib_shape_list_body const *list_body,
		s_physlib_shape_list_cast_query const *query, long collector, long start_collector);

	/* Append contacts between the list's children and the other body.
	   Reverse only the normals appended by this call. */
	void physlib_shape_list_agent_collect_contacts_swapped(long other_body,
		s_physlib_shape_list_body const *list_body, long input, s_physlib_shape_list_contact_array **hits);

	/* Put the list first before checking its children against the other body. */
	void physlib_shape_list_agent_update_filter_swapped(s_physlib_shape_list_dispatch_shape **other,
		s_physlib_shape_list_body const *list_body, s_physlib_shape_list_query_input const *context);
};

/* Cleanup uses only the start of children and calls the deleting destructor through slot zero.
   The full agent above owns the array and its inline storage. */
class c_physlib_shape_list_releasable_child;
class c_physlib_shape_list_cleanup_view
{
public:
	virtual void deleting_destructor(int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
	long contact_manager;
	c_physlib_shape_list_releasable_child **children;
	int child_count;

	void physlib_shape_list_agent_cleanup();
};

#endif
