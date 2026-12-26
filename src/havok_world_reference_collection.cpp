// @flags /O2 /GL- /GX
// The world type descriptor uses this callback to collect the objects a world references.
// The list holds pointers only. Collecting them leaves their reference counts unchanged.
#include "havok_growable_array.h"
#include "havok_world_reference_collection.h"

struct s_havok_object_pointer_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(void *)

	s_havok_object_pointer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}

	// The high bit marks borrowed storage. The low 31 bits give the capacity in pointers.
	s_havok_object_pointer_array(void **elements, long count)
	{
		size = count;
		data = elements;
		capacity_and_flags = count | 0x80000000;
	}
	~s_havok_object_pointer_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			long const capacity = capacity_and_flags & 0x7fffffff;
			g_havok_block_allocator->release_block(data, capacity * sizeof(void *), 0x12);
		}
	}

	void havok_pointer_array_insert_range(long index, s_havok_object_pointer_array const *other);
	long count() const
	{
		return size;
	}
};

// Copying the tail from the end makes room for the new pointers without overwriting unread
// entries. Both lists keep their original order.
// @retail 0x30c650
void s_havok_object_pointer_array::havok_pointer_array_insert_range(long index, s_havok_object_pointer_array const *other)
{
	long count = other->size;
	long new_size = size + count;
	long tail = size - index;
	ensure_capacity(new_size);
	void **from = data + index;
	void **to = data + (count + index);
	long i;
	for (i = tail - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
	void *const *source = other->data;
	void **destination = data + index;
	for (i = count - 1; i >= 0; i--)
	{
		destination[i] = source[i];
	}
	size = new_size;
}

struct s_havok_enumerated_body
{
	long field_0;
	long field_4;
	long field_8;
	long collision_shape;
};

// Slot 8 gives the constraint kind. Contact constraints return 11.
class c_havok_enumerated_constraint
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
	virtual int slot_8() { return 0; }
};

struct s_havok_island_constraint_list
{
	void **data;
	long size;
	long capacity_and_flags;
};

struct s_havok_island_object_lists
{
	char field_0[0x3c];
	s_havok_object_pointer_array entities;
	long field_48;
	s_havok_object_pointer_array actions;
	// Each entry points to a c_havok_enumerated_constraint.
	s_havok_island_constraint_list constraints;
};

struct s_havok_world_island_list
{
	s_havok_island_object_lists **data;
	long size;
	long capacity_and_flags;
};

struct s_havok_world_reference_source
{
	long field_0;
	long field_4;
	s_havok_world_island_list active_islands;
	s_havok_world_island_list inactive_islands;
	long field_20;
	long field_24;
	long field_28;
	s_havok_island_object_lists *fixed_island;
	char field_30[0xd0 - 0x30];
	void *collision_filter;
	char field_d4[0x120 - 0xd4];
	void **query_volumes;
	long query_volume_count;
};

// The world creates a fixed body to anchor constraints. The fixed island must have at least one body.
// If the first body has no shape, the list drops it and fills the gap from the end before appending
// bodies from active and inactive islands.
// @retail 0x30ced0
static void __cdecl havok_world_collect_bodies(s_havok_world_reference_source const *owner, s_havok_object_pointer_array *out)
{
	if (owner->fixed_island)
	{
		out->havok_pointer_array_insert_range(0, &owner->fixed_island->entities);
	}
	if (((s_havok_enumerated_body *)out->data[0])->collision_shape == 0)
	{
		out->size--;
		out->data[0] = out->data[out->size];
	}
	s_havok_island_object_lists *const *island;
	for (island = owner->active_islands.data; island != owner->active_islands.data + owner->active_islands.size; island++)
	{
		out->havok_pointer_array_insert_range(out->size, &(*island)->entities);
	}
	for (island = owner->inactive_islands.data; island != owner->inactive_islands.data + owner->inactive_islands.size; island++)
	{
		out->havok_pointer_array_insert_range(out->size, &(*island)->entities);
	}
}

// Both active and inactive islands contribute constraints. The list excludes contacts.
// @retail 0x30cf70
static void __cdecl havok_world_collect_noncontact_constraints(s_havok_object_pointer_array *out, s_havok_world_reference_source const *owner)
{
	for (s_havok_island_object_lists *const *active_island = owner->active_islands.data;
		active_island != owner->active_islands.data + owner->active_islands.size;
		active_island++)
	{
		s_havok_island_constraint_list const *constraints = &(*active_island)->constraints;
		long constraint_count = constraints->size;
		for (long constraint_index = 0; constraint_index < constraint_count; constraint_index++)
		{
			if (((c_havok_enumerated_constraint *)constraints->data[constraint_index])->slot_8() != 11)
			{
				out->append_copy(constraints->data[constraint_index]);
			}
		}
	}
	for (s_havok_island_object_lists *const *inactive_island = owner->inactive_islands.data;
		inactive_island != owner->inactive_islands.data + owner->inactive_islands.size;
		inactive_island++)
	{
		s_havok_island_constraint_list const *constraints = &(*inactive_island)->constraints;
		long constraint_count = constraints->size;
		for (long constraint_index = 0; constraint_index < constraint_count; constraint_index++)
		{
			if (((c_havok_enumerated_constraint *)constraints->data[constraint_index])->slot_8() != 11)
			{
				out->append_copy(constraints->data[constraint_index]);
			}
		}
	}
}

// Actions follow island order, with active islands first. The fixed island contributes no actions.
// @retail 0x30d0c0
static void __cdecl havok_world_collect_actions(s_havok_world_reference_source const *owner, s_havok_object_pointer_array *out)
{
	s_havok_island_object_lists *const *island;
	for (island = owner->active_islands.data; island != owner->active_islands.data + owner->active_islands.size; island++)
	{
		out->havok_pointer_array_insert_range(out->size, &(*island)->actions);
	}
	for (island = owner->inactive_islands.data; island != owner->inactive_islands.data + owner->inactive_islands.size; island++)
	{
		out->havok_pointer_array_insert_range(out->size, &(*island)->actions);
	}
}

// The caller keeps any entries already in the list. Bodies come first, then query volumes,
// noncontact constraints, actions and the world's collision filter, if present.
// @retail 0x30d480
void __cdecl havok_world_collect_references(s_havok_world_reference_source const *owner, s_havok_object_pointer_array *out)
{
	{
		s_havok_object_pointer_array gathered;
		havok_world_collect_bodies(owner, &gathered);
		s_havok_object_pointer_array view(gathered.data, gathered.size);
		out->havok_pointer_array_insert_range(out->count(), &view);
	}
	if (owner->query_volume_count > 0)
	{
		s_havok_object_pointer_array view(owner->query_volumes, owner->query_volume_count);
		out->havok_pointer_array_insert_range(out->count(), &view);
	}
	{
		s_havok_object_pointer_array gathered;
		havok_world_collect_noncontact_constraints(&gathered, owner);
		s_havok_object_pointer_array view(gathered.data, gathered.size);
		out->havok_pointer_array_insert_range(out->count(), &view);
	}
	{
		s_havok_object_pointer_array gathered;
		havok_world_collect_actions(owner, &gathered);
		s_havok_object_pointer_array view(gathered.data, gathered.size);
		out->havok_pointer_array_insert_range(out->count(), &view);
	}
	void *last = owner->collision_filter;
	if (last)
	{
		out->append_copy(last);
	}
}
