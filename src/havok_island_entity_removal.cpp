// @flags /O2 /GL-
// An island groups bodies for the physics solver. A constraint links two bodies, for example at a joint.
// Removing an entity or constraint updates the simulation island's storage requirements and marks
// the island for a split check.
#include "havok_referenced_objects.h"
#include "havok_simulation_island.h"
#include "havok_island_membership.h"
#include "havok_reference.h"

class c_havok_entity_size_provider
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual long output_size() { return 0; }
};

// This view of c_havok_indexed_island_entity uses the reference-counted base to match the original's code.
class c_havok_indexed_island_entity_view : public c_havok_referenced_object
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	// Removal reads only the fields below. No call here identifies the remaining
	// placeholders, even though the last has the same signature as constraint info.
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10(s_havok_constraint_info *amount) {}

	char unknown8[0xc];
	long placement;
	char unknown18[0x24];
	c_havok_entity_size_provider *motion;
	char unknown40[4];
	long island;
	char unknown48[0x10];
	long index;
};

class c_havok_indexed_island_constraint : public c_havok_referenced_object
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void runtime_slot() {}
	virtual void result_count_slot() {}
	virtual void valid_slot() {}
	virtual void kind_slot() {}
	virtual void build_slot() {}
	virtual void info(s_havok_constraint_info *amount) {}

	char unknown8[0xc];
	long constraint_owner;
};

class c_havok_entity_destroy_interface
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Remove the entity from the island, deduct its motion storage and mark the island for a split check.
// The last entity takes the vacant slot and its index, so removal can change the order of entities.
// @retail 0x316000
void c_havok_entity_island::havok_island_remove_entity(c_havok_indexed_island_entity_view *entity)
{
	entities[entity->index] = entities[entity_count - 1];
	entities[entity->index]->index = entity->index;
	entity_count--;
	entity->island = 0;
	entity->index = NONE;
	// A negative amount cancels the motion storage charged on insertion.
	add_motion_state_bytes(-entity->motion->output_size());
	dirty = true;
}

// Removes a constraint, preserves the order of the others and drops the island's reference.
// The constraint must belong to this island because removal uses the search result directly.
// If that was the last reference, a cached constraint keeps a count of one instead of being destroyed.
// @retail 0x316060
void c_havok_simulation_island::havok_island_remove_constraint(c_havok_indexed_island_constraint *constraint)
{
	constraints.remove_at_ordered(constraints.index_of(constraint));
	s_havok_constraint_info constraint_info;
	constraint->info(&constraint_info);
	subtract_constraint_usage(constraint, &constraint_info);
	dirty = true;
	constraint->constraint_owner = 0;
	constraint->reference_count--;
	if (constraint->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)constraint))
		{
			constraint->reference_count = 1;
		}
		else
		{
			// The deleting destructor takes a flag to free the constraint's storage.
			((c_havok_entity_destroy_interface *)constraint)->destroy(k_havok_island_destructor_free_flag);
		}
	}
}
