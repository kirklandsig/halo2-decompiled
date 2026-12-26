/* A list agent pairs each child of a shape list with the other body in a collision.
   Children that fail the filter share an empty agent so the indices still match the list. */

#ifndef HAVOK_SHAPE_LIST_AGENT_H
#define HAVOK_SHAPE_LIST_AGENT_H

#include "havok_agent_table.h"
#include "pair_agent_allocation.h"
#include "havok_growable_array.h"
#include "havok_sized_reference.h"

/* Each list entry holds a shape pointer and its collision filter key. A missing filter gives key zero. */
struct s_havok_list_child_entry
{
	long shape;
	long collision_filter;
};

/* The agent reads children directly from the list using child indices as keys. */
class c_havok_indexed_shape_list
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual long child_count() const { return 0; }

	long size_and_reference_count;
	long user_value;
	s_havok_list_child_entry *entries;
};

/* The list side supplies the placement shared by its children. */
struct s_havok_list_parent_body
{
	c_havok_indexed_shape_list const *shape;
	long key; /* NONE for a root body. */
	long placement;
};

/* Temporary s_havok_collidable_body view with the parent typed for list queries. */
struct s_havok_list_child_body
{
	long shape;
	long key;
	long placement;
	s_havok_list_parent_body const *parent;
};

/* The dispatcher calls type on both shapes to select a factory. */
struct c_havok_child_dispatch_shape
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

class c_havok_list_child_agent;
struct s_havok_list_agent_context;

typedef c_havok_list_child_agent *(__cdecl *s_havok_list_agent_factory)(s_havok_list_child_body const *child,
	c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long shared_contact_manager);

/* Both list factory tables start with the dispatcher header, contact factories and type masks.
   The query callbacks in havok_shape_list_agent_queries.cpp use their own child body types. */
struct s_havok_list_dispatcher_header
{
	char dispatcher_base[0xc];
	c_havok_referenced_object *shared[s_havok_collision_dispatcher::k_havok_response_type_count]
		[s_havok_collision_dispatcher::k_havok_response_type_count];
	unsigned long type_mask[s_havok_collision_dispatcher::k_havok_shape_type_count];
};

/* The dispatcher indexes factories by child type then partner type. */
struct s_havok_list_agent_dispatcher
{
	s_havok_list_dispatcher_header header;
	s_havok_list_agent_factory handlers[s_havok_collision_dispatcher::k_havok_shape_type_count]
		[s_havok_collision_dispatcher::k_havok_shape_type_count];
};

CHECK_OFFSET(s_havok_list_agent_dispatcher, handlers, 0x18c);
CHECK_SIZE(s_havok_list_agent_dispatcher, 0x118c);

/* The filter returns true for children that can collide with the other body. */
struct s_havok_list_filter_result
{
	bool value;
};

/* The list agent checks each child on creation and when the filter changes. */
class c_havok_list_child_filter
{
public:
	virtual s_havok_list_filter_result accept(s_havok_list_agent_context const *context,
		c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *parent,
		c_havok_indexed_shape_list const *shape, long index) = 0;
};

/* The query supplies both the child filter and the factories for accepted pairs. */
struct s_havok_list_agent_context
{
	s_havok_list_agent_dispatcher *dispatcher;
	c_havok_list_child_filter *filter;
};

/* The first four pointers fit inside the array object. The high capacity bit marks unowned storage. */
struct s_havok_list_child_agents
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(c_havok_list_child_agent *)
	c_havok_list_child_agent *embedded[k_havok_child_agent_capacity];

	s_havok_list_child_agents()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_havok_child_agent_inline_storage;
	}
	~s_havok_list_child_agents()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(c_havok_list_child_agent *),
				k_havok_array_block_tag);
		}
	}
};

/* The allocator records the block size. The agent leaves the reference count untouched. */
class c_havok_collection_agent_base : public c_sized_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_pair_agent_memory_class, s_havok_pair_agent_block,
		havok_pair_agent_free_block)

	long contact_manager;

	c_havok_collection_agent_base(long pair_contact_manager)
		: c_sized_reference_base(c_havok_referenced_object::preserve_reference()),
			contact_manager(pair_contact_manager) {}
};

struct s_havok_shape_list_side;
struct s_havok_shape_list_contact_array;
struct s_havok_shape_list_cast_query;
struct s_havok_shape_list_other_shape;
struct s_havok_shape_list_query_input;
struct s_havok_shape_list_child_side;

/* An overlap query stops when a child sets done. */
struct c_havok_shape_list_stop_collector
{
	virtual ~c_havok_shape_list_stop_collector() {}

	bool done;

	c_havok_shape_list_stop_collector() : done(false) {}
};

