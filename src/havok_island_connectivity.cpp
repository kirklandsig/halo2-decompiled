// @flags /O2 /GL- /GX
// Builds the list of body index pairs that tells the splitter which bodies must stay together.
// A simulation island groups bodies that advance together. An action updates one or more bodies each step.
// Actions, constraints such as joints and overlapping pairs link movable bodies. Fixed bodies never contribute links.
#include "havok_growable_array.h"
#include "havok_island_groups.h"

#define k_havok_action_body_inline_capacity 10

// The body's index in the island's body array also selects its entry in the splitter's parent table.
struct s_havok_island_connectivity_body
{
	char unknown0[0x40];
	bool fixed;
	char unknown41[0x58 - 0x41];
	long index_in_island;
};

struct s_havok_linked_body_indices
{
	long first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_body_connection_list, s_havok_linked_body_indices);

// Adds one link and returns the slot for its two body indices.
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
				k_havok_array_block_tag);
		}
	}
};

// The first five slots are unused here. Integration applies the action through slot 5.
// The split check asks for the bodies through the next slot.
class c_havok_action_body_source
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void apply_action_slot() {}
	virtual void list_bodies(s_havok_action_body_buffer *bodies) {}
};

struct s_havok_connectivity_constraint
{
	char unknown0[0xc];
	s_havok_island_connectivity_body *first;
	s_havok_island_connectivity_body *second;
};

// Each side of an overlapping pair points to the broad phase handle inside a collidable.
// The pointer to the body that owns the collidable lies 16 bytes past the start of the handle.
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

// Lists the pairs of movable bodies connected by actions, constraints or overlaps for the island split check.
// Each action links its first movable body to every other movable body it lists, connecting the entire set
// without listing every possible pair of body indices.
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
			// The first movable body anchors the action's links.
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
					pair->first = bodies.data[first]->index_in_island;
					pair->second = bodies.at(j)->index_in_island;
				}
			}
		}
	}
	// A constraint links its bodies only if both can move.
	for (i = 0; i < constraints_used; i++)
	{
		if (!constraints[i]->first->fixed && !constraints[i]->second->fixed)
		{
			s_havok_linked_body_indices *pair = havok_island_append_body_link(pairs);
			pair->first = constraints[i]->first->index_in_island;
			pair->second = constraints[i]->second->index_in_island;
		}
	}
	// Overlapping bodies can share an island without a constraint.
	for (i = 0; i < link_count; i++)
	{
		s_havok_island_connectivity_body *first = links[i].first->body;
		s_havok_island_connectivity_body *second = links[i].second->body;
		if (!first->fixed && !second->fixed)
		{
			s_havok_linked_body_indices *pair = havok_island_append_body_link(pairs);
			pair->first = first->index_in_island;
			pair->second = second->index_in_island;
		}
	}
}
