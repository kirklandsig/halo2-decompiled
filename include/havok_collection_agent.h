#ifndef HAVOK_COLLECTION_AGENT_H
#define HAVOK_COLLECTION_AGENT_H
// Havok (third-party physics library): the collision agent of a shape collection and another shape. An agent
// is what the library keeps for a pair of shapes from one query to the next; this one keeps an agent for each
// child of the collection.
#include <xmmintrin.h>
#include "havok_shape_list_agent.h"

// room for a child shape the collection builds on request
struct s_havok_collection_child_buffer
{
	__m128 storage[16];
};

// a shape collection, which hands out its children by key; next_key gives -1 after the last one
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

// an array of child agents with room for four inside it, which takes memory from the allocator only for more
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
	// adds an element at the end and returns it for the caller to fill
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

// The two sides of a query and what a query fills in. havok_collection_queries.cpp and
// havok_collection_swapped_agent.cpp define them.
struct s_havok_collection_query_side;
struct s_havok_early_out_collector;
struct s_havok_collection_contact_output;
struct s_havok_collection_cast_query;

// The agent for a shape collection as the first shape. It passes each query on to the agents of its children,
// with the child in place of the collection. manager is the contact manager that all of them share.
class c_havok_collection_agent : public c_havok_collection_agent_base
{
public:
	s_havok_keyed_agent_array children;

	// the index of the entry kept for the key, or -1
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

	c_havok_collection_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long manager);

	virtual void havok_collection_agent_penetrations(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, s_havok_early_out_collector *collector);
	virtual void havok_collection_agent_closest_points(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, void *collector);
	// start_collector may be 0; it takes the closest points at the start of the path
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, s_havok_collection_cast_query const *query, void *collector, void *start_collector);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, s_havok_collection_contact_output *contact_output);
	virtual void cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context);
};

#endif
