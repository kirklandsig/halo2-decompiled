// @flags /O2 /GL-
// Takes an action out of its simulation island. An action updates one or more bodies when its island integrates.
// It links the movable ones, so that they stay in one island. The island's remaining actions keep their order.
// The removal clears the action's owner and marks the island for a split check. That check
// splits the island if its bodies now form separate groups.
#include "physlib_simulation_island.h"

struct s_physlib_detachable_island_action
{
	char pad_0[0x10];
	void *owner;
};

// Remove the action, clear its owner and mark the island for a split check.
// The action must belong to this island because the search result goes straight to erase_slot.
// @retail 0x3169c0
void c_physlib_island_action_remover::physlib_island_remove_action(s_physlib_detachable_island_action *entry)
{
	entries.erase_slot(entries.index_of(entry));
	entry->owner = 0;
	dirty = true;
}
