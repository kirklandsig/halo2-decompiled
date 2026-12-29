// @flags /O2 /GL-
// When a body stops being fixed, this function saves the body's constraints held by the fixed island.
// It saves each constraint in the caller's list before removing it from that island. It then requests
// detachment of the body.
// physlib_world_reinsert_constrained_entity restores the constraints on the body's new island.
// An island is a group of bodies that the physics solves together. The fixed island holds the fixed bodies.

#include "physlib_growable_array.h"
#include "physlib_simulation_island.h"
#include "physlib_constraint_info.h"

class c_physlib_indexed_island_entity;

struct s_physlib_solver_input;
struct s_physlib_solver_output;

// This view of c_physlib_constraint in physlib_constraint_types.h needs only get_info, which is info there.
// The empty slots stand for the methods before it and keep it in its place in the virtual table.
class c_physlib_removable_constraint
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
	virtual long kind() { return 0; }
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) {}
	virtual void get_info(s_physlib_constraint_info *info) {}

	char reference_and_listener_table[8]; // Allocation size, flags, reference count and entity callback table pointer.
	c_physlib_indexed_island_entity *first;
	c_physlib_indexed_island_entity *second;
};

// The fixed island and the caller's list of saved constraints use this type.
// physlib_body_set_motion_type casts its s_physlib_constraint_stack_array in physlib_constraint_stack_storage.h
// to this list type.
PHYSLIB_GROWABLE_ARRAY(s_physlib_removable_constraint_list, c_physlib_removable_constraint *);

// This view of c_physlib_simulation_island in physlib_simulation_island.h has the fixed island's constraints.
class c_physlib_world_constraint_list
{
public:
	virtual void destructor_slot() {}
	virtual void remove_constraint(c_physlib_removable_constraint *constraint) {}
	virtual void add_constraint_usage(c_physlib_removable_constraint *constraint, s_physlib_constraint_info const *info) {}
	virtual void subtract_constraint_usage(c_physlib_removable_constraint *constraint, s_physlib_constraint_info const *info) {}

	char unknown4[0x58 - 4];
	s_physlib_removable_constraint_list constraints;
};

// This view of c_physlib_entity_remover in physlib_entity_reinsertion.h has the fixed island.
#define c_physlib_entity_extraction_view c_physlib_entity_remover
class c_physlib_entity_extraction_view
{
public:
	char unknown0[0x2c];
	c_physlib_world_constraint_list *fixed_island;

	s_physlib_entity_removal_result physlib_world_detach_entity(c_physlib_indexed_island_entity *entity);
	void physlib_entity_extract_world_constraints(c_physlib_indexed_island_entity *entity, s_physlib_removable_constraint_list *removed);
};
#undef c_physlib_entity_extraction_view

// Removes the entity's constraints from the fixed island and saves them in order for reinsertion.
// The constraints still name the fixed island as owner until reinsertion.
// The world then detaches the entity or queues removal if locked.
// @retail 0x30fb40
void c_physlib_entity_remover::physlib_entity_extract_world_constraints(c_physlib_indexed_island_entity *entity, s_physlib_removable_constraint_list *removed)
{
	s_physlib_removable_constraint_list *constraints = &fixed_island->constraints;
	removed->size = 0;
	for (int i = 0; i < constraints->size; i++)
	{
		c_physlib_removable_constraint *constraint = constraints->data[i];
		if (constraint->first == entity || constraint->second == entity)
		{
			removed->append_copy(constraints->data[i]);
			s_physlib_constraint_info info;
			constraints->data[i]->get_info(&info);
			// This subtracts the solver storage totals. The constraint still occupies its array slot.
			fixed_island->subtract_constraint_usage(constraints->data[i], &info);
			// The second pointer reads the same island list to match the original's code.
			s_physlib_removable_constraint_list *fixed_constraints = &fixed_island->constraints;
			fixed_constraints->size--;
			for (int j = i; j < fixed_constraints->size; j++)
			{
				fixed_constraints->data[j] = fixed_constraints->data[j + 1];
			}
			// The next constraint has just moved into the slot at i.
			i--;
		}
	}
	physlib_world_detach_entity(entity);
}