CHECK_OFFSET(c_havok_shape_list_stop_collector, done, 4);

// Slots 1 through 4 test penetrations, find closest points, cast the pair and collect contacts.
// Slot 5 cleans up the agent and slot 7 updates its filter.
class c_havok_list_child_agent
{
public:
	virtual void slot_0() {}
	virtual void query_1(s_havok_shape_list_child_side const *child, long b, long input,
		c_havok_shape_list_stop_collector *collector) {}
	virtual void query_2(s_havok_shape_list_child_side const *child, long b, long input, long collector) {}
	virtual void query_3(s_havok_shape_list_child_side const *child, long b, long input,
		long collector, long start) {}
	virtual void query_4(s_havok_shape_list_child_side const *child, long b, long input, long hits) {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void update(s_havok_shape_list_child_side const *child, s_havok_shape_list_other_shape **other,
		s_havok_shape_list_query_input const *context) {}
};

/* Swapped queries use this view of c_havok_shape_list_agent without its virtual base methods to match the original's code. */
struct c_havok_shape_list_swapped_view
{
	char unknown0[0xc];
	void *children;
	long count;
};

CHECK_OFFSET(c_havok_shape_list_swapped_view, children, 0xc);
CHECK_OFFSET(c_havok_shape_list_swapped_view, count, 0x10);

/* The list agent owns a slot per child. In the base methods description is the list body and other is
   its partner. The virtual signatures also serve the derived agent, which receives the list second. */
class c_havok_shape_list_agent : public
#ifdef HAVOK_SHAPE_LIST_SWAPPED
	c_havok_shape_list_swapped_view
#else
	c_havok_collection_agent_base
#endif
{
public:
#ifndef HAVOK_SHAPE_LIST_SWAPPED
	s_havok_list_child_agents children;

	/* Test children in order and check the collector's stop flag after each child.
	   The list-second agent forwards pairs without copying back the caller's stop flag. */
	virtual void get_penetrations(void const *description, s_havok_shape_list_side const *other,
		void const *input, void *collector);

	/* Forward all child hits to the same collector. */
	virtual void get_closest_points(void const *description, s_havok_shape_list_side const *other,
		void const *input, void *collector);

	/* Send initial hits to start_collector if supplied. */
	virtual void cast_pair(void const *description, s_havok_shape_list_side const *other,
		s_havok_shape_list_cast_query const *query, void *collector, void *start_collector);

	/* Append contacts from all children to hits. */
	virtual void process_contacts(void const *description, s_havok_shape_list_side const *other,
		void const *input, s_havok_shape_list_contact_array **hits);

	/* Release the child agents and destroy this agent. */
	virtual void cleanup();

	/* The base agent writes false. The list-second agent writes true. */
	virtual void is_swapped(bool *result);

	/* Create agents for newly accepted children and refresh continuing agents in place.
	   Release newly rejected agents and put the shared empty agent in their slots. */
	virtual void update_filter(s_havok_shape_list_other_shape **description, s_havok_shape_list_side const *other,
		s_havok_shape_list_query_input const *context);
#endif

	/* List-first implementations used by both orders. The description supplies the list and placement. */
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long other_body,
		long input, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long other_body,
		long input, long output_collector);
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long other, long query,
		long collector, long start_collector);
	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long other_body,
		long input, long hits);
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description,
		s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context);

	c_havok_shape_list_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other,
		s_havok_list_agent_context const *context, long pair_contact_manager);

	/* With the list second, swap the pair for the child query and return hits in the original order.
	   A cast reverses the displacement and converts both moving and initial hits back. */
	void havok_shape_list_agent_penetrations_swapped(long other_body, s_havok_shape_list_side const *description,
		long input, long output_collector);
	void havok_shape_list_agent_closest_points_swapped(long other_body,
		s_havok_shape_list_side const *description, long input, long output_collector);
	void havok_shape_list_agent_linear_cast_swapped(long other, s_havok_shape_list_side const *description,
		s_havok_shape_list_cast_query const *query, long collector, long start_collector);

	/* Reverse only the normals appended by this call. */
	void havok_shape_list_agent_collect_contacts_swapped(long other_body,
		s_havok_shape_list_side const *description, long input, s_havok_shape_list_contact_array **hits);

	/* Put the list first before checking its children against the other body. */
	void havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_other_shape **other,
		s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context);
};

/* Cleanup uses only the start of children and calls the deleting destructor through slot zero.
   The full agent above owns the array and its inline storage. */
class c_havok_shape_list_releasable_child;
class c_havok_shape_list_cleanup_view
{
public:
	virtual void slot0(int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
	long contact_manager;
	c_havok_shape_list_releasable_child **children;
	int child_count;

	void havok_shape_list_agent_cleanup();
};

#endif
