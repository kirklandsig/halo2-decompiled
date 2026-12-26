// @flags /O2 /Gr
// At shutdown, release the table of claims on firing positions.

#include "base_definitions.h"
#include "globals.h"
#include "actor_firing_position_cleanup.h"

// @retail 0x1c79c0
void ai_free_position_owner_table(void)
{
	g_firing_position_owners->allocator->deallocate(g_firing_position_owners);
	g_firing_position_owners = 0;
}
