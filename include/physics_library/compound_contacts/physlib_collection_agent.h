/* Declares the collision agent for a shape collection and another shape.
   An agent tests one pair of shapes and manages its contacts. A collection groups several child
   shapes in one body. This agent keeps child agents that test the children against the other body.
   Each child has a key so a filter change can add or remove just that child's agent. */

#ifndef PHYSLIB_COLLECTION_AGENT_H
#define PHYSLIB_COLLECTION_AGENT_H

#include "physlib_keyed_child_agent.h"
#include <xmmintrin.h>
#include "physlib_shape_list_agent.h"

enum
{
	k_physlib_collection_child_buffer_vectors = 16
};

/* The collection can build a temporary child shape in this buffer. */
struct s_physlib_collection_child_buffer
{
	__m128 storage[k_physlib_collection_child_buffer_vectors];
};

/* Collections supply children by key. Queries use -1 to mark the end of the key sequence.
   The first ten slots follow c_shape_query_base in shape_query_base.h.
   The collection's own operations begin with child_count. */
class c_physlib_keyed_shape_collection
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
	virtual long first_key() const { return 0; }
	virtual long next_key(long key) const { return 0; }
	virtual c_physlib_child_dispatch_shape const *child(long key, s_physlib_collection_child_buffer *buffer) const
	{
		return 0;
	}
};

/* Four entries fit inside the array. The high capacity bit marks storage the array must not free. */
struct s_physlib_keyed_agent_array
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(s_physlib_keyed_child_agent)
	s_physlib_keyed_child_agent embedded[k_physlib_child_agent_capacity];

	s_physlib_keyed_agent_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_child_agent_inline_storage;
	}

	/* Appends a slot and returns a reference to it. The caller fills in the key and agent. */
	s_physlib_keyed_child_agent &added_slot()
	{
		if (size == (capacity_and_flags & k_physlib_array_capacity_mask))
		{
			physlib_array_double_capacity(this, sizeof(s_physlib_keyed_child_agent));
		}
		long const grown = size + 1;
		size = grown;
		return data[grown - 1];
	}

	s_physlib_keyed_child_agent &last_slot()
	{
		return data[size - 1];
	}

	~s_physlib_keyed_agent_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_keyed_child_agent),
				k_physlib_array_block_tag);
		}
	}
};

/* physlib_collection_queries.cpp defines the query sides and penetration collector.
   physlib_collection_swapped_agent.cpp defines the cast input. */
struct s_physlib_collection_query_side;
struct s_physlib_early_out_collector;
struct s_physlib_collision_output;
struct s_physlib_collection_cast_query;

/* The collection is the first shape in the pair. Each child agent tests its own shape against the
   other body. All child agents share the contact manager passed to the constructor. */
class c_physlib_collection_agent : public c_physlib_collection_agent_base
{
public:
	s_physlib_keyed_agent_array children;

	/* Returns the child's array index, or NONE if the agent has no entry for this key. */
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
		return NONE;
	}

	/* Builds a list of agents for children that pass the collision filter.
	   The parameter other points to the opposing body. Its first word is the shape pointer.
	   An accepted child is left out if the dispatcher returns no agent. */
	c_physlib_collection_agent(s_physlib_list_parent_body const *collection_body,
		c_physlib_child_dispatch_shape **other,
		s_physlib_list_agent_context const *context, long shared_contact_manager);

	/* Tests the stored children for penetration against the other body.
	   Stops as soon as the collector signals early_out. */
	virtual void physlib_collection_agent_penetrations(s_physlib_collection_query_side const *body,
		s_physlib_collection_query_side const *other, void const *input, s_physlib_early_out_collector *collector);

	/* Sends the closest points from every stored child agent to the same collector. */
	virtual void physlib_collection_agent_closest_points(s_physlib_collection_query_side const *body,
		s_physlib_collection_query_side const *other, void const *input, void *collector);

	/* Casts the collection against the other body along a straight path, but tests only the
	   first stored child. As in the original, it does so once per stored entry and never moves
	   on to the next one. The optional start_collector gets
	   closest points at the start of the path. */
	virtual void physlib_collection_agent_linear_cast(s_physlib_collection_query_side const *body,
		s_physlib_collection_query_side const *other, s_physlib_collection_cast_query const *query,
		void *collector, void *start_collector);

	/* Appends contacts from every stored child agent to contact_output. */
	virtual void physlib_collection_agent_collect_contacts(s_physlib_collection_query_side const *body,
		s_physlib_collection_query_side const *other, void const *input,
		s_physlib_collision_output *contact_output);

	/* Releases the child agents and destroys the collection agent. */
	virtual void cleanup();
	virtual void is_swapped(bool *result) { *result = false; }

	/* Brings the child agents into line with the collision filter.
	   Refreshes accepted agents and adds missing entries even if the factory returns null.
	   Removing a rejected key moves the last entry into its place. */
	virtual void physlib_collection_agent_update_filter(s_physlib_list_parent_body const *collection_body,
		c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context);
};

#endif
