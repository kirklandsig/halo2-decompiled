// @flags /O2 /GL-
// Removing an entity or constraint updates the simulation island's storage requirements and marks
// the island for an update.
#include "havok_referenced_objects.h"
#include "havok_simulation_island.h"

bool __cdecl havok_object_is_cache_resident(long value);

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
	virtual void slot_10(s_havok_constraint_storage_requirements *amount) {}

	char unknown8[0xc];
	long constraint_owner;
	char unknown18[0x24];
	c_havok_entity_size_provider *body_dynamics;
	char unknown40[4];
	long island;
	char unknown48[0x10];
	long index;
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
	virtual void slot_3(c_havok_indexed_island_entity *entity, s_havok_constraint_storage_requirements *amount) {}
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
	entity->index = -1;
	slot_4(-entity->body_dynamics->slot_5());
	dirty = true;
}

// Constraint removal preserves order and drops the island's reference. If that was the last
// reference, a cached constraint keeps a count of one instead of being destroyed.
// @retail 0x316060
void c_havok_simulation_island::havok_island_remove_constraint(c_havok_indexed_island_entity *entity)
{
	ordered.remove_at_ordered(ordered.index_of(entity));
	s_havok_constraint_storage_requirements state;
	entity->slot_10(&state);
	remove(entity, &state);
	dirty = true;
	entity->constraint_owner = 0;
	entity->reference_count--;
	if (entity->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)entity))
		{
			entity->reference_count = 1;
		}
		else
		{
			((c_havok_entity_destroy_interface *)entity)->destroy(1);
		}
	}
}
