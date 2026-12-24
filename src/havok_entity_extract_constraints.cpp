// @flags /O2 /GL-
// Havok (third-party physics library): removing an entity from the world
// together with the constraints that hold it, which are passed back.
#include "growable_array_2d91d0.h"

class c_havok_indexed_island_entity;

// whether the entity was removed now, given back by value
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

// a constraint between two entities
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

ELEMENTS_2D91D0(s_havok_removable_constraint_list, c_havok_removable_constraint *);

// what keeps the world's constraints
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
	c_havok_world_constraint_list *constraint_owner;

	s_havok_entity_removal_result havok_world_detach_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed);
};

// Removes and returns all world constraints involving the entity before detaching it.
// @retail 0x30fb40
void c_havok_entity_remover::havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed)
{
	s_havok_removable_constraint_list *constraints = &constraint_owner->constraints;
	removed->size = 0;
	for (int i = 0; i < constraints->size; i++)
	{
		c_havok_removable_constraint *constraint = constraints->data[i];
		if (constraint->first == entity || constraint->second == entity)
		{
			removed->append_copy(constraints->data[i]);
			s_havok_removed_constraint_info info;
			constraints->data[i]->get_info(&info);
			constraint_owner->remove_constraint(constraints->data[i], &info);
			s_havok_removable_constraint_list *owned = &constraint_owner->constraints;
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
