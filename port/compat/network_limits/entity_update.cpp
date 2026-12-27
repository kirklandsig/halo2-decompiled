// An update of an entity's state. The game reads the whole packet before it carries out any of it, so an earlier
// message of the same packet can remove the entity or put a larger one in its place before the update's turn comes.

#include "../../../src/simulation_entity_table.cpp"
#include "limits.h"
#include <new>

#define SMALL_STATE 16
#define LARGE_STATE 64

/* The salt changes when a new entity takes the same slot. */
enum
{
	ENTITY_SLOT = 5,
	ORIGINAL_HANDLE = ENTITY_SLOT | (1 << k_entity_salt_shift),
	REPLACEMENT_HANDLE = ENTITY_SLOT | (2 << k_entity_salt_shift)
};

static long applied;
class c_test_entity : public c_simulation_entity_definition
{
public:
	virtual bool apply_update(s_simulation_entity *, long, long, void *) { applied++; return true; }
};

/* The registry stores the number of handlers immediately before the first handler pointer.
   A removed entity has handler index -1. Looking up that index would read the count as a pointer. */
static struct { long count; c_simulation_entity_definition *kinds[1]; } registry;
static long room[sizeof(c_simulation_entity_database) / sizeof(long)];

/* Returns the number of times the game calls the update handler for an update it reads for a small state.
   The identifier and state size describe the entry after earlier messages in the packet take effect. */
static long updates(dword identifier, long state_size)
{
	c_simulation_entity_database *database = (c_simulation_entity_database *)room;
	s_simulation_entity *entry = &database->entries[ENTRY_INDEX(ORIGINAL_HANDLE)];
	s_update_block update = { SMALL_STATE, 0, memory_before_a_wall(SMALL_STATE) };

	*(void **)&database->handlers = &registry;
	entry->identifier = identifier;
	entry->handler_index = identifier == NONE ? NONE : 0;
	entry->state_size = state_size;
	entry->state = memory_before_a_wall(state_size);
	applied = 0;
	database->c_simulation_entity_database::apply_update(ORIGINAL_HANDLE, 1, 1, &update);
	return applied;
}

static void port_test(void)
{
	static long kind[sizeof(c_test_entity) / sizeof(long)];

	registry.kinds[0] = ::new (kind) c_test_entity;
	limit_check(updates(ORIGINAL_HANDLE, SMALL_STATE) == 1, "an update of the entity it was read for is carried out");
	limit_check(updates(ORIGINAL_HANDLE, LARGE_STATE) == 0, "one of an entity that is now larger is left out");
	limit_check(updates(REPLACEMENT_HANDLE, SMALL_STATE) == 0, "one of an entity that another has replaced is left out");
	limit_check(updates(NONE, SMALL_STATE) == 0, "one of an entity that is gone is left out");
}
