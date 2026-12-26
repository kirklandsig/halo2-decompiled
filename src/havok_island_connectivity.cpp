// @flags /O2 /GL- /GX
// Actions, constraints and overlapping pairs link movable bodies in a simulation island. Fixed
// bodies never contribute links.
#include "havok_growable_array.h"

#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_array_unowned_flag 0x80000000
#define k_havok_action_body_inline_capacity 10

enum
{
	_havok_allocation_tag_array = 0x12
};

// id is the body's current index in the island's body array. The splitter uses it to index parents.
struct s_havok_island_connectivity_body
{
	char unknown0[0x40];
	bool fixed;
	char unknown41[0x58 - 0x41];
	long id;
};

struct s_havok_linked_body_indices
{
	long first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_body_connection_list, s_havok_linked_body_indices);

inline s_havok_linked_body_indices *havok_island_append_body_link(s_havok_body_connection_list *pairs)
{
	long const size = pairs->size;
	pairs->resize(size + 1);
	return &pairs->data[pairs->size - 1];
}

// The buffer holds ten body pointers inline. The high bit prevents release of the inline storage.
struct s_havok_action_body_buffer
{
	s_havok_island_connectivity_body **data;
	long size;
	long capacity_and_flags;
	s_havok_island_connectivity_body *embedded[k_havok_action_body_inline_capacity];

	s_havok_island_connectivity_body *at(long index) const { return data[index]; }
	s_havok_action_body_buffer()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag | k_havok_action_body_inline_capacity;
	}
	~s_havok_action_body_buffer()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_island_connectivity_body *),
				_havok_allocation_tag_array);
		}
	}
};

// An action supplies its bodies through the seventh virtual slot.
class c_havok_action_body_source
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void list_bodies(s_havok_action_body_buffer *bodies) {}
};

struct s_havok_connectivity_constraint
{
	char unknown0[0xc];
	s_havok_island_connectivity_body *first;
	s_havok_island_connectivity_body *second;
};

struct s_havok_overlap_link_endpoint
{
	char unknown0[0x10];
	s_havok_island_connectivity_body *body;
};

struct s_havok_island_overlap_link
{
	s_havok_overlap_link_endpoint *first;
	s_havok_overlap_link_endpoint *second;
	char unknown8[8];
};

class c_havok_island_connectivity
{
public:
	char unknown0[0x4c];
	c_havok_action_body_source **actions;
	long action_count;
	char unknown54[4];
	s_havok_connectivity_constraint **constraints;
	long constraints_used;
	char unknown60[8];
	s_havok_island_overlap_link *links;
	long link_count;

	long actions_used() const { return action_count; }
	void havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const;
};

// Each action links its first movable body to every other movable body it lists. This connects the
// entire set without listing every possible pair of body indices.
// @retail 0x317d90
void c_havok_island_connectivity::havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const
{
	pairs->size = 0;
	long i;
	{
		s_havok_action_body_buffer bodies;
		for (i = 0; i < actions_used(); i++)
		{
			bodies.size = 0;
			actions[i]->list_bodies(&bodies);
			long j = 0;
			long first = NONE;
			for (; first == NONE && j < bodies.size; j++)
			{
				if (!bodies.at(j)->fixed)
				{
					first = j;
				}
			}
			for (; j < bodies.size; j++)
			{
				if (!bodies.data[j]->fixed)
				{
					s_havok_linked_body_indices *pair = havok_island_append_body_link(pairs);
					pair->first = bodies.data[first]->id;
					pair->second = bodies.at(j)->id;
				}
			}
		}
	}
	for (i = 0; i < constraints_used; i++)
	{
		if (!constraints[i]->first->fixed && !constraints[i]->second->fixed)
		{
			s_havok_linked_body_indices *pair = havok_island_append_body_link(pairs);
			pair->first = constraints[i]->first->id;
			pair->second = constraints[i]->second->id;
		}
	}
	for (i = 0; i < link_count; i++)
	{
		s_havok_island_connectivity_body *first = links[i].first->body;
		s_havok_island_connectivity_body *second = links[i].second->body;
		if (!first->fixed && !second->fixed)
		{
			s_havok_linked_body_indices *pair = havok_island_append_body_link(pairs);
			pair->first = first->id;
			pair->second = second->id;
		}
	}
}
