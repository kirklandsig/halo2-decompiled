// @flags /O2 /GL- /GX
// Havok (third-party physics library): listing the pairs of ids of bodies
// that are joined: the bodies each joining object lists, paired with the
// first movable one; each constraint's two bodies; and each linked pair's two
// bodies; in every case only when both bodies are movable.
#include "growable_array_2d91d0.h"

// a body: whether it is fixed, and its id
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

ELEMENTS_2D91D0(s_havok_body_connection_list, s_havok_linked_body_indices);

// room for one more pair at the end
inline s_havok_linked_body_indices *havok_island_append_body_link(s_havok_body_connection_list *pairs)
{
	long const size = pairs->size;
	pairs->resize(size + 1);
	return &pairs->data[pairs->size - 1];
}

// a list of bodies that starts out in the room for ten held inside it
struct s_havok_action_body_buffer
{
	s_havok_island_connectivity_body **data;
	long size;
	long capacity_and_flags;
	s_havok_island_connectivity_body *embedded[10];

	s_havok_island_connectivity_body *at(long index) const { return data[index]; }
	s_havok_action_body_buffer()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x8000000a;
	}
	~s_havok_action_body_buffer()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_connectivity_body *), 0x12);
		}
	}
};

// an object joining bodies, which lists them through its seventh slot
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
	c_havok_action_body_source **joints;
	long joint_count;
	char unknown54[4];
	s_havok_connectivity_constraint **constraints;
	long constraints_used;
	char unknown60[8];
	s_havok_island_overlap_link *links;
	long link_count;

	long joints_used() const { return joint_count; }
	void havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const;
};

// Lists index pairs of movable bodies joined by an action, a constraint or a collision pair.
// @retail 0x317d90
void c_havok_island_connectivity::havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const
{
	pairs->size = 0;
	long i;
	{
		s_havok_action_body_buffer bodies;
		for (i = 0; i < joints_used(); i++)
		{
			bodies.size = 0;
			joints[i]->list_bodies(&bodies);
			long j = 0;
			long first = -1;
			for (; first == -1 && j < bodies.size; j++)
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
