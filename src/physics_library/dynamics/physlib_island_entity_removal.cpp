// @flags /O2 /GL-
// Removes entities, the bodies of the physics world, and constraints from a simulation island.
// An island groups bodies that the solver processes together. A constraint links two bodies, for example at a joint.
// Each removal takes the member's solver storage off the island's totals and marks the island for a split check,
// since the bodies that stay may no longer be linked.
#include "physlib_referenced_objects.h"
#include "physlib_simulation_island.h"
#include "physlib_island_membership.h"
#include "physlib_reference.h"

// The start of a motion's virtual table, as in c_motion_dispatch. output_size gives the bytes of its solver record.
class c_physlib_entity_size_provider
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual long output_size() { return 0; }
};

// This view of c_physlib_indexed_island_entity uses the reference-counted base to match the original's code.
// Removal reads only the fields and calls none of the virtual functions.
class c_physlib_indexed_island_entity_view : public c_physlib_referenced_object
{
public:
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}

	char unknown8[0xc];
	long placement;
	char unknown18[0x24];
	c_physlib_entity_size_provider *motion;
	char unknown40[4];
	long island;
	char unknown48[0x10];
	long index; // Its place in the island's list of entities.
};

class c_physlib_indexed_island_constraint : public c_physlib_referenced_object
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
	virtual void info(s_physlib_constraint_info *output) {}

	char unknown8[0xc];
	long constraint_owner;
};

// Slot 0 of the constraint's virtual table, the deleting destructor.
class c_physlib_constraint_destroy_interface
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Remove the entity from the island, deduct its motion storage and mark the island for a split check.
// The last entity takes the vacant slot and its index, so removal can change the order of entities.
// @retail 0x316000
void c_physlib_entity_island::physlib_island_remove_entity(c_physlib_indexed_island_entity_view *entity)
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
// Dropping the last reference destroys the constraint, unless it is cached: stored in the loaded map's tag data.
// A cached constraint keeps a count of one.
// @retail 0x316060
void c_physlib_simulation_island::physlib_island_remove_constraint(c_physlib_indexed_island_constraint *constraint)
{
	constraints.remove_at_ordered(constraints.index_of(constraint));
	s_physlib_constraint_info constraint_info;
	constraint->info(&constraint_info);
	subtract_constraint_usage(constraint, &constraint_info);
	dirty = true;
	constraint->constraint_owner = 0;
	constraint->reference_count--;
	if (constraint->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)constraint))
		{
			constraint->reference_count = 1;
		}
		else
		{
			// The deleting destructor takes a flag to free the constraint's storage.
			((c_physlib_constraint_destroy_interface *)constraint)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
}
