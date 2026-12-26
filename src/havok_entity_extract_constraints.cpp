// @flags /O2 /GL-
// When a body stops being fixed, the caller saves its constraints from the fixed island
// so it can restore them on the body's new island.

#include "havok_growable_array.h"

class c_havok_indexed_island_entity;

// The result indicates whether the world detached the entity immediately.
struct s_havok_entity_removal_result
{
	bool value;

	s_havok_entity_removal_result(bool value_)
	{
		value = value_;
	}
};

struct s_havok_removed_constraint_info
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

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
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void get_info(s_havok_removed_constraint_info *info) {}

	char unknown4[8];
	c_havok_indexed_island_entity *first;
	c_havok_indexed_island_entity *second;
};

// This typed list also reads the detached pointers in havok_constraint_stack_storage.h.
HAVOK_GROWABLE_ARRAY(s_havok_removable_constraint_list, c_havok_removable_constraint *);

class c_havok_world_constraint_list
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void remove_constraint(c_havok_removable_constraint *constraint, s_havok_removed_constraint_info const *info) {}

	char unknown4[0x58 - 4];
	s_havok_removable_constraint_list constraints;
};

class c_havok_entity_remover
{
public:
	char unknown0[0x2c];
	c_havok_world_constraint_list *fixed_island;

	s_havok_entity_removal_result havok_world_detach_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed);
};

// The output list replaces its previous contents and preserves the order of matching constraints.
// Once the constraints are out, the world detaches the entity or queues removal if locked.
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
			s_havok_removed_constraint_info info;
			constraints->data[i]->get_info(&info);
			// This subtracts the solver storage totals. The constraint still occupies its array slot.
			fixed_island->remove_constraint(constraints->data[i], &info);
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
