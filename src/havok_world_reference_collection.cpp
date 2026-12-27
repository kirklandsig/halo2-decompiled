// @flags /O2 /GL- /GX
// The world type descriptor calls havok_world_collect_references, the last function here, to collect the
// objects a world references. The range insertion routine copies pointers. The next three functions
// gather the bodies, constraints and actions of the world's islands, the groups of bodies
// that it simulates together.
// Query volumes and the collision filter complete the list. Collecting them leaves their reference counts unchanged.
#include "havok_contact_constraints.h"
#include "havok_growable_array.h"
#include "havok_world_reference_collection.h"

struct s_havok_object_pointer_array
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(void *)

	s_havok_object_pointer_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}

	// Wraps the caller's array without copying it. The count gives both the size and
	// the capacity in pointers. The high bit marks borrowed storage in the capacity word.
	s_havok_object_pointer_array(void **elements, long count)
	{
		size = count;
		data = elements;
		capacity_and_flags = count | k_havok_array_unowned_flag;
	}
	~s_havok_object_pointer_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			long const capacity = capacity_and_flags & k_havok_array_capacity_mask;
			g_havok_block_allocator->release_block(data, capacity * sizeof(void *), k_havok_array_block_tag);
		}
	}

	void havok_pointer_array_insert_range(long index, s_havok_object_pointer_array const *other);
	long count() const
	{
		return size;
	}
};

// Inserts the pointers of the other list at index. Copying the tail from the end makes room for them
// without overwriting unread entries. Both lists keep their original order.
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
	long vtable;
	long size_and_reference_count;
	long world;
	long collision_shape;
};

// Slot 8 gives the constraint kind.
class c_havok_enumerated_constraint
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void runtime_slot() {}
	virtual void result_count_slot() {}
	virtual void valid_slot() {}
	virtual int kind() { return 0; }
};

struct s_havok_island_constraint_list
{
	void **data;
	long size;
	long capacity_and_flags;
};

struct s_havok_island_object_lists
{
	char unknown00[0x3c];
	s_havok_object_pointer_array entities;
	long inline_entity; // The entity list starts with this one slot as its storage.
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
	long vtable;
	long size_and_reference_count;
	s_havok_world_island_list active_islands;
	s_havok_world_island_list inactive_islands;
	void *pending_merges; // Pairs of bodies whose islands are waiting to be merged.
	long pending_merge_count;
	long pending_merge_capacity_and_flags;
	s_havok_island_object_lists *fixed_island;
	char unknown30[0xd0 - 0x30];
	void *collision_filter;
	char unknownd4[0x120 - 0xd4];
	void **query_volumes;
	long query_volume_count;
};

// Puts the bodies of the fixed island into the list, then those of the active and inactive islands.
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

// Puts the constraints of the active and inactive islands into the list, except the contacts.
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
			if (((c_havok_enumerated_constraint *)constraints->data[constraint_index])->kind() != _havok_constraint_kind_contact)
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
			if (((c_havok_enumerated_constraint *)constraints->data[constraint_index])->kind() != _havok_constraint_kind_contact)
			{
				out->append_copy(constraints->data[constraint_index]);
			}
		}
	}
}

// Puts the actions of the active islands into the list, then those of the inactive islands. An action is an
// object that an island calls in every step to work on its bodies. The fixed island contributes none.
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

// Appends the objects collected for the world type descriptor. The caller keeps any entries
// already in the list. Bodies come first, except for the first fixed body if it has no shape.
// Query volumes, noncontact constraints, actions and the world's collision filter follow.
// The filter is included only if present.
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
