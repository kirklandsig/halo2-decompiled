// @flags /O2 /Gr
/* The end of the table that records which actor has claimed which firing position. It is one of the
   callbacks the game calls when it shuts its systems down. */

#include "base_definitions.h"
#include "globals.h"
#include "actor_firing_position_cleanup.h"

// Frees the table that actor_storage_initialize creates.
// @retail 0x1c79c0
void ai_free_position_owner_table(void)
{
	g_firing_position_owners->allocator->deallocate(g_firing_position_owners);
	g_firing_position_owners = 0;
}
