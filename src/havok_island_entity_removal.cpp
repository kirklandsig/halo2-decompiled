// @flags /O2 /GL-
// Removing an entity or constraint updates the simulation island's storage requirements and marks
// the island for a split check.
#include "havok_referenced_objects.h"
#include "havok_simulation_island.h"
#include "havok_reference.h"

enum
{
	k_deleting_destructor_free_flag = 1
};

class c_havok_entity_size_provider
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long slot_5() { return 0; }
};

class c_havok_indexed_island_entity : public c_havok_referenced_object
{
public:
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10(s_havok_constraint_info *amount) {}

	char unknown8[0xc];
	long constraint_owner;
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
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10(s_havok_constraint_info *amount) {}

	char unknown8[0xc];
	long constraint_owner;
};

class c_havok_entity_destroy_interface
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_entity_island
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3(c_havok_indexed_island_entity *entity, s_havok_constraint_info *amount) {}
	virtual void slot_4(long change) {}

	char unknown4[0x24];
	bool dirty;
	char unknown29[0x13];
	c_havok_indexed_island_entity **entities;
	int entity_count;
	char unknown44[0x14];

	void havok_island_remove_entity(c_havok_indexed_island_entity *entity);
};

// The last entity takes the vacant slot and its index, so removal can change the order of entities.
// @retail 0x316000
void c_havok_entity_island::havok_island_remove_entity(c_havok_indexed_island_entity *entity)
{
	entities[entity->index] = entities[entity_count - 1];
	entities[entity->index]->index = entity->index;
	entity_count--;
	entity->island = 0;
	entity->index = NONE;
	// Slot 4 adds a signed byte count. Undo the motion storage charged on insertion.
	slot_4(-entity->motion->slot_5());
	dirty = true;
}

// Constraint removal preserves order and drops the island's reference. If that was the last
// reference, a cached constraint keeps a count of one instead of being destroyed.
// @retail 0x316060
void c_havok_simulation_island::havok_island_remove_constraint(c_havok_indexed_island_constraint *constraint)
{
	constraints.remove_at_ordered(constraints.index_of(constraint));
	s_havok_constraint_info constraint_info;
	constraint->slot_10(&constraint_info);
	remove(constraint, &constraint_info);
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
			((c_havok_entity_destroy_interface *)constraint)->destroy(k_deleting_destructor_free_flag);
		}
	}
}
