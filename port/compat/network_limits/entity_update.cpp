// Tests that the game skips an update if the entity is gone, its identifier has changed, or its state
// has changed size. The game reads all the replication channels before it applies their messages. An earlier message
// in the same packet can remove the entity or replace it with a larger one before the game applies the update.

#include "../../../src/network/simulation/simulation_entity_table.cpp"
#include "limits.h"

#define SMALL_STATE 16
#define LARGE_STATE 64

/* The replacement in this test has a different salt in the same slot. */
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

/* The registry stores the number of definitions immediately before the first pointer to one.
   A removed entity has the type -1. Looking up that type would read the count as a pointer. */
static c_simulation_entity_database::s_definition_table registry;

/* Returns the number of times the game applies an update it reads for a small state.
   The identifier and state size describe the entry after earlier messages in the packet take effect. */
static long updates(dword identifier, long state_size)
{
	enum { FLAGS_OF_AN_UPDATE = 1, BLOCK_COUNT = 1 };
	static c_simulation_entity_database database;
	s_simulation_entity *entry = &database.entries[ENTRY_INDEX(ORIGINAL_HANDLE)];
	s_update_block update = { SMALL_STATE, 0, memory_before_a_wall(SMALL_STATE) };

	database.definitions = &registry;
	entry->identifier = identifier;
	entry->entity_type = identifier == NONE ? NONE : 0;
	entry->state_size = state_size;
	entry->state = memory_before_a_wall(state_size);
	applied = 0;
	database.apply_update(ORIGINAL_HANDLE, FLAGS_OF_AN_UPDATE, BLOCK_COUNT, &update);
	return applied;
}

static void port_test(void)
{
	static c_test_entity definition;

	registry.definitions[0] = &definition;
	limit_check(updates(ORIGINAL_HANDLE, SMALL_STATE) == 1, "an update of the entity it was read for is carried out");
	limit_check(updates(ORIGINAL_HANDLE, LARGE_STATE) == 0, "one of an entity that is now larger is left out");
	limit_check(updates(REPLACEMENT_HANDLE, SMALL_STATE) == 0, "one of an entity that another has replaced is left out");
	limit_check(updates(NONE, SMALL_STATE) == 0, "one of an entity that is gone is left out");
}
