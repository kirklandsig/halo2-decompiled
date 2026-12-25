#ifndef HAVOK_COLLECTION_AGENT_H
#define HAVOK_COLLECTION_AGENT_H
// Havok keeps a collision agent for a shape collection and another shape between queries.
// It stores child agents by key so the collision filter can add or remove them individually.
#include <xmmintrin.h>
#include "havok_shape_list_agent.h"

// The collection can build a temporary child shape in this buffer.
struct s_havok_collection_child_buffer
{
	__m128 storage[16];
};

// Collections supply children by key. Queries use -1 to mark the end of the key sequence.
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

// Four entries fit inside the array. The high capacity bit marks storage the array must not free.
struct s_havok_keyed_agent_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_keyed_child_agent)
	s_havok_keyed_child_agent embedded[4];

	s_havok_keyed_agent_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}

	// The caller fills in the key and agent in the new slot.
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

// The collection is the first shape in the pair. Each child agent tests its own shape against the
// other body. All child agents share the contact manager passed to the constructor.
class c_havok_collection_agent : public c_havok_collection_agent_base
{
public:
	s_havok_keyed_agent_array children;

	// A key with no stored entry returns -1.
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
	// The optional start_collector receives closest points at the start of the path.
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, s_havok_collection_cast_query const *query, void *collector, void *start_collector);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, s_havok_collection_contact_output *contact_output);
	virtual void cleanup();
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context);
};

#endif
