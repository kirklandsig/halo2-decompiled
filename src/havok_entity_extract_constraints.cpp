// @flags /O2 /GL-
// When a body stops being fixed, the caller saves its constraints (its joints and contacts with other bodies)
// from the fixed island so it can restore them on the body's new island. An island is a group of bodies that the
// physics solves together. The fixed island holds all the bodies that never move.

#include "havok_growable_array.h"
#include "havok_simulation_island.h"
#include "havok_constraint_info.h"

class c_havok_indexed_island_entity;

struct s_havok_solver_input;
struct s_havok_solver_output;

// This view of c_havok_constraint in havok_constraint_types.h needs only get_info, which is info there.
// The empty slots stand for the methods before it and keep it in its place in the virtual table.
class c_havok_removable_constraint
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
	virtual long kind() { return 0; }
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) {}
	virtual void get_info(s_havok_constraint_info *info) {}

	char unknown4[8];
	c_havok_indexed_island_entity *first;
	c_havok_indexed_island_entity *second;
};

// This typed list also reads the detached pointers in havok_constraint_stack_storage.h.
HAVOK_GROWABLE_ARRAY(s_havok_removable_constraint_list, c_havok_removable_constraint *);

// This view of c_havok_simulation_island in havok_simulation_island.h has the fixed island's constraints.
class c_havok_world_constraint_list
{
public:
	virtual void slot_0() {}
	virtual void remove_constraint(c_havok_removable_constraint *constraint) {}
	virtual void add_constraint_usage(c_havok_removable_constraint *constraint, s_havok_constraint_info const *info) {}
	virtual void subtract_constraint_usage(c_havok_removable_constraint *constraint, s_havok_constraint_info const *info) {}

	char unknown4[0x58 - 4];
	s_havok_removable_constraint_list constraints;
};

// This view of c_havok_entity_remover in havok_entity_reinsertion.h has the fixed island.
#define c_havok_entity_extraction_view c_havok_entity_remover
class c_havok_entity_extraction_view
{
public:
	char unknown0[0x2c];
	c_havok_world_constraint_list *fixed_island;

	s_havok_entity_removal_result havok_world_detach_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed);
};
#undef c_havok_entity_extraction_view

// Removes the entity's constraints from the fixed island and saves them in order for reinsertion.
// The constraints still name the fixed island as owner until reinsertion.
// The world then detaches the entity or queues removal if locked.
// @retail 0x30fb40
void c_havok_entity_remover::havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed)
{
	s_havok_removable_constraint_list *constraints = &fixed_island->constraints;
	removed->size = 0;
	for (int i = 0; i < constraints->size; i++)
	{
		c_havok_removable_constraint *constraint = constraints->data[i];
		if (constraint->first == entity || constraint->second == entity)
		{
			removed->append_copy(constraints->data[i]);
			s_havok_constraint_info info;
			constraints->data[i]->get_info(&info);
			// This subtracts the solver storage totals. The constraint still occupies its array slot.
			fixed_island->subtract_constraint_usage(constraints->data[i], &info);
			s_havok_removable_constraint_list *owned = &fixed_island->constraints;
			owned->size--;
			for (int j = i; j < owned->size; j++)
			{
				owned->data[j] = owned->data[j + 1];
			}
			i--;
		}
	}
	havok_world_detach_entity(entity);
}
