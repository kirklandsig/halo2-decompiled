// A list agent pairs each child of a shape list with the other body in a collision.
// Children that fail the filter share an empty agent so the indices still match the list.

#ifndef HAVOK_SHAPE_LIST_AGENT_H
#define HAVOK_SHAPE_LIST_AGENT_H
#include "pair_agent_allocation.h"
#include "havok_growable_array.h"
#include "havok_sized_reference.h"

struct s_havok_list_child_entry
{
	long key;
	long value;
};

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

	long field_4;
	long field_8;
	s_havok_list_child_entry *entries;
};

struct s_havok_list_parent_body
{
	c_havok_indexed_shape_list const *shape;
	long field_4;
	long placement;
};

// The key field holds the child shape pointer. The index serves as the child's key in the list.
struct s_havok_list_child_body
{
	long key;
	long index;
	long placement;
	s_havok_list_parent_body const *parent;
};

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

typedef c_havok_list_child_agent *(__cdecl *s_havok_list_agent_factory)(s_havok_list_child_body const *child, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long shared_contact_manager);

struct s_havok_list_agent_dispatcher
{
	char unknown0[0x18c];
	s_havok_list_agent_factory handlers[1][32];
};

struct s_havok_list_filter_result
{
	bool value;
};

class c_havok_list_child_filter
{
public:
	virtual s_havok_list_filter_result accept(s_havok_list_agent_context const *context, c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *parent, c_havok_indexed_shape_list const *shape, long index) = 0;
};

struct s_havok_list_agent_context
{
	s_havok_list_agent_dispatcher *dispatcher;
	c_havok_list_child_filter *filter;
};

// The first four pointers fit inside the array object. The high capacity bit marks unowned storage.
struct s_havok_list_child_agents
{
	ELEMENTS_2D91D0_MEMBERS(c_havok_list_child_agent *)
	c_havok_list_child_agent *embedded[4];

	s_havok_list_child_agents()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~s_havok_list_child_agents()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(c_havok_list_child_agent *), 0x12);
		}
	}
};

// The allocator records the block size. The agent leaves the reference count untouched.
class c_havok_collection_agent_base : public c_sized_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)

	long contact_manager;

	c_havok_collection_agent_base(long field_8_) : c_sized_reference_base(c_havok_referenced_object::preserve_reference()), contact_manager(field_8_) {}
};

struct s_havok_shape_list_side;
struct s_havok_shape_list_contact_array;
struct s_havok_shape_list_cast_query;
struct c_havok_shape_list_stop_collector;
struct s_havok_shape_list_cast_query;
struct s_havok_shape_list_other_shape;
struct s_havok_shape_list_query_input;

class c_havok_shape_list_agent : public c_havok_collection_agent_base
{
public:
	s_havok_list_child_agents children;

	virtual void get_penetrations(void const *a, s_havok_shape_list_side const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, s_havok_shape_list_side const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, s_havok_shape_list_side const *b, s_havok_shape_list_cast_query const *query, void *collector, void *start);
	virtual void process_contacts(void const *a, s_havok_shape_list_side const *b, void const *input, s_havok_shape_list_contact_array **hits);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_shape_list_other_shape **a, s_havok_shape_list_side const *b, s_havok_shape_list_query_input const *context);

	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *a, long b, long input, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *a, long b, long input, long collector);
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *a, long b, long input, long collector, long start);
	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *a, long b, long input, long hits);
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *a, s_havok_shape_list_other_shape **b, s_havok_shape_list_query_input const *context);


	c_havok_shape_list_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long shared_contact_manager);

	// These queries handle pairs where the list is the second body.
	void havok_shape_list_agent_penetrations_swapped(long other, s_havok_shape_list_side const *description, long input, long collector);
	void havok_shape_list_agent_closest_points_swapped(long other, s_havok_shape_list_side const *description, long input, long collector);
	void havok_shape_list_agent_linear_cast_swapped(long other, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query, long collector, long start);
	void havok_shape_list_agent_collect_contacts_swapped(long other, s_havok_shape_list_side const *description, long input, s_havok_shape_list_contact_array **hits);
	void havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context);
};

#endif
