// @flags /O2 /GL-
// Removing an action preserves the order of the island's remaining actions, clears the action's
// owner and marks the island for a split check.
#include "havok_simulation_island.h"

struct s_havok_detachable_island_action
{
	char pad_0[0x10];
	void *owner;
};

// Remove the action, clear its owner and mark the island for a split check.
// The action must belong to this island because the search result goes straight to erase_slot.
// @retail 0x3169c0
void c_havok_island_action_remover::havok_island_remove_action(s_havok_detachable_island_action *entry)
{
	entries.erase_slot(entries.index_of(entry));
	entry->owner = 0;
	dirty = true;
}
