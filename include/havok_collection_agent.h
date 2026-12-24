#ifndef HAVOK_COLLECTION_AGENT_H
#define HAVOK_COLLECTION_AGENT_H
// Havok (third-party physics library): a list of child objects, each kept
// with its key, for a shape that hands out its children by key (constructor
// 0x2ec680, refresh havok_collection_agent_update_filter).
#include <xmmintrin.h>
#include "havok_shape_list_agent.h"

// room for a child shape the collection builds on request
struct s_havok_collection_child_buffer
{
	__m128 storage[16];
};

// a shape holding children it hands out by key
class c_havok_keyed_shape_collection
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
	virtual long first_key() const { return 0; }
	virtual long next_key(long key) const { return 0; }
	virtual c_havok_child_dispatch_shape const *child(long key, s_havok_collection_child_buffer *buffer) const { return 0; }
};

struct s_havok_keyed_child_agent
{
	long key;
	c_havok_list_child_agent *child;
};

// an array that starts out in the room for four children held inside it
struct s_havok_keyed_agent_array
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_keyed_child_agent)
	s_havok_keyed_child_agent embedded[4];

	s_havok_keyed_agent_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	// a new last element, the array grown first when full
	s_havok_keyed_child_agent &added_slot()
	{
		if (size == (capacity_and_flags & 0x7fffffff))
		{
			havok_array_double_capacity(this, sizeof(s_havok_keyed_child_agent));
		}
		long const grown = size + 1;
		size = grown;
		return data[grown - 1];
	}
	s_havok_keyed_child_agent &last_slot()
	{
		return data[size - 1];
	}
	~s_havok_keyed_agent_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_keyed_child_agent), 0x12);
		}
	}
};

// the two sides of a query and what the queries fill in (havok_collection_agent_cleanup's file and
// 0x2ec820's)
struct s_havok_collection_query_side;
struct s_havok_early_out_collector;
struct s_havok_collection_contact_output;
struct s_havok_collection_cast_query;

// Retail's table 0x412b60 (verified at 0x412b60): the deleting destructor
// (0x2eca20), the four queries passed on to the object of every child
// (havok_collection_agent_penetrations, havok_collection_agent_closest_points, havok_collection_agent_linear_cast, havok_collection_agent_collect_contacts), the collection's shared release
// (havok_collection_agent_cleanup, also slot 5 of the multisphere agents' tables), the shared
// "not symmetric" answer (0x2fe820) and the refresh (havok_collection_agent_update_filter).
class c_havok_collection_agent : public c_havok_collection_agent_base
{
public:
	s_havok_keyed_agent_array children;

	// the index of the child kept with the key, or -1 (the count read once,
	// the children reached through the list)
	long index_of_key(long key) const
	{
		long const count = children.size;
		for (long i = 0; i < count; i++)
		{
			if (children.data[i].key == key)
			{
				return i;
			}
		}
		return -1;
	}

	c_havok_collection_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long arg_3);

	virtual void havok_collection_agent_penetrations(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, s_havok_early_out_collector *collector);
	virtual void havok_collection_agent_closest_points(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, void *arg_3);
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, s_havok_collection_cast_query const *arg_2, void *arg_3, void *arg_4);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, s_havok_collection_contact_output *arg_3);
	virtual void cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context);
};

#endif
